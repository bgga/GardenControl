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
#include "gc/power_state.hpp"
#include "gc/safe_outputs.hpp"
#include "gc/scheduler.hpp"
#include "gc/tz.hpp"
#include "gc/usage.hpp"

namespace gc {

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
    int32_t rain_interrupt_in_s = -1;  // a scheduled run ends in this time unless the rain stops (-1 = no, ADR-053)
    uint32_t last_stop_latency_ms = 0;
    bool maintenance = false;  // firmware update lock: arming and configuration changes refused
    uint32_t commands_ok = 0;
    uint32_t commands_rejected = 0;
    BootInfo boot;
    // Power-loss policy (ADR-040): restore steps still waiting after this boot.
    bool rearm_pending = false;
    bool resume_pending = false;
    int64_t resume_until_utc = 0;  // latest resume (0 = time of the interruption unknown)
    // Service-mode quick test (ADR-041): zones in the running test (0 = none) and its duration per zone.
    uint8_t test_total = 0;
    uint32_t test_duration_s = 0;
    std::shared_ptr<const UsageSnapshot> usage;  // usage counters (ADR-043)
};

class Controller {
public:
    static constexpr uint32_t kReadbackPeriodMs = 1000;
    static constexpr uint32_t kRecoveryPeriodMs = 1000;
    static constexpr uint32_t kCycleMarginMs = 10000;
    // A maintenance lock left behind by an aborted update is released after this time.
    static constexpr uint32_t kMaintenanceMaxMs = 10 * 60 * 1000;
    // Power-loss policy (ADR-040).
    static constexpr uint32_t kArmHoldMs = 1000;  // arm button: hold time after debouncing (ADR-045)
    static constexpr uint32_t kRestoreInputWaitMs = 12000;  // re-arming waits for debounced inputs (max 10 s)
    static constexpr uint32_t kPowerCheckpointMs = 30000;   // watering progress saved this often
    static constexpr uint8_t kMaxPowerResumes = 3;          // per run: a reset loop must not keep watering
    static constexpr uint32_t kResumeMinS = 10;             // shorter remainders of the interrupted zone are dropped

    Controller(SafeOutputs& outputs, EventLog& log, uint8_t input_channels);
    ~Controller();
    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;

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

    // Power-loss policy (ADR-040). The platform hands over the record saved before the reset (before boot()) and
    // saves export_power_state() outside the engine thread whenever power_state_due() is true.
    bool import_power_state(const std::string& text);
    bool power_state_due(uint64_t now) const;
    std::string export_power_state(uint64_t now, const WallTime& wt);

    // Usage counters (ADR-043): import the saved record before boot(), save export_state() when save_due().
    UsageCounters& usage() { return usage_; }

private:
    CommandResult start_zone(const Command& c, uint64_t now, const WallTime& wt);
    CommandResult start_program(uint16_t id, Origin origin, uint64_t now, const WallTime& wt, int64_t sched_utc);
    CommandResult stop_zone(uint16_t id, Origin origin, uint64_t now, const WallTime& wt);
    CommandResult stop_program(uint16_t id, Origin origin, uint64_t now, const WallTime& wt);
    CommandResult set_mode(Mode m, Origin origin, uint64_t now, const WallTime& wt);
    CommandResult apply_config(const Command& c, uint64_t now, const WallTime& wt);
    CommandResult set_maintenance(bool on, Origin origin, uint64_t now, const WallTime& wt);
    CommandResult start_service_test(const Command& c, uint64_t now, const WallTime& wt);
    CommandResult stop_service_test(Origin origin, uint64_t now, const WallTime& wt);
    CommandResult reset_usage(const Command& c, uint64_t now, const WallTime& wt);
    void end_test(const char* reason, uint64_t now, const WallTime& wt);
    size_t test_items_left() const;

    void advance(uint64_t now, const WallTime& wt);
    bool open_current(uint64_t now, const WallTime& wt);
    void close_current(uint64_t now, const WallTime& wt, const char* reason);
    void after_zone(uint64_t now, bool prev_test);
    // Cycle & Soak (ADR-042): index into queue_ of the item that may start at `now` (-1 = none); `ready_at` = when
    // the first waiting one may. Only the program run at the front of the queue is considered.
    int pick_next(uint64_t now, uint64_t& ready_at) const;
    uint64_t ready_at(const RunItem& it) const;
    RunItem take_queued(int idx);
    void note_started(uint64_t now, const WallTime& wt);  // program_started once per run
    // Logs the end of a program run after `last` left it, unless other zones of the run still water or wait.
    void note_finished(const RunItem& last, const char* reason, uint64_t now, const WallTime& wt);
    uint16_t open_program() const;
    void enter_fault(const std::string& code, const std::string& detail, uint64_t now, const WallTime& wt);
    void raise(const std::string& code, Severity sev, const std::string& detail, uint64_t now, const WallTime& wt,
               bool latch = false);
    // detail: only the alarm with this detail (sensors raise one per sensor); empty = every alarm with the code.
    void clear_alarm(const std::string& code, uint64_t now, const WallTime& wt, const std::string& detail = std::string());
    void handle_violations(const std::vector<SupervisorViolation>& v, uint64_t now, const WallTime& wt);
    void run_scheduler(uint64_t now, const WallTime& wt);
    void recompute_next_runs(const WallTime& wt);
    void log_interrupted(const PowerState& p, const std::string& reason, uint64_t now, const WallTime& wt);
    void plan_restore(const PowerState& p, const BootInfo& info, bool cfg_ok, bool off_ok, uint64_t now,
                      const WallTime& wt);
    void restore_step(uint64_t now, const WallTime& wt);
    void skip_resume(const char* why, uint32_t value, uint64_t now, const WallTime& wt);
    void cancel_restore(const char* why, uint64_t now, const WallTime& wt);
    void arm_button_step(uint64_t now, const WallTime& wt);
    // Rain during a scheduled run (ADR-053): ends it normally once the rain input has been active long enough.
    void rain_step(uint64_t now, const WallTime& wt);
    bool scheduled_run_active() const;

