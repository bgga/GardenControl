#include "gcp/rs485_port.hpp"

#include <cstring>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gcp/drivers.hpp"
#include "sdkconfig.h"

namespace gcp {

namespace {

constexpr const char* TAG = "gc_rs485";
constexpr uart_port_t kUart = UART_NUM_1;

TickType_t ticks(uint32_t ms) {
    const TickType_t t = pdMS_TO_TICKS(ms);
    return t ? t : 1;
}

}  // namespace

bool UartRs485Port::open(uint32_t baud, gc::Rs485Parity parity) {
    close();
    uart_config_t c = {};
    c.baud_rate = static_cast<int>(baud);
    c.data_bits = UART_DATA_8_BITS;
    c.parity = parity == gc::Rs485Parity::Even  ? UART_PARITY_EVEN
               : parity == gc::Rs485Parity::Odd ? UART_PARITY_ODD
                                                : UART_PARITY_DISABLE;
    c.stop_bits = UART_STOP_BITS_1;
    c.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    c.source_clk = UART_SCLK_DEFAULT;
    constexpr int de = CONFIG_GC_RS485_DE_GPIO;
    if (uart_driver_install(kUart, 512, 0, 0, nullptr, 0) != ESP_OK) return false;
    if (uart_param_config(kUart, &c) != ESP_OK ||
        uart_set_pin(kUart, CONFIG_GC_RS485_TX_GPIO, CONFIG_GC_RS485_RX_GPIO, de >= 0 ? de : UART_PIN_NO_CHANGE,
                     UART_PIN_NO_CHANGE) != ESP_OK ||
        uart_set_mode(kUart, de >= 0 ? UART_MODE_RS485_HALF_DUPLEX : UART_MODE_UART) != ESP_OK) {
        uart_driver_delete(kUart);
        return false;
    }
    // Deliver received bytes after ~4 idle characters instead of the driver default of 10, so the
    // inter-frame gap below is meaningful (frames closer than 10 characters would otherwise merge).
    uart_set_rx_timeout(kUart, 4);
    // Inter-frame gap: 3.5 characters (11 bits each), at least 2 ms.
    gap_ms_ = 38500000u / baud / 1000 + 2;
    echo_.reset();
    ok_ = true;
    return true;
}

void UartRs485Port::close() {
    if (ok_) uart_driver_delete(kUart);
    ok_ = false;
}

size_t UartRs485Port::transact(const uint8_t* req, size_t req_len, uint8_t* resp, size_t resp_cap, uint32_t timeout_ms) {
    if (!ok_) return 0;
    uart_flush_input(kUart);  // drop stale/late bytes of a previous exchange
    if (uart_write_bytes(kUart, req, req_len) != static_cast<int>(req_len)) return 0;
    if (uart_wait_tx_done(kUart, ticks(timeout_ms + 50)) != ESP_OK) return 0;
    size_t got = 0;
    bool echo_dropped = false;
    while (got < resp_cap) {
        // First byte within the response timeout, then until the line is idle for one inter-frame gap.
        const int r = uart_read_bytes(kUart, resp + got, 1, ticks(got == 0 ? timeout_ms : gap_ms_));
        if (r > 0) {
            got += static_cast<size_t>(r);
            continue;
        }
        const size_t drop = echo_dropped ? 0 : echo_.leading_echo(req, req_len, resp, got);
        if (drop == 0) break;
        echo_dropped = true;
        got -= drop;
        std::memmove(resp, resp + drop, got);
        if (got) break;  // the reply followed its request without a gap; otherwise it is still to come
    }
    if (got == 0 || got == resp_cap) settle();  // late reply or garbage must not answer the next request
    return got;
}

void UartRs485Port::settle() {
    // After a timeout or an oversized frame: let a late reply finish, then drop it.
    vTaskDelay(ticks(gap_ms_ * 4 + 20));
    uart_flush_input(kUart);
}

#ifdef CONFIG_GC_MODBUS_ENABLE

gc::Rs485Manager* rs485_manager(EspClock&) { return nullptr; }
gc::SensorMonitor* sensor_monitor(gc::CommandBus*) { return nullptr; }
void rs485_configure(const gc::Config&) {}
uint32_t rs485_stack_free() { return 0; }

#else

namespace {

gc::Rs485Manager* s_manager = nullptr;
gc::SensorMonitor* s_monitor = nullptr;
TaskHandle_t s_task = nullptr;

void bus_task(void*) {
    while (s_manager->wait()) {
        s_manager->run_once();
        if (s_monitor) s_monitor->tick();
    }
    vTaskDelete(nullptr);
}

}  // namespace

gc::Rs485Manager* rs485_manager(EspClock& clock) {
    static UartRs485Port port;
    static gc::Rs485Manager manager(port, clock);
    s_manager = &manager;
    return s_manager;
}

gc::SensorMonitor* sensor_monitor(gc::CommandBus* commands) {
    if (!s_monitor && s_manager && commands) {
        static gc::SensorMonitor monitor(*s_manager, *commands);
        s_monitor = &monitor;
    }
    return s_monitor;
}

void rs485_configure(const gc::Config& c) {
    if (!s_manager) return;
    const gc::Rs485Cfg& cfg = c.rs485;
    s_manager->configure(cfg);
    if (s_monitor) s_monitor->configure(c.sensors);
    if (!cfg.enabled || s_task) return;
    // Below the engine (16) and the network; not subscribed to the task watchdog: every bus wait is bounded and
    // nothing waits for this task.
    if (xTaskCreate(bus_task, "gc_rs485", 4096, nullptr, 4, &s_task) != pdPASS) s_task = nullptr;
    if (s_task) ESP_LOGI(TAG, "bus task started (%u baud, read-only)", static_cast<unsigned>(cfg.baud));
    else ESP_LOGE(TAG, "bus task creation failed - RS485 stays off");
}

uint32_t rs485_stack_free() { return s_task ? uxTaskGetStackHighWaterMark(s_task) : 0; }

#endif

}  // namespace gcp
