// HydraSync pico-rx — Pico RP2040, campo.
// HW-390 capacitive soil sensor on GP28 (ADC2), DX-LR22 LoRa on UART0.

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

namespace cfg = aquasense::rx::config;

namespace {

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

uint16_t bat_raw_to_mv(uint16_t raw) {
    return uint16_t(uint32_t(raw) * 3300u * 3u / 4095u);
}

uint8_t soil_raw_to_pct(uint16_t raw) {
    if (raw >= cfg::SOIL_DRY_RAW) return 0;
    if (raw <= cfg::SOIL_WET_RAW) return 100;
    return uint8_t((cfg::SOIL_DRY_RAW - raw) * 100u /
                   (cfg::SOIL_DRY_RAW - cfg::SOIL_WET_RAW));
}

bool wait_aux_low(uint32_t timeout_ms) {
    absolute_time_t deadline = make_timeout_time_ms(timeout_ms);
    while (gpio_get(cfg::LORA_AUX_PIN)) {
        if (time_reached(deadline)) {
            printf("[lora] WARN: AUX still HIGH after %lu ms\n", timeout_ms);
            stdio_flush();
            return false;
        }
        sleep_ms(1);
    }
    return true;
}

// Read whatever the LR22 sends back within timeout_ms and print it.
void lora_log_response(uint32_t timeout_ms, const char* tag) {
    absolute_time_t deadline = make_timeout_time_ms(timeout_ms);
    printf("[lora] %s: <", tag);
    while (!time_reached(deadline)) {
        if (uart_is_readable(uart0)) {
            uint8_t c = uart_getc(uart0);
            if      (c == '\r') printf("\\r");
            else if (c == '\n') printf("\\n");
            else if (c >= 0x20 && c < 0x7F) printf("%c", (char)c);
            else    printf("\\x%02x", c);
        }
    }
    printf(">\n");
    stdio_flush();
}

void lora_configure_level(uint8_t level) {
    printf("[lora] configuring LEVEL%u (+++  AT+LEVEL%u  AT+RESET)...\n", level, level);
    stdio_flush();

    wait_aux_low(cfg::AUX_TIMEOUT_MS);     // ensure module is ready before +++
    sleep_ms(500);                          // guard time — module needs 500ms idle before +++
    uart_puts(uart0, "+++\r\n");           // LR22 requires CR+LF to recognize escape sequence
    lora_log_response(600, "entry_at");    // expect "Entry AT\r\n"

    char cmd[20];
    snprintf(cmd, sizeof(cmd), "AT+LEVEL%u\r\n", level);
    uart_puts(uart0, cmd);
    lora_log_response(400, "level");       // expect "+LEVEL=<n>\r\nOK\r\n"

    uart_puts(uart0, "AT+RESET\r\n");
    lora_log_response(300, "reset");       // expect "OK\r\nPower On\r\n"
    sleep_ms(3000);                        // wait for module reboot
    wait_aux_low(cfg::AUX_TIMEOUT_MS);

    printf("[lora] LEVEL%u applied — 336bps / BW=125kHz / SF=11\n", level);
    stdio_flush();
}

} // namespace

int main() {
    stdio_init_all();
    sleep_ms(2000);

    init_device_id();
    printf("\n=== HydraSync pico-rx v0 ===\n");
    printf("[boot] id=");
    for (int i = 0; i < 8; ++i) printf("%02x", device_id[i]);
    printf("  sleep=%us\n\n", unsigned(cfg::SLEEP_SECONDS));
    stdio_flush();

    uart_init(uart0, cfg::LORA_BAUD);
    gpio_set_function(cfg::LORA_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(cfg::LORA_RX_PIN, GPIO_FUNC_UART);

    gpio_init(cfg::LORA_AUX_PIN); gpio_set_dir(cfg::LORA_AUX_PIN, GPIO_IN);

    lora_configure_level(cfg::LORA_LEVEL);

    gpio_init(cfg::LED_PIN); gpio_set_dir(cfg::LED_PIN, GPIO_OUT);

    adc_init();
    adc_gpio_init(cfg::SENSOR_PIN);
    adc_gpio_init(cfg::BATTERY_PIN);

    while (true) {
        const uint16_t soil  = adc_oversampled(2);
        const uint16_t bat   = adc_oversampled(3);
        const uint8_t  pct   = soil_raw_to_pct(soil);
        const uint16_t mv    = bat_raw_to_mv(bat);

        printf("[%u] soil=%u%%  bat=%umV\n", seq, pct, mv);
        stdio_flush();

        if (seq == 0) {
            printf("[0] INIT — skip send\n");
            stdio_flush();
        } else {
            aquasense::Frame f{};
            std::memcpy(f.device_id, device_id, 8);
            f.seq    = seq;
            f.s1     = soil;
            f.s2     = 0;
            f.s3     = 0;
            f.bat_mv = mv;

            uint8_t buf[aquasense::FRAME_SIZE];
            aquasense::frame_pack(f, PSK_TEST, buf);

            if (!wait_aux_low(cfg::AUX_TIMEOUT_MS)) {
                printf("[%u] SKIP — lora busy\n", seq);
            } else {
                gpio_put(cfg::LED_PIN, 1);
                uart_write_blocking(uart0, buf, aquasense::FRAME_SIZE);
                sleep_ms(50);
                wait_aux_low(cfg::AUX_TIMEOUT_MS);
                gpio_put(cfg::LED_PIN, 0);
                printf("[%u] SENT\n", seq);
            }
            stdio_flush();
        }

        ++seq;
        sleep_ms(uint32_t(cfg::SLEEP_SECONDS) * 1000u);
    }
}
