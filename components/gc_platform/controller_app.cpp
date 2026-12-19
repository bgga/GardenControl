#include <atomic>
#include <string>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "esp_rom_sys.h"
#include "freertos/task.h"
#include "gc/config_boot.hpp"
#include "gc/crypto.hpp"
#include "gcp/app.hpp"
#include "gcp/modbus_rtu.hpp"
#include "gcp/rs485_port.hpp"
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
      inv(board_inventory()),
      hist_flash("history"),
      history(hist_flash) {}

App& app() { return *s_app; }

// C++ exceptions are disabled: a failed allocation aborts. Record it on the console (ROM printf is
// allocation-free) so HIL can see which request size exhausted the heap before the reset.
static std::atomic<uint32_t> s_alloc_failures{0};
static void on_alloc_failed(size_t size, uint32_t caps, const char* fn) {
    s_alloc_failures.fetch_add(1);
    esp_rom_printf("gc: allocation of %u bytes failed (caps 0x%x, %s)\n", static_cast<unsigned>(size),
                   static_cast<unsigned>(caps), fn ? fn : "?");
}
uint32_t alloc_failures() { return s_alloc_failures.load(); }

#if CONFIG_SPIRAM
// cJSON builds every document from many small nodes: one 100-event history page is about 2300 allocations and
// 70-100 KB at its peak. Below CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL they all came from internal RAM, which Wi-Fi,
// lwIP and task stacks need (HIL: internal_min_free fell to 40-52 KB). Prefer PSRAM; fall back to internal RAM.
// The failed-allocation callback fires only when both fail.
static void* json_malloc(size_t n) {
    return heap_caps_malloc_prefer(n, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_DEFAULT);
}
static void json_free(void* p) { heap_caps_free(p); }
#endif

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
    gc::ConfigBootResult r = gc::load_boot_config(a.store, a.inv, bi);
    ESP_LOGI(TAG, "config load: %s rev=%u%s%s", gc::to_string(r.load), static_cast<unsigned>(r.cfg->revision),
             r.error.empty() ? "" : " rejected: ", r.error.c_str());
    return r.cfg;
}

void run_controller() {
    heap_caps_register_failed_alloc_callback(on_alloc_failed);
#if CONFIG_SPIRAM
    // Before the first JSON document (config load) and before any task that builds JSON starts.
    cJSON_Hooks hooks{json_malloc, json_free};
    cJSON_InitHooks(&hooks);
#endif
    Board& b = board();
    static App a(b);
    s_app = &a;

    gc::BootInfo bi;
    bi.reset_reason = b.reset_reason;
    bi.reset_abnormal = b.reset_abnormal;
    {
        uint8_t r[8];
        b.rng.fill(r, sizeof r);
        bi.boot_id = gc::to_hex(r, sizeof r);  // lets GardenControl Server detect restarts (docs/PROTOCOL.md)
    }
    gc::ConfigPtr cfg = load_config(a, bi);
    if (!cfg) cfg = std::make_shared<gc::Config>(gc::default_config(a.inv));

    std::string fired;
    if (b.nvs_ok && a.kv.get("sched_fired", fired)) a.engine.controller().scheduler().import_fired(fired);
    // NVS writes can stall for tens of ms: hand the data to the service task instead.
    a.engine.set_schedule_persist([](const std::string& s) { net_schedule_persist(s); });
    // Power-loss policy (ADR-040): the mode and the watering run from before this reset.
    std::string power;
    if (b.nvs_ok && a.kv.get("pl_state", power) && !a.engine.controller().import_power_state(power))
        ESP_LOGW(TAG, "power-loss record unreadable - ignored");
    a.engine.set_power_persist([](const std::string& s) { net_power_persist(s); });
    // Usage counters (ADR-043): switch-ons and ON time per relay, zone and master valve.
    std::string usage;
    if (b.nvs_ok && a.kv.get("op_counters", usage) && !a.engine.controller().usage().import_state(usage))
        ESP_LOGW(TAG, "usage counters unreadable - starting from zero");
    if (b.nvs_ok) a.engine.set_usage_persist([](const std::string& s) { net_usage_persist(s); });

    // Persistent history (partition "history"): numbering continues after the stored events; the gap covers
    // events that were still in the write queue when power was lost. Writes happen in the service task.
    a.history_ok = a.history.mount();
    if (a.history_ok) {
        a.log.set_next_seq(a.history.max_seq() + 1 + static_cast<uint32_t>(gc::HistoryStore::kQueueMax));
        a.log.set_listener([](const gc::Event& e) { app().history.enqueue(e); });
        gc::HistoryStats hs = a.history.stats();
        ESP_LOGI(TAG, "history: %u..%u, capacity ~%u events, torn records %u", static_cast<unsigned>(hs.oldest_seq),
                 static_cast<unsigned>(hs.newest_seq), static_cast<unsigned>(hs.capacity_records),
                 static_cast<unsigned>(hs.skipped_records));
    } else {
        ESP_LOGE(TAG, "history partition unusable - history kept in RAM only");
    }

    a.engine.boot(cfg, bi);
    if (!b.relays_ok) {
        gc::Command c;
        c.type = gc::CmdType::ReportAlarm;
        c.code = "expander_init_failed";
        c.severity = gc::Severity::Critical;
        a.engine.bus().post(c);
    }
    if (!b.rtc_valid) ESP_LOGW(TAG, "wall time invalid until SNTP sync - scheduler inactive");

    // Above the W5500 RX task (15) so a LAN broadcast storm cannot starve the safety loop; below
    // lwIP (18) and esp_timer (22). The engine blocks on its command bus between ticks.
    xTaskCreate(engine_task, "gc_engine", 8192, &a, 16, nullptr);
    modbus_start(b.clock);  // monitor-only, outputs locked; no-op unless CONFIG_GC_MODBUS_ENABLE
    if (rs485_manager(b.clock)) {  // field bus, off by default (ADR-052)
        sensor_monitor(&a.engine.bus());
        rs485_configure(*cfg);
    }
    signals_start(a);       // informational; reads snapshots and events only
    net_start(a);

    // Rollback protection: confirm this image only after the engine has run for a while.
    vTaskDelay(pdMS_TO_TICKS(30000));
    esp_ota_img_states_t st;
    const esp_partition_t* run = esp_ota_get_running_partition();
    if (esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        // Confirm only a healthy image: expander initialised, engine loop alive, not in FAULT.
        auto s1 = a.engine.snapshot();
        vTaskDelay(pdMS_TO_TICKS(2500));
        auto s2 = a.engine.snapshot();
        bool engine_alive = s1 != s2;  // the engine republishes its snapshot at least once per second
        if (b.relays_ok && engine_alive && s2->mode != gc::Mode::Fault) {
            ESP_LOGI(TAG, "marking image valid");
            esp_ota_mark_app_valid_cancel_rollback();
        } else {
            ESP_LOGE(TAG, "image NOT confirmed (relays_ok=%d engine_alive=%d mode=%s) - rollback on next reset",
                     b.relays_ok, engine_alive, gc::to_string(s2->mode));
        }
    }
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}

}  // namespace gcp
