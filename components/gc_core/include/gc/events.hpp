// Bounded in-RAM event history (thread-safe) and alarm table (engine-owned).
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "gc/common.hpp"

namespace gc {

enum class EventType : uint8_t {
    Boot,
    ModeChanged,
    ZoneStarted,
    ZoneStopped,
    ProgramQueued,
    ProgramStarted,
    ProgramFinished,
    ProgramSkipped,
    CommandRejected,
    AlarmRaised,
    AlarmCleared,
    AlarmAcked,
    ConfigApplied,
    ConfigRejected,
    Time,
    InputChanged,
    StopAll,
    Auth,
    Mqtt,
    Info,
};

const char* to_string(EventType t);

struct Event {
    uint32_t seq = 0;
    uint64_t mono_ms = 0;
    int64_t utc = 0;  // 0 = wall time unknown
    EventType type = EventType::Info;
    Origin origin = Origin::System;
    uint16_t zone_id = 0;
    uint16_t program_id = 0;
    uint32_t value = 0;      // e.g. duration in seconds
    std::string code;        // stable reason code (translated by UI)
    std::string detail;      // short technical detail (never secrets)
};

class EventLog {
public:
    explicit EventLog(size_t capacity = 256) : cap_(capacity) { buf_.reserve(capacity); }
    void add(Event e);
    // Events with seq > since, oldest first, at most limit.
    std::vector<Event> since(uint32_t since_seq, size_t limit) const;
    // Events with after < seq < before, ascending; tail=true: the newest `limit` of them.
    std::vector<Event> range(uint32_t after, uint32_t before, size_t limit, bool tail) const;
    uint32_t last_seq() const;
    uint32_t first_seq() const;  // oldest event still in RAM (0 = empty)
    size_t capacity() const { return cap_; }
    // Continue numbering after persisted history (call before the first add()).
    void set_next_seq(uint32_t next);
    // Optional sink, called with the log lock held and therefore strictly in seq order.
    // Must be fast, non-blocking and must not call back into the EventLog.
    void set_listener(std::function<void(const Event&)> fn);

private:
    mutable std::mutex mu_;
    size_t cap_;
    std::vector<Event> buf_;
    size_t head_ = 0;  // next write position when full
    uint32_t next_seq_ = 1;
    std::function<void(const Event&)> listener_;
};

struct Alarm {
    uint32_t id = 0;
    std::string code;
    std::string detail;
    Severity severity = Severity::Warning;
    bool active = true;   // condition currently present
    bool acked = false;
    bool latched = false; // stays until acknowledged even when condition clears
    uint32_t count = 1;
    uint64_t raised_ms = 0;
    int64_t raised_utc = 0;
};

class AlarmTable {
public:
    static constexpr size_t kMax = 32;
    // Raise (or re-raise) an alarm. Critical alarms are always latched. Returns id and whether new.
    // `latch` keeps a non-critical alarm visible until acknowledged (e.g. watchdog reset).
    uint32_t raise(const std::string& code, Severity sev, const std::string& detail, uint64_t now_ms, int64_t utc,
                   bool latch = false, bool* is_new = nullptr);
    // Condition gone. Non-latched alarms disappear; latched ones stay until acknowledged.
    bool clear(const std::string& code, const std::string& detail = std::string());
    bool ack(uint32_t id);
    size_t ack_all();
    // True when any critical alarm is unacknowledged or still active (blocks arming).
    bool blocking() const;
    bool any_active_critical() const;
    const std::vector<Alarm>& list() const { return a_; }
    bool has(const std::string& code) const;

private:
    void prune();
    std::vector<Alarm> a_;
    uint32_t next_id_ = 1;
};

}  // namespace gc
