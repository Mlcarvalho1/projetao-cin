// HydraSync esp32-rx v0
// Receives 24-byte frames via UART2 (GPIO16/17) from DX-LR22.
// Validates CRC + HMAC, deduplicates by (device_id, seq), converts raw ADC
// to soil moisture percentage, and HTTP POSTs to the API /readings endpoint.
//
// First boot (or WiFi failure): starts AP "HydraSync-XXXX", open
// http://192.168.4.1 to configure WiFi + API URL.
// Config is persisted to NVS and survives reboots.

#include <Arduino.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <time.h>

#include "hydrasync/frame.h"
#include "config.h"

namespace cfg = hydrasync::rx::config;

// ── Runtime config (loaded from NVS on boot) ──────────────────────────────────
static struct {
    char ssid[64]    = "";
    char pass[64]    = "";
    char api_url[128] = "";
} runtime;

static Preferences prefs;

static void load_config() {
    prefs.begin("hydrasync", true);
    prefs.getString("ssid",    runtime.ssid,    sizeof(runtime.ssid));
    prefs.getString("pass",    runtime.pass,    sizeof(runtime.pass));
    prefs.getString("api_url", runtime.api_url, sizeof(runtime.api_url));
    prefs.end();
    if (runtime.api_url[0] == '\0')
        strncpy(runtime.api_url, cfg::API_URL_DEFAULT, sizeof(runtime.api_url) - 1);
}

static void save_config(const String& ssid, const String& pass, const String& api_url) {
    prefs.begin("hydrasync", false);
    prefs.putString("ssid",    ssid);
    prefs.putString("pass",    pass);
    prefs.putString("api_url", api_url);
    prefs.end();
    Serial.println("[cfg]  saved to NVS");
}

