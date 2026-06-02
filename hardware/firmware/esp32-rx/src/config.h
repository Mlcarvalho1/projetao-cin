#pragma once

#include <cstdint>
#include <cstddef>

namespace hydrasync::rx::config {

// ── WiFi ──────────────────────────────────────────────────────────────────────
constexpr const char* WIFI_SSID       = "your-ssid";
constexpr const char* WIFI_PASS       = "your-password";
constexpr uint32_t    WIFI_TIMEOUT_MS = 15000;

// ── API ───────────────────────────────────────────────────────────────────────
constexpr const char* API_URL          = "http://192.168.0.100:3000/readings";
constexpr uint32_t    HTTP_TIMEOUT_MS  = 5000;
constexpr uint8_t     HTTP_MAX_RETRIES = 3;
constexpr uint32_t    HTTP_RETRY_MS    = 2000;

// ── DX-LR22 UART2 (M0/M1 hardwired to GND → transparent mode) ────────────────
constexpr uint8_t  LORA_RX_PIN          = 16;  // GPIO16 ← LR22 TX
constexpr uint8_t  LORA_TX_PIN          = 17;  // GPIO17 → LR22 RX
constexpr uint8_t  LORA_AUX_PIN         = 34;  // GPIO34 ← LR22 AUX (input-only)
constexpr uint32_t LORA_BAUD            = 9600;
constexpr uint32_t FRAME_READ_TIMEOUT_MS = 200; // > 25 ms needed for 24B @ 9600

// ── Soil ADC calibration (12-bit raw values coming from pico-tx) ──────────────
// Dry (in air) → high raw value → 0 % moisture.
// Wet (submerged) → low raw value → 100 % moisture.
// Run pico-calib on your sensor to find the actual endpoints.
constexpr uint16_t SOIL_DRY_RAW           = 3200;
constexpr uint16_t SOIL_WET_RAW           = 800;
constexpr uint8_t  SOIL_WET_THRESHOLD_PCT = 50;

// ── Dedup ─────────────────────────────────────────────────────────────────────
// Number of distinct TX devices whose last seq we track.
constexpr size_t DEDUP_TABLE_SIZE = 8;

// ── NTP ───────────────────────────────────────────────────────────────────────
constexpr const char* NTP_SERVER_1 = "pool.ntp.org";
constexpr const char* NTP_SERVER_2 = "time.cloudflare.com";
constexpr uint32_t    NTP_SYNC_TIMEOUT_MS = 10000;

} // namespace hydrasync::rx::config
