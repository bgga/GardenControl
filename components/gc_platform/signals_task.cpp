// Local signalling task: status LED + buzzer (ADR-030). Reads the engine snapshot and the event log only, so it
// cannot delay STOP or output switching; runs below every control task and is not watched by the task watchdog
// (a stalled LED is cosmetic). Never touches relays.
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gcp/app.hpp"
#include "sdkconfig.h"

namespace gcp {

static const char* TAG = "gc.signals";
static gc::SignalRunner* s_runner = nullptr;

gc::SignalRunner* signals_runner() { return s_runner; }

static void signals_task(void* arg) {
    App* a = static_cast<App*>(arg);
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        s_runner->step(a->board.clock.mono_ms(), a->engine.snapshot(), a->log);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(gc::SignalRunner::kPeriodMs));
    }
}

void signals_start(App& a) {
    static gc::SignalRunner runner(a.board.signals, CONFIG_GC_BUZZER_FREQ_HZ);
    s_runner = &runner;
    ESP_LOGI(TAG, "led=%d buzzer=%d tone=%d Hz", a.board.signals.led_ok(), a.board.signals.buzzer_ok(),
             CONFIG_GC_BUZZER_FREQ_HZ);
    // Priority 2: below the service task (3), network, MQTT and the engine (16).
    xTaskCreate(signals_task, "gc_signals", 4096, &a, 2, nullptr);
}

}  // namespace gcp
