// Commands and the bounded command bus between producers (WWW, MQTT, DI, console) and the engine.
// STOP ALL uses a separate atomic path so it can never be lost or delayed by a full queue (ADR-004).
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

#include "gc/common.hpp"
#include "gc/config.hpp"

namespace gc {

enum class CmdType : uint8_t {
    Noop,
    StartZone,
    StopZone,
    StartProgram,
    StopProgram,
    SetMode,
    AckAlarm,
    AckAllAlarms,
    ApplyConfig,
    SetManualDuration,
    ReportAlarm,
    ClearAlarm,
    SetMaintenance,  // on: firmware update lock (requires disarmed, idle, outputs off); off: release
    StartServiceTest,  // service mode: every enabled zone for duration_s, no pause between them (ADR-041)
    StopServiceTest,
    ResetUsage,        // usage counters (ADR-043): code = target, detail = output ref, id = zone id
};

const char* to_string(CmdType t);

struct Command {
    CmdType type = CmdType::Noop;
    Origin origin = Origin::System;
    uint16_t id = 0;              // zone or program id
    uint32_t duration_s = 0;      // 0 = zone default
    Mode mode = Mode::Disarmed;
    uint32_t alarm_id = 0;
    uint32_t expected_revision = 0;
    Severity severity = Severity::Warning;
    ConfigPtr config;
    std::string request_id;       // optional idempotency key (<= 40 chars)
    std::string code;             // ReportAlarm/ClearAlarm code
    std::string detail;
    bool on = false;              // SetMaintenance
};

struct CommandResult {
    Err err = Err::Ok;
    uint32_t value = 0;           // e.g. run id / new revision
    bool duplicate = false;       // request_id already processed; result replayed
};

class CommandBus {
public:
    explicit CommandBus(size_t capacity = 16) : cap_(capacity) {}

    // Producer side ---------------------------------------------------------
    // Enqueue and wait for the engine's result. Returns Err::Busy when the queue is full and
    // Err::Timeout if the engine did not start it in time - the command is then cancelled and never
    // executes (a command already started is waited for, so the result is always definite).
    CommandResult call(const Command& c, uint32_t timeout_ms);
    // Fire-and-forget. False when the queue is full.
    bool post(const Command& c);
    // STOP ALL: never blocks, never dropped. Returns the stop generation number.
    uint32_t request_stop(Origin o, uint64_t now_ms);
    // Wait until the engine processed stop generation `gen` (true) or timeout (false).
    bool wait_stop_done(uint32_t gen, uint32_t timeout_ms);

    // Engine (owner) side ---------------------------------------------------
    // Wait until work is available or timeout expires.
    void wait_for_work(uint32_t timeout_ms);
    bool stop_pending() const { return stop_req_.load() != stop_done_.load(); }
    // Consume pending stop request; returns generation and origin of the latest request.
    bool take_stop(uint32_t& gen, Origin& origin, uint64_t& requested_ms);
    void stop_processed(uint32_t gen);
    struct Pending;
    // `stop_gen` = STOP generation requested when the command was enqueued (STOP cancels older starts).
    bool pop(Command& c, std::shared_ptr<Pending>& slot, uint32_t& stop_gen);
    void complete(const std::shared_ptr<Pending>& slot, const CommandResult& r);
    size_t depth() const;
    uint32_t dropped() const { return dropped_.load(); }

    struct Pending {
        bool done = false;
        bool started = false;    // engine began executing it
        bool cancelled = false;  // caller gave up before it started: never executed
        CommandResult result;
    };
    // Engine side: false when the caller already gave up (the command must be skipped).
    bool begin(const std::shared_ptr<Pending>& slot);

private:
    struct Item {
        Command cmd;
        std::shared_ptr<Pending> slot;
        uint32_t stop_gen;
    };
    size_t cap_;
    mutable std::mutex mu_;
    std::condition_variable work_cv_;
    std::condition_variable done_cv_;
    std::deque<Item> q_;
    std::atomic<uint32_t> stop_req_{0};
    std::atomic<uint32_t> stop_done_{0};
    std::atomic<uint8_t> stop_origin_{0};
    std::atomic<uint64_t> stop_req_ms_{0};
    std::atomic<uint32_t> dropped_{0};
};

}  // namespace gc
