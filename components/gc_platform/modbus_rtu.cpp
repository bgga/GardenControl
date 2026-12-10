#include "gcp/modbus_rtu.hpp"

#include <memory>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gc/json.hpp"
#include "gc/modbus_async.hpp"
#include "gcp/drivers.hpp"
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
    UartModbusTransport uart;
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

bool UartModbusTransport::begin(int uart_num, int tx_gpio, int rx_gpio, int de_gpio, uint32_t baud) {
    port_ = uart_num;
    uart_config_t c = {};
    c.baud_rate = static_cast<int>(baud);
    c.data_bits = UART_DATA_8_BITS;
    c.parity = UART_PARITY_DISABLE;
    c.stop_bits = UART_STOP_BITS_1;
    c.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    c.source_clk = UART_SCLK_DEFAULT;
    const uart_port_t p = static_cast<uart_port_t>(port_);
    if (uart_driver_install(p, 512, 0, 0, nullptr, 0) != ESP_OK) return false;
    if (uart_param_config(p, &c) != ESP_OK ||
        uart_set_pin(p, tx_gpio, rx_gpio, de_gpio >= 0 ? de_gpio : UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK ||
        uart_set_mode(p, de_gpio >= 0 ? UART_MODE_RS485_HALF_DUPLEX : UART_MODE_UART) != ESP_OK) {
        uart_driver_delete(p);
        return false;
    }
    // Deliver received bytes after ~4 idle characters instead of the driver default of 10, so the
    // inter-frame gap below is meaningful (frames closer than 10 characters would otherwise merge).
    uart_set_rx_timeout(p, 4);
    // Inter-frame gap: 3.5 characters (11 bits each), at least 2 ms.
    uint32_t gap_us = 38500000u / baud;
    gap_ms_ = gap_us / 1000 + 2;
    ok_ = true;
    return true;
}

size_t UartModbusTransport::transact(const uint8_t* req, size_t req_len, uint8_t* resp, size_t resp_cap,
                                     uint32_t timeout_ms) {
    if (!ok_) return 0;
    const uart_port_t p = static_cast<uart_port_t>(port_);
    uart_flush_input(p);  // drop stale/late bytes of a previous exchange
    if (uart_write_bytes(p, req, req_len) != static_cast<int>(req_len)) return 0;
    if (uart_wait_tx_done(p, pdMS_TO_TICKS(timeout_ms + 50)) != ESP_OK) return 0;
    // Transceivers without automatic echo suppression return our own frame first. For FC05 the valid
    // reply equals the request, so an echo must never be taken for an answer: with CONFIG_GC_RS485_ECHO
    // the first req_len bytes must be the echo and are dropped (HIL-13 decides: FC05 with the module
    // disconnected must time out).
#ifdef CONFIG_GC_RS485_ECHO
    for (size_t i = 0; i < req_len; ++i) {
        uint8_t ch = 0;
        if (uart_read_bytes(p, &ch, 1, pdMS_TO_TICKS(gap_ms_ + 20)) != 1 || ch != req[i]) {
            settle();
            return 0;
        }
    }
#endif
    size_t got = 0;
    // First byte within the response timeout, then until the line is idle for one inter-frame gap.
    while (got < resp_cap) {
        uint32_t wait = got == 0 ? timeout_ms : gap_ms_;
        int r = uart_read_bytes(p, resp + got, 1, pdMS_TO_TICKS(wait) ? pdMS_TO_TICKS(wait) : 1);
        if (r <= 0) break;
        got += static_cast<size_t>(r);
    }
    if (got == 0 || got == resp_cap) settle();  // late reply or garbage must not answer the next request
    return got;
}

void UartModbusTransport::settle() {
    // After a timeout or an oversized frame: let a late reply finish, then drop it.
    vTaskDelay(pdMS_TO_TICKS(gap_ms_ * 4 + 20));
    uart_flush_input(static_cast<uart_port_t>(port_));
}

void modbus_start(EspClock& clock) {
    if (!kEnabled || s_mb.started) return;
    s_mb.started = true;
    s_mb.uart_ok = s_mb.uart.begin(1, CONFIG_GC_RS485_TX_GPIO, CONFIG_GC_RS485_RX_GPIO, CONFIG_GC_RS485_DE_GPIO,
                                   static_cast<uint32_t>(kBaud));
    if (!s_mb.uart_ok) {
        ESP_LOGE(TAG, "UART init failed - Modbus monitor disabled");
        return;
    }
    s_mb.master.reset(new gc::ModbusMaster(s_mb.uart, static_cast<uint32_t>(kTimeoutMs), 1));
    s_mb.worker.reset(new gc::ModbusWorker(*s_mb.master, clock, kOutputsLocked));
    s_mb.module.reset(new gc::AsyncModbusRelayDriver("mb1", *s_mb.worker, clock, static_cast<uint8_t>(kAddr),
                                                     static_cast<uint8_t>(kChannels), false));
    s_mb.worker->add(s_mb.module.get());
    // Below the engine (10) and the service task; never subscribed to the task watchdog: bus timeouts are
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
