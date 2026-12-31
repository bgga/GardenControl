// Commissioning (bench test) firmware. Always disarmed: no engine, no scheduler, no network control.
// Relay tests only from the local USB console, one channel, max 5 s, explicit confirmation.
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "esp_chip_info.h"
#include "esp_console.h"
#include "esp_event.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_app_desc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gc/flow.hpp"
#include "gc/tz.hpp"
#include "gcp/app.hpp"
#include "gcp/board.hpp"
#include "gcp/eth.hpp"
#include "gcp/oled.hpp"
#include "sdkconfig.h"

namespace gcp {

static constexpr uint32_t kMaxPulseMs = 5000;

// Image kind marker (ADR-032): a firmware upload over the controller's web panel refuses this image.
__attribute__((used)) static const char kImageMarker[] = "GC-IMAGE-KIND:commissioning;";

static int cmd_info(int, char**) {
    Board& b = board();
    esp_chip_info_t ci;
    esp_chip_info(&ci);
    uint32_t flash = 0;
    esp_flash_get_size(nullptr, &flash);
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_ETH);
    const esp_app_desc_t* d = esp_app_get_description();
    printf("GardenControl COMMISSIONING firmware %s (IDF %s)\n", d->version, d->idf_ver);
    if (GC_HIL_REPORT[0] != '\0')
        printf("status: board HIL validated (report %s) - commissioning is bench use only, no valves connected\n",
               GC_HIL_REPORT);
    else
        printf("status: UNVERIFIED_HARDWARE - bench use only, no valves connected\n");
    printf("image: %.13s (not accepted by a firmware upload over the web panel)\n", kImageMarker + 14);
    printf("chip: esp32s3 rev %d.%d cores=%d flash=%" PRIu32 " bytes\n", ci.revision / 100, ci.revision % 100,
           ci.cores, flash);
    printf("eth mac (derived): %02x:%02x:%02x:%02x:%02x:%02x\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    printf("reset: %s abnormal=%d\n", b.reset_reason.c_str(), b.reset_abnormal);
    printf("i2c=%d relays(TCA9554)=%d inputs=%d rtc present=%d valid=%d nvs=%d\n", b.i2c_ok, b.relays_ok,
           b.inputs_ok, b.rtc_present, b.rtc_valid, b.nvs_ok);
    printf("heap free=%" PRIu32 " min=%" PRIu32 "\n", esp_get_free_heap_size(), esp_get_minimum_free_heap_size());
    printf("psram size=%u free=%u (0 = not found or disabled)\n",
           static_cast<unsigned>(heap_caps_get_total_size(MALLOC_CAP_SPIRAM)),
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
    return 0;
}

static int cmd_i2c_scan(int, char**) {
    Board& b = board();
    if (!b.i2c_ok) {
        printf("i2c bus not initialised\n");
        return 1;
    }
    printf("expected: 0x%02x TCA9554, 0x%02x PCF85063\n", CONFIG_GC_TCA9554_ADDR, CONFIG_GC_PCF85063_ADDR);
    for (uint16_t a = 0x08; a <= 0x77; ++a) {
        if (b.i2c.probe(a) == ESP_OK) printf("  found 0x%02x\n", a);
    }
    return 0;
}

static int cmd_relays(int, char**) {
    Board& b = board();
    uint8_t in = 0, out = 0, pol = 0, cfg = 0;
    bool ok = b.relays.read_reg(Tca9554Relays::kRegInput, in) == ESP_OK &&
              b.relays.read_reg(Tca9554Relays::kRegOutput, out) == ESP_OK &&
              b.relays.read_reg(Tca9554Relays::kRegPolarity, pol) == ESP_OK &&
              b.relays.read_reg(Tca9554Relays::kRegConfig, cfg) == ESP_OK;
    if (!ok) {
        printf("TCA9554 read failed (errors=%" PRIu32 ")\n", b.relays.error_count());
        return 1;
    }
    printf("TCA9554 input=0x%02x output=0x%02x polarity=0x%02x config=0x%02x shadow=0x%02x reinit=%" PRIu32 "\n", in,
           out, pol, cfg, b.relays.shadow(), b.relays.reinit_count());
    for (int ch = 1; ch <= 8; ++ch) printf("  K%d latch=%d pin=%d\n", ch, (out >> (ch - 1)) & 1, (in >> (ch - 1)) & 1);
    return 0;
}

static int cmd_all_off(int, char**) {
    gc::HalStatus s = board().relays.all_off();
    printf("all_off: %s\n", gc::to_string(s));
    return s == gc::HalStatus::Ok ? 0 : 1;
}

static int cmd_relay_pulse(int argc, char** argv) {
    if (argc != 4 || std::strcmp(argv[3], "CONFIRM") != 0) {
        printf("usage: relay_pulse <1-8> <ms 100-%" PRIu32 "> CONFIRM\n", kMaxPulseMs);
        printf("Bench only: relay contacts must NOT be connected to valves or mains loads.\n");
        return 1;
    }
    int ch = std::atoi(argv[1]);
    long ms = std::strtol(argv[2], nullptr, 10);
    if (ch < 1 || ch > 8 || ms < 100 || ms > static_cast<long>(kMaxPulseMs)) {
        printf("rejected: channel 1-8, duration 100-%" PRIu32 " ms\n", kMaxPulseMs);
        return 1;
    }
    Board& b = board();
    uint32_t before = 0;
    if (b.relays.read_back(before) != gc::HalStatus::Ok || before != 0) {
        printf("rejected: outputs not confirmed OFF (mask=0x%02" PRIx32 ") - run all_off\n", before);
        return 1;
    }
    printf("K%d ON for %ld ms...\n", ch, ms);
    gc::HalStatus s = b.relays.set(static_cast<uint8_t>(ch), true);
    if (s != gc::HalStatus::Ok) {
        b.relays.all_off();
        printf("write failed (%s) - all_off issued\n", gc::to_string(s));
        return 1;
    }
    vTaskDelay(pdMS_TO_TICKS(ms / 2));
    uint32_t mid = 0;
    gc::HalStatus ms_st = b.relays.read_back(mid);
    vTaskDelay(pdMS_TO_TICKS(ms - ms / 2));
    gc::HalStatus off = b.relays.set(static_cast<uint8_t>(ch), false);
    uint32_t after = 0xFF;
    gc::HalStatus as = b.relays.read_back(after);
    if (off != gc::HalStatus::Ok || as != gc::HalStatus::Ok || after != 0) {
        b.relays.all_off();
        b.relays.read_back(after);
    }
    printf("readback during pulse: %s mask=0x%02" PRIx32 " (expected 0x%02x)\n", gc::to_string(ms_st), mid,
           static_cast<unsigned>(1u << (ch - 1)));
    printf("readback after: mask=0x%02" PRIx32 " %s\n", after, after == 0 ? "OK" : "MISMATCH - CHECK HARDWARE");
    printf("Note: readback shows expander pin level only, not the relay contact state.\n");
    return after == 0 ? 0 : 1;
}

// HIL-07: I2C fault while a relay is ON. The expander keeps its latch, so the contact stays closed for the
// whole fault: all_off()/read_back() must report errors (never a false "off"), and the driver must recover
// once the bus works again.
static int cmd_i2c_fault(int argc, char** argv) {
    if (argc != 4 || std::strcmp(argv[3], "CONFIRM") != 0) {
        printf("usage: i2c_fault <1-8> <ms 100-%" PRIu32 "> CONFIRM : relay ON, TCA9554 NACKs for <ms>, then recover\n",
               kMaxPulseMs);
        printf("Bench only: relay contacts must NOT be connected to valves or mains loads.\n");
        return 1;
    }
    int ch = std::atoi(argv[1]);
    long ms = std::strtol(argv[2], nullptr, 10);
    if (ch < 1 || ch > 8 || ms < 100 || ms > static_cast<long>(kMaxPulseMs)) {
        printf("rejected: channel 1-8, duration 100-%" PRIu32 " ms\n", kMaxPulseMs);
        return 1;
    }
    Board& b = board();
    uint32_t mask = 0;
    if (b.relays.read_back(mask) != gc::HalStatus::Ok || mask != 0) {
        printf("rejected: outputs not confirmed OFF (mask=0x%02" PRIx32 ") - run all_off\n", mask);
        return 1;
    }
    // A free address on this bus (the scan found 0x20, 0x51 and 0x53).
    uint16_t bogus = 0;
    for (uint16_t a : {0x27, 0x26, 0x25}) {
        if (b.i2c.probe(a) != ESP_OK) {
            bogus = a;
            break;
        }
    }
    if (bogus == 0) {
        printf("rejected: no free test address\n");
        return 1;
    }
    if (b.relays.set(static_cast<uint8_t>(ch), true) != gc::HalStatus::Ok) {
        b.relays.all_off();
        printf("write failed - all_off issued\n");
        return 1;
    }
    uint32_t err0 = b.relays.error_count();
    printf("K%d ON; TCA9554 handle -> 0x%02x (absent) for %ld ms\n", ch, bogus, ms);
    if (b.relays.retarget_for_test(bogus) != ESP_OK) {
        b.relays.all_off();
        printf("retarget failed - all_off issued, nothing tested\n");
        return 1;
    }
    int attempts = 0, off_failed = 0, read_failed = 0;
    gc::HalStatus first_off = gc::HalStatus::Ok, first_read = gc::HalStatus::Ok;
    int64_t t_end = esp_timer_get_time() / 1000 + ms;
    while (esp_timer_get_time() / 1000 < t_end) {
        gc::HalStatus o = b.relays.all_off();
        uint32_t m = 0xFF;
        gc::HalStatus r = b.relays.read_back(m);
        if (attempts == 0) {
            first_off = o;
            first_read = r;
        }
        if (o != gc::HalStatus::Ok) ++off_failed;
        if (r != gc::HalStatus::Ok) ++read_failed;
        ++attempts;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    esp_err_t back = b.relays.retarget_for_test(CONFIG_GC_TCA9554_ADDR);
    gc::HalStatus off = b.relays.all_off();
    uint32_t after = 0xFF;
    gc::HalStatus rb = b.relays.read_back(after);
    printf("during fault: %d attempts, all_off failed %d (first: %s), read_back failed %d (first: %s)\n", attempts,
           off_failed, gc::to_string(first_off), read_failed, gc::to_string(first_read));
    printf("I2C errors counted: %" PRIu32 "\n", b.relays.error_count() - err0);
    printf("recovery: address back %s, all_off %s, readback %s mask=0x%02" PRIx32 " %s\n",
           back == ESP_OK ? "ok" : esp_err_to_name(back), gc::to_string(off), gc::to_string(rb), after,
           (back == ESP_OK && off == gc::HalStatus::Ok && rb == gc::HalStatus::Ok && after == 0) ? "OK"
                                                                                                 : "FAILED - CHECK HARDWARE");
    printf("Expected: every attempt during the fault fails (relay physically stays ON), recovery OK.\n");
    return (back == ESP_OK && off == gc::HalStatus::Ok && after == 0) ? 0 : 1;
}

static int cmd_di(int argc, char** argv) {
    Board& b = board();
    int secs = argc >= 2 ? std::atoi(argv[1]) : 0;
    if (secs < 0 || secs > 60) secs = 0;
    uint32_t last = 0xFFFFFFFF;
    int64_t end = esp_timer_get_time() + static_cast<int64_t>(secs) * 1000000;
    do {
        uint32_t m = 0;
        if (b.inputs.read(m) != gc::HalStatus::Ok) {
            printf("DI read failed\n");
            return 1;
        }
        if (m != last) {
            printf("DI energised=");
            for (int i = 0; i < 8; ++i) printf("%d", static_cast<int>((m >> i) & 1u));
            printf(" (DI1..DI8) raw_levels=0x%02" PRIx32 "\n", b.inputs.raw_levels());
            last = m;
        }
        if (secs) vTaskDelay(pdMS_TO_TICKS(20));
    } while (secs && esp_timer_get_time() < end);
    return 0;
}

static int cmd_rtc(int argc, char** argv) {
    Board& b = board();
    if (!b.rtc_present) {
        printf("PCF85063 not detected\n");
        return 1;
    }
    if (argc == 3 && std::strcmp(argv[1], "set") == 0) {
        long long t = std::strtoll(argv[2], nullptr, 10);
        esp_err_t e = b.rtc.write(t);
        printf("rtc set: %s\n", esp_err_to_name(e));
        if (e != ESP_OK) return 1;
    }
    int64_t utc = 0;
    bool valid = false;
    esp_err_t e = b.rtc.read(utc, valid);
    if (e != ESP_OK) {
        printf("rtc read failed: %s\n", esp_err_to_name(e));
        return 1;
    }
    if (!valid) printf("rtc time INVALID (oscillator stop flag or implausible)\n");
    else printf("rtc utc=%lld %s\n", static_cast<long long>(utc), gc::format_utc_iso(utc).c_str());
    return 0;
}

static int cmd_eth(int, char**) {
    EthStatus s = eth_status();
    if (!s.started) {
        esp_err_t e = eth_start(true);
        printf("eth start: %s\n", esp_err_to_name(e));
        if (e != ESP_OK) return 1;
        vTaskDelay(pdMS_TO_TICKS(3000));
        s = eth_status();
    }
    printf("eth link=%d ip=%s mac=%s rst_gpio=%d\n", s.link_up, s.ip.c_str(), s.mac.c_str(), CONFIG_GC_ETH_RST_GPIO);
    return 0;
}

// HIL-04/HIL-05: switch one relay ON, then reset the MCU in a chosen way. The TCA9554 has no reset line,
// so the relay may stay ON until board_early_init() runs again; measure that window on the bench.
// restart = esp_restart (shutdown handler runs), panic = abort() (no handler), wdt = task watchdog panic.
static int cmd_reset_test(int argc, char** argv) {
    if (argc != 4 || std::strcmp(argv[3], "CONFIRM") != 0 ||
        (std::strcmp(argv[2], "restart") != 0 && std::strcmp(argv[2], "panic") != 0 &&
         std::strcmp(argv[2], "wdt") != 0 && std::strcmp(argv[2], "restart_raw") != 0)) {
        printf("usage: reset_test <1-8> <restart|restart_raw|panic|wdt> CONFIRM\n");
        printf("Bench only: relay contacts must NOT be connected to valves or mains loads.\n");
        return 1;
    }
    int ch = std::atoi(argv[1]);
    if (ch < 1 || ch > 8) {
        printf("rejected: channel 1-8\n");
        return 1;
    }
    Board& b = board();
    uint32_t before = 0;
    if (b.relays.read_back(before) != gc::HalStatus::Ok || before != 0) {
        printf("rejected: outputs not confirmed OFF (mask=0x%02" PRIx32 ") - run all_off\n", before);
        return 1;
    }
    if (b.relays.set(static_cast<uint8_t>(ch), true) != gc::HalStatus::Ok) {
        b.relays.all_off();
        printf("write failed - all_off issued\n");
        return 1;
    }
    printf("K%d ON at t=%" PRId64 " ms; triggering %s in 1 s. After reboot run 'relays' and 'info'.\n", ch,
           esp_timer_get_time() / 1000, argv[2]);
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(1000));
    if (std::strcmp(argv[2], "restart") == 0) {
        esp_restart();  // runs the shutdown handler: relays are switched off BEFORE the reset
    } else if (std::strcmp(argv[2], "restart_raw") == 0) {
        // Without the shutdown handler: measures what the relay does through a software reset and boot.
        // A software reset does not re-sample strapping pins - for the bootloader case use the EN button.
        board_disable_shutdown_off();
        esp_restart();
    } else if (std::strcmp(argv[2], "panic") == 0) {
        abort();
    } else {
        esp_task_wdt_add(nullptr);
        volatile uint32_t spin = 0;
        for (;;) spin = spin + 1;  // never yields: task watchdog panics (CONFIG_ESP_TASK_WDT_PANIC=y)
    }
    return 0;
}

// HIL-24: colour order and brightness of the status LED (WS2812). Informational output only.
// The display has its own bus (ADR-061): nothing here touches the relay bus.
static int cmd_oled(int argc, char** argv) {
    static OledPanel panel;
    if (argc != 2 || (std::strcmp(argv[1], "sh1106") != 0 && std::strcmp(argv[1], "ssd1306") != 0 && std::strcmp(argv[1], "off") != 0)) {
        printf("usage: oled <sh1106|ssd1306|off> : frame and text on the display, SDA GPIO%d, SCL GPIO%d, 3V3\n", CONFIG_GC_OLED_SDA_GPIO,
               CONFIG_GC_OLED_SCL_GPIO);
        return 1;
    }
    if (std::strcmp(argv[1], "off") == 0) {
        panel.set_power(false);
        panel.end();
        return 0;
    }
    const bool sh = std::strcmp(argv[1], "sh1106") == 0;
    uint8_t found = 0;
    if (!panel.begin(sh ? gc::DisplayChip::Sh1106 : gc::DisplayChip::Ssd1306, 0, false, found)) {
        printf("no answer at 0x3c or 0x3d: check VCC (3V3), GND, SDA and SCL\n");
        return 1;
    }
    gc::Canvas c;
    c.rect(0, 0, gc::Canvas::kWidth - 1, gc::Canvas::kHeight - 1);
    c.text_center(14, sh ? "SH1106" : "SSD1306", gc::kFontMedium);
    c.text_center(36, "GardenControl", gc::kFontSmall);
    bool ok = panel.set_contrast(150);
    for (int p = 0; ok && p < gc::Canvas::kPages; ++p) ok = panel.write_page(static_cast<uint8_t>(p), &c.frame()[static_cast<size_t>(p) * gc::Canvas::kWidth]);
    ok = ok && panel.set_power(true);
    printf("0x%02x: %s\n", found, ok ? "image sent; the frame must touch all four edges, otherwise try the other chip" : "transfer failed");
    return ok ? 0 : 1;
}

static int cmd_led(int argc, char** argv) {
    Board& b = board();
    if (!b.signals.led_ok()) {
        printf("status LED not available (GPIO %d, see log)\n", CONFIG_GC_LED_GPIO);
        return 1;
    }
    gc::Rgb c;
    if (argc == 2 && std::strcmp(argv[1], "off") == 0) {
    } else if (argc == 4) {
        long v[3];
        for (int i = 0; i < 3; ++i) {
            v[i] = std::strtol(argv[i + 1], nullptr, 10);
            if (v[i] < 0 || v[i] > 255) {
                printf("rejected: values 0-255\n");
                return 1;
            }
        }
        c = {static_cast<uint8_t>(v[0]), static_cast<uint8_t>(v[1]), static_cast<uint8_t>(v[2])};
    } else {
        printf("usage: led <r 0-255> <g 0-255> <b 0-255> | led off   (e.g. led 40 0 0 = dim red)\n");
        return 1;
    }
    b.signals.set_led(c);
#if CONFIG_GC_LED_ORDER_GRB
    const char* order = "GRB";
#else
    const char* order = "RGB";
#endif
    printf("LED <- R%u G%u B%u (wire order %s, GPIO %d). Record the colour you SEE in HIL-24.\n", c.r, c.g, c.b,
           order, CONFIG_GC_LED_GPIO);
    return 0;
}

// HIL-25: buzzer tone. Blocks the console for at most 2 s.
// HIL-27: Wi-Fi radio and antenna check. Passive information only: scans, never connects or transmits data.
static int cmd_wifi_scan(int, char**) {
    static bool up = false;
    if (!up) {
        esp_err_t e = esp_netif_init();
        if (e == ESP_OK || e == ESP_ERR_INVALID_STATE) e = esp_event_loop_create_default();
        if (e == ESP_OK || e == ESP_ERR_INVALID_STATE) {
            esp_netif_create_default_wifi_sta();
            wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
            e = esp_wifi_init(&ic);
        }
        if (e == ESP_OK) esp_wifi_set_storage(WIFI_STORAGE_RAM);
        if (e == ESP_OK) esp_wifi_set_country_code(CONFIG_GC_WIFI_COUNTRY, true);
        if (e == ESP_OK) e = esp_wifi_set_mode(WIFI_MODE_STA);
        if (e == ESP_OK) e = esp_wifi_start();
        if (e != ESP_OK) {
            printf("wifi init failed: %s\n", esp_err_to_name(e));
            return 1;
        }
        up = true;
    }
    wifi_scan_config_t sc = {};
    sc.show_hidden = false;
    esp_err_t e = esp_wifi_scan_start(&sc, true);
    if (e != ESP_OK) {
        printf("scan failed: %s\n", esp_err_to_name(e));
        return 1;
    }
    uint16_t n = 20;
    wifi_ap_record_t recs[20];
    esp_wifi_scan_get_ap_records(&n, recs);
    printf("%u networks (strongest first; RSSI > -70 dBm is good, < -80 dBm unreliable):\n", n);
    for (uint16_t i = 0; i < n; ++i)
        printf("  %4d dBm  ch %2u  auth %d  %.32s\n", recs[i].rssi, recs[i].primary, recs[i].authmode,
               reinterpret_cast<const char*>(recs[i].ssid));
    return 0;
}

static int cmd_beep(int argc, char** argv) {
    Board& b = board();
    if (!b.signals.buzzer_ok()) {
        printf("buzzer not available (GPIO %d, see log)\n", CONFIG_GC_BUZZER_GPIO);
        return 1;
    }
    long ms = argc >= 2 ? std::strtol(argv[1], nullptr, 10) : 200;
    long hz = argc >= 3 ? std::strtol(argv[2], nullptr, 10) : CONFIG_GC_BUZZER_FREQ_HZ;
    if (argc > 3 || ms < 10 || ms > 2000 || hz < 200 || hz > 10000) {
        printf("usage: beep [ms 10-2000, default 200] [Hz 200-10000, default %d]\n", CONFIG_GC_BUZZER_FREQ_HZ);
        return 1;
    }
    printf("buzzer %ld Hz for %ld ms\n", hz, ms);
    b.signals.set_buzzer(static_cast<uint16_t>(hz));
    vTaskDelay(pdMS_TO_TICKS(ms));
    b.signals.set_buzzer(0);
    return 0;
}

// Pulses of a flow sensor, e.g. blown through by mouth (HIL-40). Litres per minute by the formula of the YF-B10.
static int cmd_pulses(int argc, char** argv) {
    static PulseCounter counter(board().inputs);
    const int ch = argc >= 2 ? std::atoi(argv[1]) : 0;
    const int secs = argc >= 3 ? std::atoi(argv[2]) : 10;
    if (argc < 2 || argc > 3 || ch < 1 || ch > 8 || secs < 1 || secs > 60) {
        printf("usage: pulses <1-8> [seconds 1-60, default 10]\n");
        return 1;
    }
    if (!counter.select(static_cast<uint8_t>(ch))) {
        printf("pulse counter not available\n");
        return 1;
    }
    const gc::FlowCfg yf_b10;
    uint32_t last = 0, now = 0;
    int64_t at = esp_timer_get_time();
    bool ok = true;
    for (int i = 0; i < secs && ok; ++i) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        ok = counter.read(now);
        const int64_t t = esp_timer_get_time();
        const double hz = static_cast<double>(now - last) * 1e6 / static_cast<double>(t - at);
        printf("DI%d pulses=%" PRIu32 " rate=%.1f Hz, YF-B10 formula: %.1f l/min\n", ch, now, hz, gc::flow_lpm(yf_b10, hz));
        last = now;
        at = t;
    }
    counter.select(0);
    if (!ok) printf("read failed\n");
    return ok ? 0 : 1;
}

static int cmd_reboot(int, char**) {
    esp_restart();
    return 0;
}

static void reg(const char* name, const char* help, esp_console_cmd_func_t fn) {
    esp_console_cmd_t c = {};
    c.command = name;
    c.help = help;
    c.func = fn;
    ESP_ERROR_CHECK(esp_console_cmd_register(&c));
}

void run_commissioning() {
    Board& b = board();
    (void)b;
    esp_console_repl_t* repl = nullptr;
    esp_console_repl_config_t rc = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    rc.prompt = "gc-commission>";
    rc.max_cmdline_length = 128;
#if CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
    esp_console_dev_usb_serial_jtag_config_t dc = ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_usb_serial_jtag(&dc, &rc, &repl));
#else
    esp_console_dev_uart_config_t dc = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_uart(&dc, &rc, &repl));