// ── Captive portal ────────────────────────────────────────────────────────────
static const char CONFIG_HTML[] = R"html(
<!DOCTYPE html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1">
<title>HydraSync RX Setup</title>
<style>
  body{font-family:sans-serif;max-width:400px;margin:2rem auto;padding:0 1rem}
  h2{color:#1a7a4a}
  label{display:block;font-size:.9rem;margin:.8rem 0 .2rem}
  input{width:100%;box-sizing:border-box;padding:.5rem;border:1px solid #ccc;border-radius:4px}
  button{margin-top:1.4rem;width:100%;padding:.7rem;background:#1a7a4a;color:#fff;
         border:none;border-radius:4px;cursor:pointer;font-size:1rem}
</style></head><body>
<h2>HydraSync RX Setup</h2>
<form method=POST action=/save>
  <label>WiFi SSID</label>
  <input name=ssid value="%SSID%" required>
  <label>WiFi Password</label>
  <input name=pass type=password placeholder="(leave blank to keep current)">
  <label>API URL</label>
  <input name=api_url value="%API_URL%" required>
  <button type=submit>Salvar e Conectar</button>
</form></body></html>
)html";

static void attach_config_routes(WebServer& server) {
    server.on("/config", HTTP_GET, [&]() {
        String html = CONFIG_HTML;
        html.replace("%SSID%",    runtime.ssid);
        html.replace("%API_URL%", runtime.api_url);
        server.send(200, "text/html", html);
    });

    server.on("/save", HTTP_POST, [&]() {
        String ssid    = server.arg("ssid");
        String pass    = server.arg("pass");
        String api_url = server.arg("api_url");

        if (ssid.isEmpty() || api_url.isEmpty()) {
            server.send(400, "text/plain", "ssid e api_url sao obrigatorios");
            return;
        }
        // keep current password if left blank
        if (pass.isEmpty()) pass = runtime.pass;

        save_config(ssid, pass, api_url);
        server.send(200, "text/html",
            "<!DOCTYPE html><html><body>"
            "<h2 style='color:#1a7a4a'>Salvo!</h2>"
            "<p>Reiniciando em 2 segundos...</p>"
            "</body></html>");
        Serial.printf("[cfg]  updated  ssid=%s  api=%s\n",
                      ssid.c_str(), api_url.c_str());
        delay(2000);
        ESP.restart();
    });
}

static void start_portal() {
    uint8_t mac[6];
    WiFi.macAddress(mac);
    char ap_name[24];
    snprintf(ap_name, sizeof(ap_name), "HydraSync-%02X%02X", mac[4], mac[5]);

    WiFi.mode(WIFI_AP);
    WiFi.softAP(ap_name);
    Serial.printf("[portal] AP \"%s\"  → http://%s/config\n",
                  ap_name, WiFi.softAPIP().toString().c_str());

    WebServer server(80);
    attach_config_routes(server);
    server.on("/", HTTP_GET, [&]() {
        server.sendHeader("Location", "/config");
        server.send(302);
    });
    server.onNotFound([&]() {
        server.sendHeader("Location", "/config");
        server.send(302);
    });

    server.begin();
    Serial.println("[portal] waiting for config...");
    while (true) server.handleClient();
}

// ── LoRa AT configuration ─────────────────────────────────────────────────────
static int lora_read_response(uint32_t timeout_ms, const char* tag, char* buf, int bufsz) {
    int n = 0;
    uint32_t start = millis();
    Serial.printf("[lora] %s: <", tag);
    while (millis() - start < timeout_ms) {
        if (Serial2.available()) {
            char c = (char)Serial2.read();
            if (n < bufsz - 1) buf[n++] = c;
            if      (c == '\r') Serial.print("\\r");
            else if (c == '\n') Serial.print("\\n");
            else if (c >= 0x20 && c < 0x7F) Serial.print(c);
            else    Serial.printf("\\x%02x", (uint8_t)c);
        }
    }
    buf[n] = '\0';
    Serial.println(">");
    return n;
}

// Drain Serial2, wait 1s guard, send +++\r\n, return true if "Entry AT" received.
static bool lora_try_enter_at() {
    while (Serial2.available()) Serial2.read();  // flush any queued RF data
    delay(1000);                                  // 1s guard — Hayes requires >500ms idle
    while (Serial2.available()) Serial2.read();  // flush bytes that arrived during guard

    Serial2.print("+++\r\n");

    char buf[64];
    // At LEVEL0 the module prefixes its response with \x00, which would terminate a C-string
    // search prematurely.  Use a byte-count-aware memcmp loop instead of strstr.
    // Timeout extended to 1500ms: SF11 processing takes longer than higher levels.
    int n = lora_read_response(1500, "+++", buf, sizeof(buf));
    for (int i = 0; i + 5 <= n; ++i) {
        if (memcmp(buf + i, "Entry", 5) == 0) return true;
    }
    return false;
}

static void lora_configure_level(uint8_t level) {
    Serial.printf("[lora] configuring LEVEL%u (+++  AT+LEVEL%u  AT+RESET)...\n", level, level);

    uint32_t start = millis();
    while (digitalRead(cfg::LORA_AUX_PIN) == HIGH && millis() - start < 3000) delay(10);
    Serial.printf("[lora] AUX=%s\n", digitalRead(cfg::LORA_AUX_PIN) ? "HIGH(busy)" : "LOW(ready)");

    bool in_at = false;
    for (int t = 1; t <= 3 && !in_at; ++t) {
        Serial.printf("[lora] +++ attempt %d/3\n", t);
        in_at = lora_try_enter_at();
    }

    if (!in_at) {
        Serial.println("[lora] WARN: AT entry failed — using current module config");
        return;
    }

    char buf[32];
    Serial2.print("AT+LEVEL\r\n");
    lora_read_response(300, "level?", buf, sizeof(buf));

    Serial2.printf("AT+LEVEL%u\r\n", level);
    lora_read_response(400, "level_set", buf, sizeof(buf));

    Serial2.print("AT+CHAN\r\n");
    lora_read_response(300, "chan?", buf, sizeof(buf));

    Serial2.print("AT+SAVE\r\n");
    lora_read_response(400, "save", buf, sizeof(buf));

    Serial2.print("AT+RESET\r\n");
    lora_read_response(300, "reset", buf, sizeof(buf));
    Serial.println("[lora] waiting for module restart...");
    delay(3000);

    start = millis();
    while (digitalRead(cfg::LORA_AUX_PIN) == HIGH && millis() - start < 5000) delay(10);
    Serial.printf("[lora] LEVEL%u applied  AUX=%s\n",
                  level, digitalRead(cfg::LORA_AUX_PIN) ? "HIGH(busy)" : "LOW(ready)");
}

// ── PSK ───────────────────────────────────────────────────────────────────────
static const uint8_t PSK_TEST[aquasense::PSK_SIZE] = {};

// ── Dedup table ───────────────────────────────────────────────────────────────
struct SeqEntry {
    uint8_t  device_id[8];
    uint16_t last_seq;
    bool     valid = false;
};
static SeqEntry dedup_table[cfg::DEDUP_TABLE_SIZE];

static bool is_duplicate(const uint8_t* id, uint16_t seq) {
    for (auto& e : dedup_table) {
        if (!e.valid) continue;
        if (memcmp(e.device_id, id, 8) == 0) {
            if (e.last_seq == seq) return true;
            e.last_seq = seq;
            return false;
        }
    }
    for (auto& e : dedup_table) {
        if (!e.valid) {
            memcpy(e.device_id, id, 8);
            e.last_seq = seq;
            e.valid    = true;
            return false;
        }
    }
    memcpy(dedup_table[0].device_id, id, 8);
    dedup_table[0].last_seq = seq;
    return false;
}

// ── Helpers ───────────────────────────────────────────────────────────────────
static void id_to_hex(const uint8_t* id, char out[17]) {
    for (int i = 0; i < 8; ++i) sprintf(out + i * 2, "%02x", id[i]);
    out[16] = '\0';
}

// HW-390 standard: DRY_RAW > WET_RAW (high voltage = dry, low voltage = wet).
static int soil_pct(uint16_t raw) {
    if (raw >= cfg::SOIL_DRY_RAW) return 0;
    if (raw <= cfg::SOIL_WET_RAW) return 100;
    return (int)((float)(cfg::SOIL_DRY_RAW - raw) /
                 (float)(cfg::SOIL_DRY_RAW - cfg::SOIL_WET_RAW) * 100.0f);
}

static void iso_now(char* buf, size_t n) {
    time_t now = time(nullptr);
    if (now >= 1000000000) {
        struct tm t{};
        gmtime_r(&now, &t);
        strftime(buf, n, "%Y-%m-%dT%H:%M:%SZ", &t);
    } else {
        snprintf(buf, n, "boot+%lus", millis() / 1000UL);
    }
}

// ── WiFi ──────────────────────────────────────────────────────────────────────
static bool wifi_connect() {
    if (WiFi.status() == WL_CONNECTED) return true;

    Serial.printf("[wifi] connecting to %s", runtime.ssid);
    WiFi.mode(WIFI_STA);
    WiFi.begin(runtime.ssid, runtime.pass);

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start > cfg::WIFI_TIMEOUT_MS) {
            Serial.println(" timeout");
            return false;
        }
        delay(500);
        Serial.print('.');
    }
    Serial.printf(" ok — %s\n", WiFi.localIP().toString().c_str());
    return true;
}