    bool zone_active(uint16_t zone_id) const;
    bool program_active(uint16_t program_id) const;
    uint64_t projected_busy_ms(uint64_t now, uint64_t extra_ms, size_t extra_items) const;
    void log(EventType t, Origin o, uint16_t zone, uint16_t prog, uint32_t value, const std::string& code,
             const std::string& detail, uint64_t now, const WallTime& wt);
    void bump() { ++version_; }

    // Member order: clang-tidy optin.performance.Padding (largest alignment first).
    struct Dedupe {
        std::string id;
        CommandResult result;
    };
    // Power-loss policy (ADR-040).
    struct PowerSig {
        Mode mode = Mode::Disarmed;
        uint32_t revision = 0;
        uint32_t current_run = 0;
        bool watering = false;
        size_t queued = 0;
        uint64_t queue_ids = 0;
        bool rearm_pending = false;
        bool resume_pending = false;
        uint8_t resumes = 0;
        bool operator==(const PowerSig& o) const {
            return mode == o.mode && revision == o.revision && current_run == o.current_run &&
                   watering == o.watering && queued == o.queued && queue_ids == o.queue_ids &&
                   rearm_pending == o.rearm_pending && resume_pending == o.resume_pending && resumes == o.resumes;
        }
    };
    PowerSig power_sig() const;

    SafeOutputs& outs_;
    EventLog& log_;
    uint64_t zone_started_ms_ = 0;
    uint64_t deadline_ms_ = 0;
    uint64_t phase_deadline_ms_ = 0;
    uint64_t busy_since_ms_ = 0;
    uint64_t last_readback_ms_ = 0;
    uint64_t last_recovery_ms_ = 0;
    uint64_t last_next_calc_ms_ = 0;
    uint64_t maintenance_since_ms_ = 0;
    uint64_t readback_fail_since_ms_ = 0;
    uint64_t boot_ms_ = 0;
    uint64_t power_written_ms_ = 0;
    uint64_t arm_press_ms_ = 0;
    ConfigPtr cfg_;
    std::vector<std::pair<uint16_t, int64_t>> next_runs_;
    Inventory inv_;
    AlarmTable alarms_;
    PowerSig power_written_sig_;
    InputProcessor inputs_;
    std::map<uint16_t, uint32_t> manual_duration_;
    std::map<uint16_t, uint64_t> zone_end_ms_;  // Cycle & Soak: when each zone last stopped watering (ADR-042)
    Scheduler sched_;
    BootInfo boot_;
    std::deque<RunItem> queue_;
    std::deque<Dedupe> dedupe_;
    PowerState prev_power_;
    PowerState resume_;  // the interrupted run waiting for its resume decision
    PosixTz tz_;
    UsageCounters usage_;  // usage counters (ADR-043)
    uint32_t next_run_id_ = 1;
    uint32_t next_program_run_ = 1;
    uint32_t version_ = 1;
    uint32_t started_run_ = 0;  // program run whose program_started is logged last
    uint32_t test_duration_s_ = 0;
    uint32_t last_stop_latency_ms_ = 0;
    uint32_t commands_ok_ = 0;
    uint32_t commands_rejected_ = 0;
    RunItem current_;
    uint8_t input_channels_;
    Mode mode_ = Mode::Disarmed;
    Phase phase_ = Phase::Idle;
    bool has_current_ = false;
    bool busy_ = false;
    bool master_open_ = false;
    bool next_dirty_ = true;
    bool maintenance_ = false;
    bool readback_failing_ = false;
    bool have_prev_power_ = false;
    bool rearm_pending_ = false;
    bool resume_pending_ = false;
    bool power_written_ = false;
    Mode rearm_mode_ = Mode::Disarmed;
    uint8_t resumes_ = 0;  // resumes of the run in progress
    uint8_t arm_press_ch_ = 0;  // arm button being held (0 = none or already handled, ADR-045)
    uint8_t test_total_ = 0;  // zones in the running quick test (0 = none, ADR-041)
};

}  // namespace gc