#endif
    esp_console_register_help_command();
    reg("info", "Firmware, chip, reset reason and peripheral status", cmd_info);
    reg("i2c_scan", "Probe I2C addresses 0x08-0x77", cmd_i2c_scan);
    reg("relays", "Read TCA9554 registers (latch and pin levels)", cmd_relays);
    reg("all_off", "Force all relays OFF", cmd_all_off);
    reg("relay_pulse", "relay_pulse <1-8> <ms<=5000> CONFIRM : bench pulse of one relay", cmd_relay_pulse);
    reg("i2c_fault", "i2c_fault <1-8> <ms<=5000> CONFIRM : relay ON, expander NACKs, then recovery (HIL-07)",
        cmd_i2c_fault);
    reg("di", "di [seconds<=60] : show DI1..DI8 (watch changes)", cmd_di);
    reg("pulses", "pulses <1-8> [seconds<=60] : count the pulses of a flow sensor on an input (HIL-40)", cmd_pulses);
    reg("rtc", "rtc [set <unix_utc>] : read or set PCF85063", cmd_rtc);
    reg("eth", "Start W5500 Ethernet (DHCP) and show link/IP", cmd_eth);
    reg("reset_test", "reset_test <1-8> <restart|restart_raw|panic|wdt> CONFIRM : relay state across MCU reset (HIL-04/05)",
        cmd_reset_test);
    reg("led", "led <r> <g> <b> | led off : status LED colour (HIL-24)", cmd_led);
    reg("oled", "oled <sh1106|ssd1306|off> : status display on its own I2C bus (HIL-39)", cmd_oled);
    reg("beep", "beep [ms] [Hz] : buzzer tone (HIL-25)", cmd_beep);
    reg("wifi_scan", "Scan Wi-Fi networks and RSSI (antenna check, HIL-27)", cmd_wifi_scan);
    reg("reboot", "Restart", cmd_reboot);
    printf("\n*** GardenControl COMMISSIONING firmware - DISARMED, no schedules, no remote control ***\n");
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}

}  // namespace gcp
