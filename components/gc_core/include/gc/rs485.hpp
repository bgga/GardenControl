// RS485 field bus manager (ADR-052): owns the bus, polls the configured modules and scans for new ones.
// Polling and scanning only read (FC03/FC04). The single write is the address of an analog input module, on an
// explicit request (ADR-056). Nothing in the irrigation logic waits for the bus.
//
// One worker (FreeRTOS task on the device, std::thread in the simulator) does all bus I/O:
//   while (m.wait()) m.run_once();
// configure(), request_scan() and status() may be called from any thread and never touch the bus.
//
// Register map of the Waveshare Modbus RTU Analog Input 8CH (SKU 25821), protocol V2, checked 2026-12-19:
// https://www.waveshare.com/wiki/Modbus_RTU_Analog_Input_8CH
//   FC04 0x0000..0x0007 = inputs 1..8 (unit depends on the range), FC03 0x1000..0x1007 = range of inputs 1..8,
//   FC03/FC06 0x4000 = device address (factory: 1), FC03 0x8000 = software version x 100.
#pragma once

#include <array>
#include <atomic>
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
    uint32_t sample = 0;             // number of the last valid reply on this bus, 0 = none: tells a new sample from a repeated look
    uint64_t sample_ms = 0;          // when it came (monotonic)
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

// Moving a module to a free address (ADR-056). New modules all answer at the factory address, so it is never given out
// and every module has to leave it.
enum class Rs485AssignState : uint8_t { Idle, Running, Done, Failed };

struct Rs485AssignStatus {
    Rs485AssignState state = Rs485AssignState::Idle;
    uint8_t from = 0;
    uint8_t to = 0;  // 0 until a free address is found
    // Failed: no_module (nobody answers at `from`), unsupported (not an analog input module), address_conflict
    // (unclear replies: probably two modules at `from`), no_free_address, not_changed (the module kept its address),
    // module_lost (it answers at neither address), bus_changed.
    const char* error = "";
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
    Rs485AssignStatus assign;
};

class Rs485Manager {
public:
    static constexpr uint32_t kPollMs = 1000;
    static constexpr uint32_t kOfflinePollMs = 5000;
    static constexpr uint32_t kInfoMs = 60000;   // range codes are read again at this interval
    static constexpr uint8_t kOfflineAfter = 3;  // consecutive polls without a valid reply
    static constexpr uint32_t kTimeoutMs = 200;
    static constexpr uint32_t kScanTimeoutMs = 100;
    static constexpr uint32_t kAssignCheckMs = 200;    // between looks for the module at its new address
    static constexpr uint32_t kAssignGiveUpMs = 3000;

    Rs485Manager(IRs485Port& port, IClock& clock);

    void configure(const Rs485Cfg& cfg);
    // Probes the addresses first..last in the background. "" or an error code: rs485_disabled, rs485_busy, bad_request.
    std::string request_scan(uint32_t first, uint32_t last);
    // Moves the analog input module at `address` to the lowest free one above the factory address, in the background.
    // The configuration is not touched: the caller stores the new address. "" or rs485_disabled, rs485_busy, bad_request.
    std::string request_assign(uint32_t address);
    Rs485Status status() const;
    uint32_t polls() const { return polls_.load(); }  // changes whenever the module part of status() may have changed

    // Worker context. wait() returns false once stop() was requested.
    bool wait();
    void run_once();
    void stop();

private:
    struct Module {
        Rs485ModuleStatus st;
        uint64_t next_poll_ms = 0;
        uint64_t next_info_ms = 0;
        uint8_t fails = 0;  // consecutive
    };
    void apply(const Rs485Cfg& cfg);
    void poll(size_t index, uint64_t now);
    void scan_step();
    void assign_step(uint64_t now);
    const char* start_assign(uint8_t from, uint8_t& to);
    void finish_assign(const char* error);  // "" = done

    IRs485Port& port_;
    IClock& clock_;
    ModbusMaster bus_;
    ModbusMaster scan_bus_;  // same port, no retries, own statistics
    // Worker only:
    bool port_open_ = false;
    uint32_t open_baud_ = 0;
    Rs485Parity open_parity_ = Rs485Parity::None;
    bool assign_written_ = false;
    uint64_t assign_next_ms_ = 0;
    uint64_t assign_deadline_ms_ = 0;
    uint32_t samples_ = 0;
    std::atomic<uint32_t> polls_{0};

    mutable std::mutex mu_;  // never held during bus I/O
    std::condition_variable cv_;
    Rs485Cfg cfg_;  // latest configuration
    bool cfg_pending_ = false;
    bool stop_ = false;
    Rs485BusState state_ = Rs485BusState::Off;
    std::vector<Module> modules_;  // resized by the worker only
    Rs485ScanStatus scan_;
    Rs485AssignStatus assign_;
};

// GET /api/v1/rs485 (docs/API.md).
Json rs485_json(const Rs485Status& s, bool simulated);

}  // namespace gc
