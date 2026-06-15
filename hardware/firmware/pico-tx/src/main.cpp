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

// Read whatever the LR22 sends back within timeout_ms, log it, and return content in buf.
static int lora_read_response(uint32_t timeout_ms, const char* tag, char* buf, int bufsz) {
    int n = 0;
    absolute_time_t deadline = make_timeout_time_ms(timeout_ms);
    printf("[lora] %s: <", tag);
    while (!time_reached(deadline)) {
        if (uart_is_readable(uart0)) {
            uint8_t c = uart_getc(uart0);
            if (n < bufsz - 1) buf[n++] = (char)c;
            if      (c == '\r') printf("\\r");
            else if (c == '\n') printf("\\n");
            else if (c >= 0x20 && c < 0x7F) printf("%c", (char)c);
            else    printf("\\x%02x", c);
        }
    }
    buf[n] = '\0';
    printf(">\n");
    stdio_flush();
    return n;
}

// Drain UART RX, wait 1s guard, send +++\r\n, return true if "Entry AT" received.
static bool lora_try_enter_at() {
    while (uart_is_readable(uart0)) uart_getc(uart0);  // flush any queued RF data
    sleep_ms(2000);                                      // 2s guard — LEVEL0/SF11 needs longer idle
    while (uart_is_readable(uart0)) uart_getc(uart0);  // flush bytes that arrived during guard

    uart_puts(uart0, "+++\r\n");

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

void led_blink(uint8_t n, uint32_t on_ms, uint32_t off_ms) {
    for (uint8_t i = 0; i < n; ++i) {
        gpio_put(cfg::LED_PIN, 1); sleep_ms(on_ms);
        gpio_put(cfg::LED_PIN, 0); sleep_ms(off_ms);
    }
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

    gpio_init(cfg::LED_PIN); gpio_set_dir(cfg::LED_PIN, GPIO_OUT);

    bool at_ok = false;
    {
        wait_aux_low(cfg::AUX_TIMEOUT_MS);
        sleep_ms(500);  // let module finish startup output before first drain
        while (uart_is_readable(uart0)) uart_getc(uart0);
        for (int t = 1; t <= 3 && !at_ok; ++t) {
            printf("[lora] +++ attempt %d/3\n", t); stdio_flush();
            at_ok = lora_try_enter_at();
        }
        if (!at_ok) {
            // +++ may have entered AT mode but returned a binary ack (\x02) instead of
            // "Entry AT" — the module is stuck in AT mode and won't transmit LoRa.
            // Send AT+RESET blindly: if in AT mode it resets cleanly; if in transparent
            // mode it transmits 10 garbage bytes which the RX discards as a short read.
            printf("[lora] rescue: blind AT+RESET\n"); stdio_flush();
            uart_puts(uart0, "AT+RESET\r\n");
            sleep_ms(3000);
            wait_aux_low(cfg::AUX_TIMEOUT_MS);
            sleep_ms(500);
            while (uart_is_readable(uart0)) uart_getc(uart0);
            for (int t = 1; t <= 2 && !at_ok; ++t) {
                printf("[lora] +++ rescue attempt %d/2\n", t); stdio_flush();
                at_ok = lora_try_enter_at();
            }
        }
    }

    if (at_ok) {
        // AT mode entered — configure level and channel
        char buf[32], cmd[20];
        uart_puts(uart0, "AT+LEVEL\r\n");
        lora_read_response(300, "level?", buf, sizeof(buf));
        snprintf(cmd, sizeof(cmd), "AT+LEVEL%u\r\n", cfg::LORA_LEVEL);
        uart_puts(uart0, cmd);
        lora_read_response(400, "level_set", buf, sizeof(buf));
        uart_puts(uart0, "AT+CHAN\r\n");
        lora_read_response(300, "chan?", buf, sizeof(buf));
        uart_puts(uart0, "AT+SAVE\r\n");
        lora_read_response(400, "save", buf, sizeof(buf));
        uart_puts(uart0, "AT+RESET\r\n");
        lora_read_response(300, "reset", buf, sizeof(buf));
        sleep_ms(3000);
        wait_aux_low(cfg::AUX_TIMEOUT_MS);
        printf("[lora] LEVEL%u applied\n", cfg::LORA_LEVEL); stdio_flush();
        // 5 fast blinks = AT config OK
        led_blink(5, 100, 100);
    } else {
        printf("[lora] WARN: AT entry failed — using saved module config\n"); stdio_flush();
        // 2 slow blinks = AT config failed (module uses whatever is in flash)
        led_blink(2, 600, 400);
    }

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
