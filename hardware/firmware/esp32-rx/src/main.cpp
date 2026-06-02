// HydraSync esp32-rx v0
// Receives 24-byte frames via UART2 (GPIO16/17) from DX-LR22 LoRa module.
// Validates CRC + HMAC, deduplicates by (device_id, seq), converts raw ADC
// to soil moisture percentage, and HTTP POSTs to the API /readings endpoint.

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <time.h>

#include "hydrasync/frame.h"
#include "config.h"

namespace cfg = hydrasync::rx::config;

// ── PSK ───────────────────────────────────────────────────────────────────────
// All-zero test key — must match pico-tx PSK_TEST.
static const uint8_t PSK_TEST[aquasense::PSK_SIZE] = {};

// ── Dedup table ───────────────────────────────────────────────────────────────
struct SeqEntry {
    uint8_t  device_id[8];
    uint16_t last_seq;
    bool     valid = false;
};
static SeqEntry dedup_table[cfg::DEDUP_TABLE_SIZE];

// Returns true if this (device_id, seq) was already seen; updates table otherwise.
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
    // Table full: evict first slot (v0 has only one TX, this won't trigger)
    memcpy(dedup_table[0].device_id, id, 8);
    dedup_table[0].last_seq = seq;
    return false;
}

// ── Helpers ───────────────────────────────────────────────────────────────────

static void id_to_hex(const uint8_t* id, char out[17]) {
    for (int i = 0; i < 8; ++i) sprintf(out + i * 2, "%02x", id[i]);
    out[16] = '\0';
}

// Maps 12-bit raw ADC → 0-100 % moisture (dry=high raw, wet=low raw).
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

    Serial.printf("[wifi] connecting to %s", cfg::WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(cfg::WIFI_SSID, cfg::WIFI_PASS);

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
        char ts[32];
        iso_now(ts, sizeof(ts));
        Serial.printf(" ok — %s\n", ts);
    } else {
        Serial.println(" failed (timestamps will use boot+s fallback)");
    }
}

// ── HTTP POST ─────────────────────────────────────────────────────────────────

static bool post_reading(const char* device_id_hex, int moisture_pct,
                         bool soil_wet, uint16_t bat_mv, const char* ts) {
    if (!wifi_connect()) return false;

    char body[256];
    // humidity and temperature_c are 0.0 — pico-tx v0 has no DHT sensor.
    // These fields are required by the API schema; replace when sensor is added.
    snprintf(body, sizeof(body),
        "{"
        "\"device_id\":\"%s\","
        "\"humidity\":0.0,"
        "\"temperature_c\":0.0,"
        "\"soil_wet\":%s,"
        "\"soil_moisture_pct\":%d,"
        "\"ts\":\"%s\""
        "}",
        device_id_hex,
        soil_wet ? "true" : "false",
        moisture_pct,
        ts);

    Serial.printf("[http] POST %s\n", cfg::API_URL);
    Serial.printf("[http] body: %s\n", body);

    for (uint8_t attempt = 1; attempt <= cfg::HTTP_MAX_RETRIES; ++attempt) {
        HTTPClient http;
        http.begin(cfg::API_URL);
        http.addHeader("Content-Type", "application/json");
        http.setTimeout(cfg::HTTP_TIMEOUT_MS);

        int code = http.POST(body);
        http.end();

        if (code == 201) {
            Serial.printf("[http] %d OK (attempt %u)\n", code, attempt);
            return true;
        }
        Serial.printf("[http] %d FAIL (attempt %u/%u)\n", code, attempt, cfg::HTTP_MAX_RETRIES);
        if (attempt < cfg::HTTP_MAX_RETRIES) delay(cfg::HTTP_RETRY_MS);
    }
    return false;
}

// ── Frame reader ──────────────────────────────────────────────────────────────

// Blocks until FRAME_SIZE bytes arrive or the inter-byte timeout fires.
// Returns true if exactly FRAME_SIZE bytes were read.
static bool read_frame(uint8_t* buf) {
    // Wait indefinitely for the first byte (frames arrive every ~30 s)
    while (!Serial2.available()) delay(1);

    size_t   got      = 0;
    uint32_t deadline = millis() + cfg::FRAME_READ_TIMEOUT_MS;

    while (got < aquasense::FRAME_SIZE && millis() < deadline) {
        if (Serial2.available()) {
            buf[got++] = (uint8_t)Serial2.read();
        }
    }

    if (got != aquasense::FRAME_SIZE) {
        Serial.printf("[lora] short read: got %u/%u bytes — discarding\n",
                      got, unsigned(aquasense::FRAME_SIZE));
        return false;
    }
    return true;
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

    // AUX status input
    pinMode(cfg::LORA_AUX_PIN, INPUT);
    Serial.printf("[lora] AUX=GPIO%u  state=%s\n",
                  cfg::LORA_AUX_PIN,
                  digitalRead(cfg::LORA_AUX_PIN) ? "HIGH(busy)" : "LOW(ready)");

    // WiFi + NTP
    if (wifi_connect()) ntp_sync();

    Serial.printf("[soil] dry_raw=%u  wet_raw=%u  wet_threshold=%u%%\n",
                  cfg::SOIL_DRY_RAW, cfg::SOIL_WET_RAW, cfg::SOIL_WET_THRESHOLD_PCT);
    Serial.println("[boot] init done — waiting for frames\n");
}

void loop() {
    static uint32_t frames_rx   = 0;
    static uint32_t frames_ok   = 0;
    static uint32_t frames_dup  = 0;
    static uint32_t posts_ok    = 0;

    uint8_t buf[aquasense::FRAME_SIZE];
    if (!read_frame(buf)) return;

    ++frames_rx;

    // Print raw hex for every received frame
    Serial.printf("[frame] rx #%u raw: ", frames_rx);
    for (size_t i = 0; i < aquasense::FRAME_SIZE; ++i) Serial.printf("%02x", buf[i]);
    Serial.println();

    // Validate CRC + HMAC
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

    // Dedup check
    if (is_duplicate(f.device_id, f.seq)) {
        ++frames_dup;
        Serial.printf("[dedup] duplicate (device=%s seq=%u) — discarding\n\n", id_hex, f.seq);
        return;
    }
    ++frames_ok;

    // Convert s1 (12-bit raw ADC) to moisture percentage
    const int  moisture = soil_pct(f.s1);
    const bool wet      = moisture >= cfg::SOIL_WET_THRESHOLD_PCT;

    Serial.printf("[soil]  raw=%u → moisture=%d%%  wet=%s\n", f.s1, moisture, wet ? "yes" : "no");

    char ts[32];
    iso_now(ts, sizeof(ts));

    // POST to API
    bool ok = post_reading(id_hex, moisture, wet, f.bat_mv, ts);
    if (ok) ++posts_ok;

    Serial.printf("[stats] rx=%u  ok=%u  dup=%u  posts=%u\n\n",
                  frames_rx, frames_ok, frames_dup, posts_ok);
}
