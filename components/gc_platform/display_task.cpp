// Task of the status display (ADR-061). Reads snapshots, events and sensor values only; priority 1, below every other
// task of the controller, and not watched by the task watchdog: a stalled display is cosmetic.
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gcp/app.hpp"
#include "gcp/net.hpp"
#include "gcp/oled.hpp"
#include "gcp/rs485_port.hpp"

namespace gcp {

static gc::DisplayRunner* s_runner = nullptr;
static TaskHandle_t s_task = nullptr;

gc::DisplayRunner* display_runner() { return s_runner; }
uint32_t display_stack_free() { return s_task ? uxTaskGetStackHighWaterMark(s_task) : 0; }

static void display_task(void* arg) {
    App* a = static_cast<App*>(arg);
    for (;;) {
        s_runner->step(a->board.clock.mono_ms(), a->engine.snapshot(), a->log);
        vTaskDelay(pdMS_TO_TICKS(gc::DisplayRunner::kPeriodMs));
    }
}

void display_start(App& a) {
    static OledPanel panel;
    gc::DisplaySources src;
    src.sensors = [] {
        gc::SensorMonitor* m = sensor_monitor();
        return m ? m->read() : std::vector<gc::SensorView>{};
    };
    src.net = [] { return net_display_info(); };
    src.version = net_firmware_version();
    static gc::DisplayRunner runner(panel, std::move(src));
    s_runner = &runner;
    xTaskCreate(display_task, "gc_display", 6144, &a, 1, &s_task);
}

}  // namespace gcp
