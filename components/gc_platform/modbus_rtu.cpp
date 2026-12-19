#include "gcp/modbus_rtu.hpp"

#include <memory>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gc/json.hpp"
#include "gc/modbus_async.hpp"
#include "gcp/drivers.hpp"
#include "gcp/rs485_port.hpp"
#include "sdkconfig.h"

namespace gcp {

namespace {

constexpr const char* TAG = "gc_modbus";

#ifdef CONFIG_GC_MODBUS_ENABLE
constexpr bool kEnabled = true;
constexpr int kBaud = CONFIG_GC_MODBUS_BAUD;
constexpr int kAddr = CONFIG_GC_MODBUS_ADDR;
constexpr int kChannels = CONFIG_GC_MODBUS_CHANNELS;
constexpr int kTimeoutMs = CONFIG_GC_MODBUS_TIMEOUT_MS;
#else
constexpr bool kEnabled = false;
constexpr int kBaud = 9600;
constexpr int kAddr = 1;
constexpr int kChannels = 8;
constexpr int kTimeoutMs = 100;
#endif
// Hard lock of external outputs until HIL-13 has passed (docs/HARDWARE_VALIDATION.md, ADR-023).
constexpr bool kOutputsLocked = true;

struct ModbusRuntime {
    UartRs485Port uart;
    std::unique_ptr<gc::ModbusMaster> master;
    std::unique_ptr<gc::ModbusWorker> worker;
    std::unique_ptr<gc::AsyncModbusRelayDriver> module;
    bool started = false;
    bool uart_ok = false;
};

ModbusRuntime s_mb;

void worker_task(void*) {
    gc::ModbusWorker& w = *s_mb.worker;
    while (w.wait(50)) w.run_once();
    vTaskDelete(nullptr);
}

}  // namespace

void modbus_start(EspClock& clock) {
    if (!kEnabled || s_mb.started) return;
    s_mb.started = true;
    s_mb.uart_ok = s_mb.uart.open(static_cast<uint32_t>(kBaud), gc::Rs485Parity::None);
    if (!s_mb.uart_ok) {
        ESP_LOGE(TAG, "UART init failed - Modbus monitor disabled");
        return;
    }
    s_mb.master.reset(new gc::ModbusMaster(s_mb.uart, static_cast<uint32_t>(kTimeoutMs), 1));
    s_mb.worker.reset(new gc::ModbusWorker(*s_mb.master, clock, kOutputsLocked));
    s_mb.module.reset(new gc::AsyncModbusRelayDriver("mb1", *s_mb.worker, clock, static_cast<uint8_t>(kAddr),
                                                     static_cast<uint8_t>(kChannels), false));
    s_mb.worker->add(s_mb.module.get());
    // Below the engine (16) and the service task; never subscribed to the task watchdog: bus timeouts are
    // bounded (timeout x 2 attempts per frame) and nothing waits for this task.
    if (xTaskCreate(worker_task, "gc_modbus", 4096, nullptr, 4, nullptr) != pdPASS) {
        ESP_LOGE(TAG, "task creation failed - Modbus monitor disabled");
        return;
    }
    ESP_LOGW(TAG, "Modbus monitor started (addr %d, %d baud) - external outputs LOCKED (read-only)", kAddr, kBaud);
}

void modbus_diag(cJSON* o) {
    cJSON* mb = cJSON_AddObjectToObject(o, "modbus");
    gc::jadd_bool(mb, "enabled", kEnabled);
    gc::jadd_bool(mb, "outputs_locked", kOutputsLocked);
    if (!kEnabled || !s_mb.worker) {
        if (kEnabled) gc::jadd_bool(mb, "uart_ok", s_mb.uart_ok);
        return;
    }
    gc::jadd_bool(mb, "uart_ok", s_mb.uart_ok);
    gc::ModbusStats st = s_mb.worker->bus_stats();
    gc::jadd_int(mb, "requests", st.requests);
    gc::jadd_int(mb, "ok", st.ok);
    gc::jadd_int(mb, "timeouts", st.timeouts);
    gc::jadd_int(mb, "crc_errors", st.crc_errors);
    gc::jadd_int(mb, "bad_replies", st.bad_replies);
    gc::jadd_int(mb, "exceptions", st.exceptions);
    cJSON* mods = cJSON_AddArrayToObject(mb, "modules");
    for (const gc::ModbusModuleStatus& m : s_mb.worker->status()) {
        cJSON* x = cJSON_CreateObject();
        gc::jadd_str(x, "id", m.id);
        gc::jadd_int(x, "address", m.address);
        gc::jadd_bool(x, "online", m.online);
        gc::jadd_int(x, "coils", m.confirmed);
        if (m.ever_confirmed) gc::jadd_int(x, "age_ms", static_cast<int64_t>(m.confirmed_age_ms));
        gc::jadd_int(x, "version", m.version);
        gc::jadd_int(x, "failed_cycles", m.failed_cycles);
        cJSON_AddItemToArray(mods, x);
    }
}

}  // namespace gcp
