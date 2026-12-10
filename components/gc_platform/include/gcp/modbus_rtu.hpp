// RS485 Modbus RTU on the device: UART transport + dedicated FreeRTOS worker task (ADR-023).
//
// External (Modbus) outputs are LOCKED in this firmware: the worker only reads the module (coil status,
// version) and never writes to the bus; the module is not registered in SafeOutputs, so no zone can be
// mapped to it. Unlocking requires a code change after the hardware gate (HIL-13) has passed.
#pragma once

#include <cstddef>
#include <cstdint>

#include "gc/modbus.hpp"

struct cJSON;

namespace gcp {

class EspClock;

class UartModbusTransport : public gc::IModbusTransport {
public:
    // de_gpio < 0: transceiver with automatic direction control.
    bool begin(int uart_num, int tx_gpio, int rx_gpio, int de_gpio, uint32_t baud);
    size_t transact(const uint8_t* req, size_t req_len, uint8_t* resp, size_t resp_cap, uint32_t timeout_ms) override;
    bool ready() const { return ok_; }

private:
    void settle();
    int port_ = -1;
    bool ok_ = false;
    uint32_t gap_ms_ = 2;
};

// Starts the monitor-only Modbus worker task when CONFIG_GC_MODBUS_ENABLE is set. Safe to call once.
void modbus_start(EspClock& clock);
// Adds a "modbus" object to the diagnostics JSON (enabled=false when the feature is off).
void modbus_diag(cJSON* o);

}  // namespace gcp
