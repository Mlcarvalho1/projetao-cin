#pragma once

#include <cstdint>
#include <cstddef>

namespace hydrasync::rx::config {

// ── WiFi / API (runtime values come from NVS; these are portal form defaults) ─
constexpr uint32_t    WIFI_TIMEOUT_MS    = 15000;
constexpr const char* API_URL_DEFAULT    = "http://iot.mlc-server.com:8080/api/v1/94eFtcIuw9ZQ5UjSB95j/telemetry";

// ── HTTP ──────────────────────────────────────────────────────────────────────
constexpr uint32_t  HTTP_TIMEOUT_MS  = 5000;
constexpr uint8_t   HTTP_MAX_RETRIES = 3;
constexpr uint32_t  HTTP_RETRY_MS    = 2000;

// ── DX-LR22 UART2 ────────────────────────────────────────────────────────────
constexpr uint8_t  LORA_RX_PIN           = 16;  // GPIO16 ← LR22 TX
constexpr uint8_t  LORA_TX_PIN           = 17;  // GPIO17 → LR22 RX
constexpr uint8_t  LORA_AUX_PIN          = 34;  // GPIO34 ← LR22 AUX (input-only)
constexpr uint32_t LORA_BAUD             = 9600;
constexpr uint32_t FRAME_READ_TIMEOUT_MS = 200;
constexpr uint8_t  LORA_LEVEL            = 0;    // 0=336bps/125kHz/SF11 (8km) … 7=62500bps (short range)

// ── Soil ADC calibration (HW-390, inverted: low = dry, high = wet) ───────────
constexpr uint16_t SOIL_DRY_RAW           = 3444; // measured — sensor in open dry air (matches pico-tx)
constexpr uint16_t SOIL_WET_RAW           = 1440; // measured — sensor fully submerged in water (matches pico-tx)
constexpr uint8_t  SOIL_WET_THRESHOLD_PCT = 50;

// ── Dedup ─────────────────────────────────────────────────────────────────────
constexpr size_t DEDUP_TABLE_SIZE = 8;

// ── NTP ───────────────────────────────────────────────────────────────────────
constexpr const char* NTP_SERVER_1       = "pool.ntp.org";
constexpr const char* NTP_SERVER_2       = "time.cloudflare.com";
constexpr uint32_t    NTP_SYNC_TIMEOUT_MS = 10000;

} // namespace hydrasync::rx::config
