// RS485 field bus manager (ADR-052): owns the bus, polls the configured modules and scans for new ones.
// Read-only by construction: it only ever sends FC03/FC04. Nothing in the irrigation logic waits for it.
//
// One worker (FreeRTOS task on the device, std::thread in the simulator) does all bus I/O:
//   while (m.wait()) m.run_once();
// configure(), request_scan() and status() may be called from any thread and never touch the bus.
//
// Register map of the Waveshare Modbus RTU Analog Input 8CH (SKU 25821), protocol V2, checked 2026-12-19:
// https://www.waveshare.com/wiki/Modbus_RTU_Analog_Input_8CH
//   FC04 0x0000..0x0007 = inputs 1..8 (unit depends on the range), FC03 0x1000..0x1007 = range of inputs 1..8,
//   FC03 0x4000 = device address, FC03 0x8000 = software version x 100.
#pragma once

#include <array>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "gc/config.hpp"
#include "gc/hal.hpp"
#include "gc/json.hpp"
#include "gc/modbus.hpp"

namespace gc {

// The serial port with its transceiver. Called by the bus worker only, except echo().
class IRs485Port : public IModbusTransport {
public:
    virtual bool open(uint32_t baud, Rs485Parity parity) = 0;  // 8 data bits, 1 stop bit
    virtual void close() = 0;
    virtual bool echo() const { return false; }  // the transceiver returns our own frames (dropped by the port)
};

constexpr size_t kRs485Channels = kRs485ModuleInputs;

struct Rs485ModuleStatus {
    Rs485ModuleCfg cfg;
    bool online = false;
    bool ever = false;               // at least one reading since the module was configured
    uint64_t age_ms = 0;             // age of the readings (valid when ever)
    uint16_t version = 0;            // software version x 100, 0 = unknown
    uint32_t failed_polls = 0;
    bool ranges_known = false;
    std::array<uint16_t, kRs485Channels> ranges{};  // 0x1000.. codes: 0/1 voltage, 2 = 0-20 mA, 3 = 4-20 mA, 4 raw
    std::array<uint16_t, kRs485Channels> values{};  // mV, uA or raw code, by range
};

struct Rs485Found {
    uint8_t address = 0;
    bool analog8 = false;  // false: a Modbus device this firmware has no support for
    uint16_t version = 0;
};

enum class Rs485ScanState : uint8_t { Idle, Running, Done };

struct Rs485ScanStatus {
    Rs485ScanState state = Rs485ScanState::Idle;
    uint8_t first = 0, last = 0;
    uint8_t next = 0;      // address probed next while running
    uint32_t garbled = 0;  // addresses with an unreadable reply: wrong line settings, noise or two equal addresses
    std::vector<Rs485Found> found;
};

enum class Rs485BusState : uint8_t { Off, Starting, Ok, PortError };
const char* to_string(Rs485BusState s);

struct Rs485Status {
    Rs485BusState bus = Rs485BusState::Off;
    uint32_t baud = 0;
    Rs485Parity parity = Rs485Parity::None;
    bool echo = false;
    ModbusStats stats;  // polling only; a scan times out on every free address by design
    std::vector<Rs485ModuleStatus> modules;
    Rs485ScanStatus scan;
};

class Rs485Manager {
public:
    static constexpr uint32_t kPollMs = 1000;
    static constexpr uint32_t kOfflinePollMs = 5000;
    static constexpr uint32_t kInfoMs = 60000;   // range codes are read again at this interval
    static constexpr uint8_t kOfflineAfter = 3;  // consecutive polls without a valid reply
    static constexpr uint32_t kTimeoutMs = 200;
    static constexpr uint32_t kScanTimeoutMs = 100;

    Rs485Manager(IRs485Port& port, IClock& clock);

    void configure(const Rs485Cfg& cfg);
    // Probes the addresses first..last in the background. "" or an error code: rs485_disabled, rs485_busy, bad_request.
    std::string request_scan(uint32_t first, uint32_t last);
    Rs485Status status() const;

    // Worker context. wait() returns false once stop() was requested.
    bool wait();
    void run_once();
    void stop();

private:
    struct Module {
        Rs485ModuleStatus st;
        uint64_t read_ms = 0;
        uint64_t next_poll_ms = 0;
        uint64_t next_info_ms = 0;
        uint8_t fails = 0;  // consecutive
    };
    void apply(const Rs485Cfg& cfg);
    void poll(size_t index, uint64_t now);
    void scan_step();

    IRs485Port& port_;
    IClock& clock_;
    ModbusMaster bus_;
    ModbusMaster scan_bus_;  // same port, no retries, own statistics
    // Worker only:
    bool port_open_ = false;
    uint32_t open_baud_ = 0;
    Rs485Parity open_parity_ = Rs485Parity::None;

    mutable std::mutex mu_;  // never held during bus I/O
    std::condition_variable cv_;
    Rs485Cfg cfg_;  // latest configuration
    bool cfg_pending_ = false;
    bool stop_ = false;
    Rs485BusState state_ = Rs485BusState::Off;
    std::vector<Module> modules_;  // resized by the worker only
    Rs485ScanStatus scan_;
};

// GET /api/v1/rs485 (docs/API.md).
Json rs485_json(const Rs485Status& s, bool simulated);

}  // namespace gc
