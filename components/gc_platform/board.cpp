#include "gcp/board.hpp"

#include <sys/time.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

namespace gcp {

static const char* TAG = "gc.board";
static Board* s_board = nullptr;

const char* reset_reason_str(int r) {
    switch (static_cast<esp_reset_reason_t>(r)) {
        case ESP_RST_POWERON: return "poweron";
        case ESP_RST_EXT: return "ext";
        case ESP_RST_SW: return "sw";
        case ESP_RST_PANIC: return "panic";
        case ESP_RST_INT_WDT: return "int_wdt";
        case ESP_RST_TASK_WDT: return "task_wdt";
        case ESP_RST_WDT: return "wdt";
        case ESP_RST_DEEPSLEEP: return "deepsleep";
        case ESP_RST_BROWNOUT: return "brownout";
        case ESP_RST_SDIO: return "sdio";
        case ESP_RST_USB: return "usb";
        case ESP_RST_JTAG: return "jtag";
        case ESP_RST_EFUSE: return "efuse";
        case ESP_RST_PWR_GLITCH: return "pwr_glitch";
        case ESP_RST_CPU_LOCKUP: return "cpu_lockup";
        default: return "unknown";
    }
}

static bool reason_abnormal(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_PANIC:
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:
        case ESP_RST_BROWNOUT:
        case ESP_RST_PWR_GLITCH:
        case ESP_RST_CPU_LOCKUP:
        case ESP_RST_EFUSE:
            return true;
        default:
            return false;
    }
}

static void shutdown_relays_off() {
    if (s_board) s_board->relays.emergency_off();
}

Board& board() { return *s_board; }

void board_disable_shutdown_off() { esp_unregister_shutdown_handler(shutdown_relays_off); }

Board& board_early_init() {
    static Board b;
    s_board = &b;

    // Buzzer is on a strapping pin; make sure it is a quiet output low.
    gpio_config_t bz = {};
    bz.pin_bit_mask = 1ULL << CONFIG_GC_BUZZER_GPIO;
    bz.mode = GPIO_MODE_OUTPUT;
    gpio_set_level(static_cast<gpio_num_t>(CONFIG_GC_BUZZER_GPIO), 0);
    gpio_config(&bz);
    gpio_set_level(static_cast<gpio_num_t>(CONFIG_GC_BUZZER_GPIO), 0);

    esp_reset_reason_t rr = esp_reset_reason();
    b.reset_reason = reset_reason_str(rr);
    b.reset_abnormal = reason_abnormal(rr);

    // Relays first: everything else may fail without affecting the safe output state.
    b.i2c_ok = b.i2c.init(CONFIG_GC_I2C_SDA_GPIO, CONFIG_GC_I2C_SCL_GPIO) == ESP_OK;
    if (b.i2c_ok) {
        esp_err_t e = b.relays.init(b.i2c, CONFIG_GC_TCA9554_ADDR);
        b.relays_ok = e == ESP_OK;
        if (!b.relays_ok) ESP_LOGE(TAG, "TCA9554 init failed: %s - outputs UNKNOWN", esp_err_to_name(e));
    } else {
        ESP_LOGE(TAG, "I2C init failed - outputs UNKNOWN");
    }
    esp_register_shutdown_handler(shutdown_relays_off);

    // After the relays: the LED may still show the colour from before a reset (e.g. blue "watering").
#if CONFIG_GC_LED_ORDER_GRB
    const bool grb = true;
#else
    const bool grb = false;
#endif
    b.signals.init(CONFIG_GC_LED_GPIO, grb, CONFIG_GC_BUZZER_GPIO);
    b.signals.set_led({});
    b.signals.set_buzzer(0);

    b.inputs_ok = b.inputs.init(CONFIG_GC_DI_FIRST_GPIO, CONFIG_GC_DI_ACTIVE_LOW) == ESP_OK;

    esp_err_t ne = nvs_flash_init();
    if (ne == ESP_ERR_NVS_NO_FREE_PAGES || ne == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        // Do not silently erase configuration; report and run with defaults (operator decides).
        ESP_LOGE(TAG, "NVS needs erase (%s) - running without persistent storage", esp_err_to_name(ne));
    }
    b.nvs_ok = ne == ESP_OK;

    EspRandom::seed_at_boot();

    if (b.i2c_ok && b.rtc.init(b.i2c, CONFIG_GC_PCF85063_ADDR) == ESP_OK) {
        b.rtc_present = true;
        int64_t utc = 0;
        bool valid = false;
        if (b.rtc.read(utc, valid) == ESP_OK && valid) {
            struct timeval tv = {static_cast<time_t>(utc), 0};
            settimeofday(&tv, nullptr);
            b.clock.set_valid(true);
            b.rtc_valid = true;
        }
    }
    ESP_LOGI(TAG, "reset=%s relays=%d inputs=%d rtc=%d/%d nvs=%d led=%d buzzer=%d", b.reset_reason.c_str(), b.relays_ok,
             b.inputs_ok, b.rtc_present, b.rtc_valid, b.nvs_ok, b.signals.led_ok(), b.signals.buzzer_ok());
    return b;
}

gc::Inventory board_inventory() {
    gc::Inventory inv;
    gc::OutputDriverInfo d;
    d.id = "local";
    d.channels = 8;
    d.simulated = false;
    inv.outputs.push_back(d);
    inv.inputs = 8;
    return inv;
}

}  // namespace gcp
