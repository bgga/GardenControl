// Non-blocking Modbus relay outputs: the engine only touches in-memory state; a dedicated worker
// (FreeRTOS task on the device, std::thread in the simulator) owns the RS485 bus.
//
// Engine side (AsyncModbusRelayDriver as IOutputDriver), never blocks on the bus:
//   set()/all_off()  record the desired coil mask and wake the worker. Ok = accepted while the module
//                    is online; Timeout = module offline (ON requests are then discarded, OFF requests are
//                    kept and applied when the bus returns); NotAvailable = outputs locked.
//   read_back()      in-flight command (< kSettleMs): the desired mask; command not confirmed in time:
//                    the LAST KNOWN PHYSICAL coil mask (so SafeOutputs sees a mismatch -> UNKNOWN/FAULT);
//                    settled but stale/offline: Timeout (readback_failed); otherwise the confirmed mask.
// Worker side (ModbusWorker::run_once): applies new commands OFF-before-ON, verifies by reading the
// coils, polls periodically, switches off coils that are on without being desired, and never re-applies
// an ON that was not freshly commanded (no blind resync after a bus/power loss).
//
// outputs_locked: the worker never writes to the bus (read-only monitoring) and the driver refuses every
// command. Used on the device until the hardware gate for external outputs has passed (ADR-022/023).
#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "gc/hal.hpp"
#include "gc/modbus.hpp"

namespace gc {

class ModbusWorker;

struct ModbusModuleStatus {
    std::string id;
    uint8_t address = 0;
    bool online = false;
    bool ever_confirmed = false;
    bool locked = false;
    uint32_t desired = 0;
    uint32_t confirmed = 0;
    uint64_t confirmed_age_ms = 0;  // UINT64_MAX when never confirmed
    bool pending = false;
    uint16_t version = 0;           // 0x8000 register, 0 = unknown
    uint32_t failed_cycles = 0;
    uint32_t unsolicited_off = 0;   // coils found ON without being desired and switched off
};

class AsyncModbusRelayDriver : public IOutputDriver {
public:
    static constexpr uint32_t kSettleMs = 1500;  // a command must be applied and verified within this time
    static constexpr uint32_t kStaleMs = 2500;   // older confirmations are not trusted
    static constexpr uint8_t kOfflineAfter = 2;  // consecutive failed service cycles

    AsyncModbusRelayDriver(std::string id, ModbusWorker& worker, IClock& clock, uint8_t slave_addr,
                           uint8_t channels = 8, bool simulated = false);
    const char* id() const override { return id_.c_str(); }
    uint8_t channel_count() const override { return n_; }
    bool simulated() const override { return sim_; }
    bool remote() const override { return true; }
    HalStatus set(uint8_t channel, bool on) override;
    HalStatus all_off() override;
    HalStatus read_back(uint32_t& mask) override;
    bool pending() override;
    ModbusModuleStatus status() const;

private:
    friend class ModbusWorker;
    void service(ModbusMaster& bus, bool locked, uint64_t now);  // worker context only
    void wake();

    std::string id_;
    ModbusWorker& w_;
    IClock& clock_;
    uint8_t addr_;
    uint8_t n_;
    bool sim_;
    mutable std::mutex mu_;  // leaf lock; never held during bus I/O
    uint32_t desired_ = 0;
    uint32_t confirmed_ = 0;
    uint32_t seq_ = 0;          // incremented by every engine command
    uint32_t applied_seq_ = 0;  // last command sequence written by the worker
    bool ever_ = false;
    bool online_ = false;
    uint64_t confirmed_ms_ = 0;
    uint64_t pending_since_ = 0;  // 0 = nothing in flight
    uint64_t last_poll_ms_ = 0;
    uint32_t consecutive_fail_ = 0;
    uint32_t failed_cycles_ = 0;
    uint32_t unsolicited_off_ = 0;
    uint16_t version_ = 0;
    bool version_tried_ = false;
};

class ModbusWorker {
public:
    static constexpr uint32_t kPollMs = 500;
    static constexpr uint32_t kOfflinePollMs = 2000;

    ModbusWorker(ModbusMaster& bus, IClock& clock, bool outputs_locked);
    void add(AsyncModbusRelayDriver* d);  // before the worker starts
    // One service cycle for every module (blocking bus I/O: worker context only).
    void run_once();
    // Sleeps until a command arrives or max_ms elapses. Returns false once stop() was requested.
    bool wait(uint32_t max_ms);
    void wake();
    void stop();
    bool outputs_locked() const { return locked_; }
    std::vector<ModbusModuleStatus> status() const;
    ModbusStats bus_stats() const { return bus_.stats(); }

private:
    ModbusMaster& bus_;
    IClock& clock_;
    const bool locked_;
    std::vector<AsyncModbusRelayDriver*> drivers_;
    mutable std::mutex mu_;
    std::condition_variable cv_;
    bool work_ = false;
    bool stop_ = false;
};

}  // namespace gc
