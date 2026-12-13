// Controller: the single owner of irrigation state (ADR-004). Not thread-safe by design;
// only the engine task calls it. Every command source ends up in handle()/stop_all().
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "gc/commands.hpp"
#include "gc/config.hpp"
#include "gc/events.hpp"
#include "gc/inputs.hpp"
#include "gc/safe_outputs.hpp"
#include "gc/scheduler.hpp"
#include "gc/tz.hpp"

namespace gc {

struct RunItem {
    uint32_t run_id = 0;
    Origin origin = Origin::System;
    uint16_t zone_id = 0;
    uint16_t program_id = 0;     // 0 = manual zone run
    uint32_t program_run = 0;    // groups steps of one program execution
    uint32_t duration_s = 0;
};

struct BootInfo {
    std::string reset_reason = "unknown";  // poweron, sw, panic, task_wdt, int_wdt, brownout, ...
    bool reset_abnormal = false;
    bool config_loaded = false;            // false => defaults in use
    bool config_corrupt = false;           // stored config existed but could not be used
    std::string boot_id;                   // random per boot (16 hex), lets the server detect restarts
};

// Immutable copy of controller state for readers (API, MQTT, UI).
struct StatusSnapshot {
    uint64_t taken_ms = 0;
    WallTime wall;
    uint32_t version = 0;
    Mode mode = Mode::Disarmed;
    Phase phase = Phase::Idle;
    bool has_current = false;
    RunItem current;
    uint64_t zone_started_ms = 0;
    uint64_t deadline_ms = 0;
    uint64_t phase_deadline_ms = 0;
    uint64_t busy_since_ms = 0;
    std::vector<RunItem> queue;
    std::vector<OutputChannelState> outputs;
    std::vector<InputState> inputs;
    std::vector<Alarm> alarms;
    std::vector<std::pair<uint16_t, int64_t>> next_runs;  // program id -> utc (0 = none)
    std::map<uint16_t, uint32_t> manual_duration_s;
    ConfigPtr config;
    bool rain_active = false;
    bool rain_configured = false;
    uint32_t last_stop_latency_ms = 0;
    bool maintenance = false;  // firmware update lock: arming and configuration changes refused
    uint32_t commands_ok = 0;
    uint32_t commands_rejected = 0;
    BootInfo boot;
};

class Controller {
public:
    static constexpr uint32_t kReadbackPeriodMs = 1000;
    static constexpr uint32_t kRecoveryPeriodMs = 1000;
    static constexpr uint32_t kCycleMarginMs = 10000;
    // A maintenance lock left behind by an aborted update is released after this time.
    static constexpr uint32_t kMaintenanceMaxMs = 10 * 60 * 1000;

    Controller(SafeOutputs& outputs, EventLog& log, uint8_t input_channels);

    void boot(ConfigPtr cfg, const BootInfo& info, uint64_t now_ms, const WallTime& wt);
    CommandResult handle(const Command& c, uint64_t now_ms, const WallTime& wt);
    // Highest priority: clears queue, closes every output, disarms (unless in fault).
    void stop_all(Origin origin, const char* reason, uint64_t now_ms, const WallTime& wt, uint64_t requested_ms = 0);
    void update_inputs(uint32_t raw_mask, bool ok, uint64_t now_ms, const WallTime& wt);
    void tick(uint64_t now_ms, const WallTime& wt);

    void fill(StatusSnapshot& s, uint64_t now_ms, const WallTime& wt) const;
    uint32_t version() const { return version_; }
    Mode mode() const { return mode_; }
    Phase phase() const { return phase_; }
    const Config& config() const { return *cfg_; }
    ConfigPtr config_ptr() const { return cfg_; }
    const Inventory& inventory() const { return inv_; }
    Scheduler& scheduler() { return sched_; }
    const AlarmTable& alarms() const { return alarms_; }

private:
    CommandResult start_zone(const Command& c, uint64_t now, const WallTime& wt);
    CommandResult start_program(uint16_t id, Origin origin, uint64_t now, const WallTime& wt, int64_t sched_utc);
    CommandResult stop_zone(uint16_t id, Origin origin, uint64_t now, const WallTime& wt);
    CommandResult stop_program(uint16_t id, Origin origin, uint64_t now, const WallTime& wt);
    CommandResult set_mode(Mode m, Origin origin, uint64_t now, const WallTime& wt);
    CommandResult apply_config(const Command& c, uint64_t now, const WallTime& wt);
    CommandResult set_maintenance(bool on, Origin origin, uint64_t now, const WallTime& wt);

    void advance(uint64_t now, const WallTime& wt);
    bool open_current(uint64_t now, const WallTime& wt);
    void close_current(uint64_t now, const WallTime& wt, const char* reason);
    void after_zone(uint64_t now);
    void enter_fault(const std::string& code, const std::string& detail, uint64_t now, const WallTime& wt);
    void raise(const std::string& code, Severity sev, const std::string& detail, uint64_t now, const WallTime& wt,
               bool latch = false);
    void clear_alarm(const std::string& code, uint64_t now, const WallTime& wt);
    void handle_violations(const std::vector<SupervisorViolation>& v, uint64_t now, const WallTime& wt);
    void run_scheduler(uint64_t now, const WallTime& wt);
    void recompute_next_runs(const WallTime& wt);

    bool zone_active(uint16_t zone_id) const;
    bool program_active(uint16_t program_id) const;
    uint64_t projected_busy_ms(uint64_t now, uint64_t extra_ms, size_t extra_items) const;
    void log(EventType t, Origin o, uint16_t zone, uint16_t prog, uint32_t value, const std::string& code,
             const std::string& detail, uint64_t now, const WallTime& wt);
    void bump() { ++version_; }

    SafeOutputs& outs_;
    EventLog& log_;
    uint8_t input_channels_;
    Inventory inv_;
    ConfigPtr cfg_;
    PosixTz tz_;
    Mode mode_ = Mode::Disarmed;
    Phase phase_ = Phase::Idle;
    std::deque<RunItem> queue_;
    bool has_current_ = false;
    RunItem current_;
    uint64_t zone_started_ms_ = 0;
    uint64_t deadline_ms_ = 0;
    uint64_t phase_deadline_ms_ = 0;
    uint64_t busy_since_ms_ = 0;
    bool busy_ = false;
    bool master_open_ = false;
    uint32_t next_run_id_ = 1;
    uint32_t next_program_run_ = 1;
    uint32_t version_ = 1;
    uint64_t last_readback_ms_ = 0;
    uint64_t last_recovery_ms_ = 0;
    uint64_t last_next_calc_ms_ = 0;
    uint64_t maintenance_since_ms_ = 0;
    bool next_dirty_ = true;
    bool maintenance_ = false;
    uint32_t last_stop_latency_ms_ = 0;
    uint32_t commands_ok_ = 0;
    uint32_t commands_rejected_ = 0;
    bool readback_failing_ = false;
    uint64_t readback_fail_since_ms_ = 0;
    AlarmTable alarms_;
    InputProcessor inputs_;
    Scheduler sched_;
    std::vector<std::pair<uint16_t, int64_t>> next_runs_;
    std::map<uint16_t, uint32_t> manual_duration_;
    BootInfo boot_;
    struct Dedupe {
        std::string id;
        CommandResult result;
    };
    std::deque<Dedupe> dedupe_;
};

}  // namespace gc
