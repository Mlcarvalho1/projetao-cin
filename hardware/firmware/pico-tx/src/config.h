#pragma once

#include <cstdint>

namespace aquasense::rx::config {

constexpr uint8_t LED_PIN        = 25; // onboard LED (GP25 on original Pico)

// HW-390 capacitive soil sensor — analog out on GP28 (ADC2).
constexpr uint8_t SENSOR_PIN     = 28; // GP28 = ADC2
constexpr uint8_t BATTERY_PIN    = 29; // GP29 = ADC3 (VSYS/3 internal divider)
constexpr uint8_t ADC_OVERSAMPLE = 8;

// Two-point calibration for the HW-390.
// Two-point calibration for the HW-390 (inverted output: low = dry, high = wet).
// DRY_RAW  : reading with sensor in open air (0 % moisture).
// WET_RAW  : reading with sensor fully submerged in water (100 % moisture).
constexpr uint16_t SOIL_DRY_RAW = 3444; // measured — sensor in open dry air
constexpr uint16_t SOIL_WET_RAW = 1440; // measured — sensor fully submerged in water

constexpr uint32_t SLEEP_SECONDS = 10;

// DX-LR22 LoRa on UART0.
constexpr uint8_t  LORA_TX_PIN    = 0; // GP0 → LR22 RX
constexpr uint8_t  LORA_RX_PIN    = 1; // GP1 ← LR22 TX
constexpr uint8_t  LORA_M0_PIN    = 2; // GP2 → LR22 M0
constexpr uint8_t  LORA_M1_PIN    = 3; // GP3 → LR22 M1
constexpr uint8_t  LORA_AUX_PIN   = 4; // GP4 ← LR22 AUX (HIGH=busy, LOW=ready)
constexpr uint32_t LORA_BAUD      = 9600;
constexpr uint32_t AUX_TIMEOUT_MS = 2000;
constexpr uint8_t  LORA_LEVEL     = 0;    // 0=336bps/125kHz/SF11 (8km) … 7=62500bps (short range)

} // namespace aquasense::rx::config
