// HydraSync pico-tx v0
// Single capacitive sensor on GP28 (ADC2), DX-LR22 LoRa on UART0.

#include <cstdio>
#include <cstring>

#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"
#include "pico/time.h"
#include "pico/unique_id.h"

#include "hydrasync/frame.h"
#include "config.h"

namespace cfg = aquasense::tx::config;

namespace {

// All-zero test PSK for v0 — replace with per-device key in v1.
static const uint8_t PSK_TEST[aquasense::PSK_SIZE] = {};

static uint16_t seq = 0;
static uint8_t  device_id[8];

void init_device_id() {
    pico_unique_board_id_t id;
    pico_get_unique_board_id(&id);
    std::memcpy(device_id, id.id, 8);
}

uint16_t adc_oversampled(uint8_t channel) {
    adc_select_input(channel);
    uint32_t sum = 0;
    for (uint8_t i = 0; i < cfg::ADC_OVERSAMPLE; ++i) sum += adc_read();
    return uint16_t(sum / cfg::ADC_OVERSAMPLE);
}

// GP29 is VSYS/3 via internal 200kΩ/100kΩ divider; ADC ref = 3300 mV.
uint16_t bat_raw_to_mv(uint16_t raw) {
    return uint16_t(uint32_t(raw) * 3300u * 3u / 4095u);
}

// Waits for AUX pin to go LOW (module ready/idle).
// AUX = HIGH while the module is transmitting, receiving, or switching modes.
bool wait_aux_low(uint32_t timeout_ms) {
    absolute_time_t deadline = make_timeout_time_ms(timeout_ms);
    while (gpio_get(cfg::LORA_AUX_PIN)) {
        if (time_reached(deadline)) {
            printf("[lora] WARN: AUX still HIGH after %lu ms — module busy?\n", timeout_ms);
            return false;
        }
        sleep_ms(1);
    }
    return true;
}

} // namespace

int main() {
    stdio_init_all();
    sleep_ms(2000); // USB enumeration window

    printf("\n=== HydraSync pico-tx v0 ===\n");

    init_device_id();
    printf("[boot] device_id=");
    for (int i = 0; i < 8; ++i) printf("%02x", device_id[i]);
    printf("\n");
    printf("[boot] frame=%uB  payload=%uB  sleep=%us  oversample=x%u\n",
           unsigned(aquasense::FRAME_SIZE), unsigned(aquasense::PAYLOAD_SIZE),
           unsigned(cfg::SLEEP_SECONDS), unsigned(cfg::ADC_OVERSAMPLE));

    // UART0 for DX-LR22
    uart_init(uart0, cfg::LORA_BAUD);
    gpio_set_function(cfg::LORA_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(cfg::LORA_RX_PIN, GPIO_FUNC_UART);
    printf("[lora] UART0 @ %lu baud  TX=GP%u  RX=GP%u\n",
           cfg::LORA_BAUD, cfg::LORA_TX_PIN, cfg::LORA_RX_PIN);

    // M0/M1 mode control — LOW = Normal mode (transparent UART)
    gpio_init(cfg::LORA_M0_PIN);
    gpio_set_dir(cfg::LORA_M0_PIN, GPIO_OUT);
    gpio_put(cfg::LORA_M0_PIN, 0);

    gpio_init(cfg::LORA_M1_PIN);
    gpio_set_dir(cfg::LORA_M1_PIN, GPIO_OUT);
    gpio_put(cfg::LORA_M1_PIN, 0);

    printf("[lora] M0=GP%u M1=GP%u → Normal mode\n",
           cfg::LORA_M0_PIN, cfg::LORA_M1_PIN);

    // AUX status input
    gpio_init(cfg::LORA_AUX_PIN);
    gpio_set_dir(cfg::LORA_AUX_PIN, GPIO_IN);
    printf("[lora] AUX=GP%u  state=%s\n",
           cfg::LORA_AUX_PIN,
           gpio_get(cfg::LORA_AUX_PIN) ? "HIGH(busy)" : "LOW(ready)");

    // ADC — GP28 (ADC2) sensor, GP29 (ADC3) battery
    adc_init();
    adc_gpio_init(cfg::SENSOR_PIN_S3); // GP28 = ADC2
    adc_gpio_init(cfg::BATTERY_PIN);   // GP29 = ADC3
    printf("[adc]  sensor=GP%u(ADC2)  battery=GP%u(ADC3)\n",
           cfg::SENSOR_PIN_S3, cfg::BATTERY_PIN);

    printf("[boot] init done — entering loop\n\n");

    while (true) {
        // --- Read ---
        const uint16_t soil = adc_oversampled(2); // ADC2 = GP28
        const uint16_t bat  = adc_oversampled(3); // ADC3 = GP29
        const uint16_t mv   = bat_raw_to_mv(bat);

        printf("[cycle] seq=%-5u  soil=%4u/4095  bat_raw=%4u  bat=%4u mV  aux=%s\n",
               seq, soil, bat, mv,
               gpio_get(cfg::LORA_AUX_PIN) ? "HIGH" : "LOW");

        // --- Pack frame (v0: s1=soil, s2=0, s3=0) ---
        aquasense::Frame f{};
        std::memcpy(f.device_id, device_id, 8);
        f.seq    = seq;
        f.s1     = soil;
        f.s2     = 0;
        f.s3     = 0;
        f.bat_mv = mv;

        uint8_t buf[aquasense::FRAME_SIZE];
        aquasense::frame_pack(f, PSK_TEST, buf);

        printf("[frame] ");
        for (size_t i = 0; i < aquasense::FRAME_SIZE; ++i) printf("%02x", buf[i]);
        printf("\n");

        // --- Transmit ---
        if (!wait_aux_low(cfg::AUX_TIMEOUT_MS)) {
            printf("[lora]  SKIP seq=%u — module not ready\n\n", seq);
        } else {
            uart_write_blocking(uart0, buf, aquasense::FRAME_SIZE);
            // Give the module ~50 ms to clock out the UART bytes and pull AUX HIGH.
            // Then wait for AUX LOW = RF transmission complete.
            sleep_ms(50);
            wait_aux_low(cfg::AUX_TIMEOUT_MS);
            printf("[lora]  SENT %uB  seq=%u  OK\n\n",
                   unsigned(aquasense::FRAME_SIZE), seq);
        }

        ++seq;
        printf("[sleep] %lu s...\n\n", cfg::SLEEP_SECONDS);
        sleep_ms(uint32_t(cfg::SLEEP_SECONDS) * 1000u);
    }
}