static void ntp_sync() {
    configTime(0, 0, cfg::NTP_SERVER_1, cfg::NTP_SERVER_2);
    Serial.print("[ntp]  syncing");
    uint32_t start = millis();
    time_t now = 0;
    while (now < 1000000000 && millis() - start < cfg::NTP_SYNC_TIMEOUT_MS) {
        delay(500);
        Serial.print('.');
        now = time(nullptr);
    }
    if (now >= 1000000000) {
        char ts[32]; iso_now(ts, sizeof(ts));
        Serial.printf(" ok — %s\n", ts);
    } else {
        Serial.println(" failed (timestamps will use boot+s fallback)");
    }
}

// ── HTTP POST ─────────────────────────────────────────────────────────────────
static bool post_reading(const char* device_id_hex, int moisture_pct,
                         bool soil_wet, const char* ts) {
    if (!wifi_connect()) return false;

    char body[256];
    snprintf(body, sizeof(body),
        "{"
        "\"device_id\":\"%s\","
        "\"humidity\":null,"
        "\"temperature_c\":null,"
        "\"soil_wet\":%s,"
        "\"soil_moisture_pct\":%d,"
        "\"ts\":\"%s\""
        "}",
        device_id_hex,
        soil_wet ? "true" : "false",
        moisture_pct,
        ts);

    Serial.printf("[http] POST %s\n", runtime.api_url);
    Serial.printf("[http] body: %s\n", body);

    for (uint8_t attempt = 1; attempt <= cfg::HTTP_MAX_RETRIES; ++attempt) {
        HTTPClient http;
        http.begin(runtime.api_url);
        http.addHeader("Content-Type", "application/json");
        http.setTimeout(cfg::HTTP_TIMEOUT_MS);

        int code = http.POST(body);
        http.end();

        if (code == 200) {
            Serial.printf("[http] %d OK (attempt %u)\n", code, attempt);
            return true;
        }
        Serial.printf("[http] %d FAIL (attempt %u/%u)\n", code, attempt, cfg::HTTP_MAX_RETRIES);
        if (attempt < cfg::HTTP_MAX_RETRIES) delay(cfg::HTTP_RETRY_MS);
    }
    return false;
}

// ── Frame reader ──────────────────────────────────────────────────────────────
static bool read_frame(uint8_t* buf) {
    if (!Serial2.available()) return false;

    size_t   got      = 0;
    uint32_t deadline = millis() + cfg::FRAME_READ_TIMEOUT_MS;

    while (got < aquasense::FRAME_SIZE && millis() < deadline) {
        if (Serial2.available()) buf[got++] = (uint8_t)Serial2.read();
    }

    if (got != aquasense::FRAME_SIZE) {
        Serial.printf("[lora] short read: got %u/%u bytes — discarding\n",
                      got, unsigned(aquasense::FRAME_SIZE));
        return false;
    }
    return true;
}

