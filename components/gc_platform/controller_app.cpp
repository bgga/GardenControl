#include <string>

#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gcp/app.hpp"
#include "gcp/net.hpp"
#include "sdkconfig.h"

namespace gcp {

static const char* TAG = "gc.app";
static App* s_app = nullptr;

App::App(Board& b)
    : board(b),
      outs({&b.relays}),
      log(256),
      engine(b.clock, outs, &b.inputs, log, 8),
      kv("gc"),
      store(kv),
      inv(board_inventory()) {}

App& app() { return *s_app; }

static void engine_task(void* arg) {
    App* a = static_cast<App*>(arg);
    ESP_ERROR_CHECK(esp_task_wdt_add(nullptr));
    for (;;) {
        a->engine.step(CONFIG_GC_ENGINE_TICK_MS);
        esp_task_wdt_reset();
    }
}

static gc::ConfigPtr load_config(App& a, gc::BootInfo& bi) {
    if (!a.board.nvs_ok) {
        bi.config_corrupt = true;
        return nullptr;
    }
    std::string payload;
    uint32_t rev = 0;
    gc::ConfigStore::Load l = a.store.load(payload, rev);
    ESP_LOGI(TAG, "config load: %s rev=%u", gc::to_string(l), static_cast<unsigned>(rev));
    if (l == gc::ConfigStore::Load::Empty) return nullptr;
    if (l == gc::ConfigStore::Load::Corrupt) {
        bi.config_corrupt = true;
        return nullptr;
    }
    auto c = std::make_shared<gc::Config>();
    gc::Errors errs;
    if (!gc::config_from_text(payload, *c, errs) || !gc::validate_config(*c, a.inv, errs)) {
        ESP_LOGE(TAG, "stored config invalid: %s %s", errs.empty() ? "" : errs[0].path.c_str(),
                 errs.empty() ? "" : errs[0].code.c_str());
        bi.config_corrupt = true;
        return nullptr;
    }
    c->revision = rev;
    bi.config_loaded = true;
    return c;
}

void run_controller() {
    Board& b = board();
    static App a(b);
    s_app = &a;

    gc::BootInfo bi;
    bi.reset_reason = b.reset_reason;
    bi.reset_abnormal = b.reset_abnormal;
    gc::ConfigPtr cfg = load_config(a, bi);
    if (!cfg) cfg = std::make_shared<gc::Config>(gc::default_config(a.inv));

    std::string fired;
    if (b.nvs_ok && a.kv.get("sched_fired", fired)) a.engine.controller().scheduler().import_fired(fired);
    // NVS writes can stall for tens of ms: hand the data to the service task instead.
    a.engine.set_schedule_persist([](const std::string& s) { net_schedule_persist(s); });

    a.engine.boot(cfg, bi);
    if (!b.relays_ok) {
        gc::Command c;
        c.type = gc::CmdType::ReportAlarm;
        c.code = "expander_init_failed";
        c.severity = gc::Severity::Critical;
        a.engine.bus().post(c);
    }
    if (!b.rtc_valid) ESP_LOGW(TAG, "wall time invalid until SNTP sync - scheduler inactive");

    xTaskCreate(engine_task, "gc_engine", 8192, &a, 10, nullptr);
    net_start(a);

    // Rollback protection: confirm this image only after the engine has run for a while.
    vTaskDelay(pdMS_TO_TICKS(30000));
    esp_ota_img_states_t st;
    const esp_partition_t* run = esp_ota_get_running_partition();
    if (esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(TAG, "marking image valid");
        esp_ota_mark_app_valid_cancel_rollback();
    }
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}

}  // namespace gcp
