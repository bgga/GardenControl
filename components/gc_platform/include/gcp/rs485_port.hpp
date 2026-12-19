// RS485 on the device: UART port with the on-board transceiver, and the bus task of the RS485 manager (ADR-052).
#pragma once

#include <cstddef>
#include <cstdint>

#include "gc/rs485.hpp"
#include "gc/sensor_monitor.hpp"

namespace gcp {

class EspClock;

// UART1 on CONFIG_GC_RS485_TX/RX_GPIO. The vendor's demo drives the transceiver without a direction pin
// (CONFIG_GC_RS485_DE_GPIO = -1). One user at a time.
class UartRs485Port : public gc::IRs485Port {
public:
    bool open(uint32_t baud, gc::Rs485Parity parity) override;
    void close() override;
    bool echo() const override { return echo_.seen(); }
    size_t transact(const uint8_t* req, size_t req_len, uint8_t* resp, size_t resp_cap, uint32_t timeout_ms) override;

private:
    void settle();
    bool ok_ = false;
    uint32_t gap_ms_ = 2;
    gc::ModbusEchoFilter echo_;
};

// The manager of the RS485 tab, or nullptr when the relay monitor (CONFIG_GC_MODBUS_ENABLE) owns the UART.
// The bus task is created when the bus is enabled for the first time, so a disabled bus costs no stack.
gc::Rs485Manager* rs485_manager(EspClock& clock);
// Smoothing and alarms of the sensors on that bus (ADR-057), run by the same task. Created by the first call with a
// command bus, which has to come before rs485_configure(); nullptr returns the existing one.
gc::SensorMonitor* sensor_monitor(gc::CommandBus* commands = nullptr);
void rs485_configure(const gc::Config& cfg);  // sections rs485 and sensors
uint32_t rs485_stack_free();  // lowest free stack of the bus task since boot in bytes, 0 = not started (diagnostics)

}  // namespace gcp