// ── Config server (runs in background during normal operation) ────────────────
static WebServer config_server(80);

static void config_server_begin() {
    attach_config_routes(config_server);
    config_server.begin();
    Serial.printf("[cfg]  config page at http://%s/config\n",
                  WiFi.localIP().toString().c_str());
}

// ── Arduino entry points ──────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    delay(1500);

    Serial.println("\n=== HydraSync esp32-rx v0 ===");
    Serial.printf("[boot] frame=%uB  payload=%uB\n",
                  unsigned(aquasense::FRAME_SIZE),
                  unsigned(aquasense::PAYLOAD_SIZE));

    // UART2 for DX-LR22
    Serial2.begin(cfg::LORA_BAUD, SERIAL_8N1, cfg::LORA_RX_PIN, cfg::LORA_TX_PIN);
    Serial.printf("[lora] UART2 @ %u baud  RX=GPIO%u  TX=GPIO%u\n",
                  cfg::LORA_BAUD, cfg::LORA_RX_PIN, cfg::LORA_TX_PIN);


    pinMode(cfg::LORA_AUX_PIN, INPUT);
    Serial.printf("[lora] AUX=GPIO%u  state=%s\n",
                  cfg::LORA_AUX_PIN,
                  digitalRead(cfg::LORA_AUX_PIN) ? "HIGH(busy)" : "LOW(ready)");

    lora_configure_level(cfg::LORA_LEVEL);
    while (Serial2.available()) Serial2.read();  // drain AT responses from RX buffer

    // Load config from NVS
    load_config();
    Serial.printf("[cfg]  ssid=%s  api=%s\n",
                  runtime.ssid[0] ? runtime.ssid : "(empty)",
                  runtime.api_url);

    // Connect WiFi — fall back to portal if not configured or connection fails
    if (runtime.ssid[0] == '\0' || !wifi_connect()) {
        Serial.println("[boot] no WiFi — starting config portal");
        start_portal(); // never returns
    }

    ntp_sync();
    config_server_begin();

    Serial.printf("[soil] dry_raw=%u  wet_raw=%u  wet_threshold=%u%%\n",
                  cfg::SOIL_DRY_RAW, cfg::SOIL_WET_RAW, cfg::SOIL_WET_THRESHOLD_PCT);
    Serial.println("[boot] init done — waiting for frames\n");
}

void loop() {
    static uint32_t frames_rx  = 0;
    static uint32_t frames_ok  = 0;
    static uint32_t frames_dup = 0;
    static uint32_t posts_ok   = 0;

    config_server.handleClient();

    uint8_t buf[aquasense::FRAME_SIZE];
    if (!read_frame(buf)) return;

    ++frames_rx;

    Serial.printf("[frame] rx #%u raw: ", frames_rx);
    for (size_t i = 0; i < aquasense::FRAME_SIZE; ++i) Serial.printf("%02x", buf[i]);
    Serial.println();

    aquasense::Frame f{};
    aquasense::FrameError err = aquasense::frame_unpack(buf, aquasense::FRAME_SIZE, PSK_TEST, f);

    if (err != aquasense::FrameError::OK) {
        const char* reason =
            err == aquasense::FrameError::BAD_CRC  ? "BAD_CRC"  :
            err == aquasense::FrameError::BAD_HMAC ? "BAD_HMAC" : "BAD_LENGTH";
        Serial.printf("[frame] INVALID (%s) — discarding\n\n", reason);
        return;
    }

    char id_hex[17];
    id_to_hex(f.device_id, id_hex);

    Serial.printf("[frame] VALID  device=%s  seq=%u  s1=%u  s2=%u  s3=%u  bat=%u mV\n",
                  id_hex, f.seq, f.s1, f.s2, f.s3, f.bat_mv);

    if (is_duplicate(f.device_id, f.seq)) {
        ++frames_dup;
        Serial.printf("[dedup] duplicate (device=%s seq=%u) — discarding\n\n", id_hex, f.seq);
        return;
    }
    ++frames_ok;

    const int  moisture = soil_pct(f.s1);
    const bool wet      = moisture >= cfg::SOIL_WET_THRESHOLD_PCT;

    Serial.printf("[soil]  raw=%u → moisture=%d%%  wet=%s\n", f.s1, moisture, wet ? "yes" : "no");

    char ts[32];
    iso_now(ts, sizeof(ts));

    bool ok = post_reading(id_hex, moisture, wet, ts);
    if (ok) ++posts_ok;

    Serial.printf("[stats] rx=%u  ok=%u  dup=%u  posts=%u\n\n",
                  frames_rx, frames_ok, frames_dup, posts_ok);
}
