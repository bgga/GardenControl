#include "gc/controller.hpp"

#include <algorithm>
#include <limits>

namespace gc {

namespace {
constexpr size_t kDedupeSize = 32;
}

Controller::Controller(SafeOutputs& outputs, EventLog& log, uint8_t input_channels)
    : outs_(outputs), log_(log), input_channels_(input_channels) {
    inv_ = outs_.inventory(input_channels);
    cfg_ = std::make_shared<Config>(default_config(inv_));
    parse_posix_tz(cfg_->time.tz_posix, tz_);
    outs_.set_observer(&usage_);
}

Controller::~Controller() {
    if (outs_.observer() == &usage_) outs_.set_observer(nullptr);
}

void Controller::log(EventType t, Origin o, uint16_t zone, uint16_t prog, uint32_t value, const std::string& code,
                     const std::string& detail, uint64_t now, const WallTime& wt) {
    Event e;
    e.mono_ms = now;
    e.utc = wt.valid ? wt.utc : 0;
    e.type = t;
    e.origin = o;
    e.zone_id = zone;
    e.program_id = prog;
    e.value = value;
    e.code = code;
    e.detail = detail;
    log_.add(std::move(e));
}

void Controller::raise(const std::string& code, Severity sev, const std::string& detail, uint64_t now,
                       const WallTime& wt, bool latch) {
    bool is_new = false;
    alarms_.raise(code, sev, detail, now, wt.valid ? wt.utc : 0, latch, &is_new);
    if (is_new) {
        log(EventType::AlarmRaised, Origin::System, 0, 0, static_cast<uint32_t>(sev), code, detail, now, wt);
        bump();
    }
}

void Controller::clear_alarm(const std::string& code, uint64_t now, const WallTime& wt, const std::string& detail) {
    if (!alarms_.has(code)) return;
    if (alarms_.clear(code, detail)) {
        log(EventType::AlarmCleared, Origin::System, 0, 0, 0, code, detail, now, wt);
        bump();
    }
}

void Controller::boot(ConfigPtr cfg, const BootInfo& info, uint64_t now, const WallTime& wt) {
    boot_ = info;
    Errors errs;
    bool cfg_ok = cfg && validate_config(*cfg, inv_, errs);
    if (!cfg_ok) {
        if (cfg) {
            raise("config_invalid", Severity::Warning, errs.empty() ? "" : errs[0].path + ":" + errs[0].code, now, wt,
                  true);
        }
        cfg = std::make_shared<Config>(default_config(inv_));
    }
    cfg_ = cfg;
    if (!parse_posix_tz(cfg_->time.tz_posix, tz_)) parse_posix_tz("UTC0", tz_);
    outs_.configure(*cfg_);
    inputs_.configure(switch_inputs(*cfg_), input_channels_, now);
    arm_press_ch_ = 0;
    mode_ = Mode::Disarmed;
    phase_ = Phase::Idle;
    queue_.clear();
    has_current_ = false;
    busy_ = false;
    master_open_ = false;
    bool off_ok = outs_.all_off(now);
    rearm_pending_ = false;
    resume_pending_ = false;
    resumes_ = 0;
    zone_end_ms_.clear();
    started_run_ = 0;
    test_total_ = 0;
    {
        std::vector<uint16_t> ids;
        for (const Zone& z : cfg_->zones) ids.push_back(z.id);
        usage_.prune(ids);
    }
    usage_.set_time(wt);
    boot_ms_ = now;
    power_written_ = false;  // the first engine step saves the state of this boot
    // A run that a reset interrupted: its start is in the history but nothing ended it (HIL-20).
    if (have_prev_power_ && !prev_power_.pending) log_interrupted(prev_power_, info.reset_reason, now, wt);
    log(EventType::Boot, Origin::System, 0, 0, cfg_->revision, info.reset_reason, off_ok ? "outputs_off" : "outputs_unknown",
        now, wt);
    if (info.config_corrupt) raise("config_load_failed", Severity::Warning, "defaults_in_use", now, wt, true);
    if (info.reset_abnormal) raise("reset_abnormal", Severity::Warning, info.reset_reason, now, wt, true);
    if (!off_ok) enter_fault("output_unknown", "boot_all_off_failed", now, wt);
    if (have_prev_power_) {
        have_prev_power_ = false;
        plan_restore(prev_power_, info, cfg_ok, off_ok, now, wt);
    }
    next_dirty_ = true;
    bump();
}

// ---------------------------------------------------------------- power-loss policy (ADR-040)

bool Controller::import_power_state(const std::string& text) {
    PowerState p;
    if (!decode_power_state(text, p)) return false;
    prev_power_ = std::move(p);
    have_prev_power_ = true;
    return true;
}

void Controller::log_interrupted(const PowerState& p, const std::string& reason, uint64_t now, const WallTime& wt) {
    if (p.has_current && p.watering)
        log(EventType::ZoneStopped, p.current.origin, p.current.zone_id, p.current.program_id, p.elapsed_s,
            "interrupted", reason, now, wt);
    if (p.open_program) log(EventType::ProgramFinished, Origin::System, 0, p.open_program, 0, "interrupted", reason, now, wt);
}

// Decides at boot what may be restored. Only after a power loss, only the mode the controller had (auto or manual),
// only with the configuration it had, never from FAULT. Nothing is switched here: re-arming waits for debounced
// inputs (restore_step), resuming also for a valid clock.
void Controller::plan_restore(const PowerState& p, const BootInfo& info, bool cfg_ok, bool off_ok, uint64_t now,
                              const WallTime& wt) {
    const PowerLossCfg& P = cfg_->power_loss;
    if (!P.rearm || !is_power_loss_reset(info.reset_reason)) return;
    if (p.mode != Mode::Auto && p.mode != Mode::Manual) return;  // disarmed, service or fault before the reset
    const char* why = nullptr;
    if (!cfg_ok || !info.config_loaded || info.config_corrupt) why = "config_not_loaded";
    else if (p.config_revision != cfg_->revision) why = "config_changed";
    else if (!off_ok || mode_ == Mode::Fault) why = "fault";
    if (why) {
        log(EventType::Info, Origin::System, 0, 0, 0, "power_rearm_skipped", why, now, wt);
        return;
    }
    rearm_pending_ = true;
    rearm_mode_ = p.mode;
    if (!P.resume || !p.has_run()) return;
    if (p.resumes >= kMaxPowerResumes) {
        log(EventType::Info, Origin::System, 0, 0, p.resumes, "power_resume_skipped", "too_many_restarts", now, wt);
        return;
    }
    resume_pending_ = true;
    resume_ = p;
}

void Controller::skip_resume(const char* why, uint32_t value, uint64_t now, const WallTime& wt) {
    resume_pending_ = false;
    log(EventType::Info, Origin::System, 0, 0, value, "power_resume_skipped", why, now, wt);
    bump();
}

void Controller::cancel_restore(const char* why, uint64_t now, const WallTime& wt) {
    if (rearm_pending_) {
        rearm_pending_ = false;
        log(EventType::Info, Origin::System, 0, 0, 0, "power_rearm_skipped", why, now, wt);
        bump();
    }
    if (resume_pending_) skip_resume(why, 0, now, wt);
}

void Controller::restore_step(uint64_t now, const WallTime& wt) {
    if (rearm_pending_) {
        // Until debounced, a STOP or rain input reads as unknown and would refuse arming or skip the resume.
        if (!inputs_.all_valid() && now - boot_ms_ < kRestoreInputWaitMs) return;
        rearm_pending_ = false;
        if (!is_armed(mode_)) {  // somebody may have armed it meanwhile
            // The same checks as a manual arm: no FAULT, no blocking alarm, STOP input released, outputs off.
            CommandResult r = set_mode(rearm_mode_, Origin::System, now, wt);
            if (r.err != Err::Ok) {
                log(EventType::Info, Origin::System, 0, 0, 0, "power_rearm_skipped", to_string(r.err), now, wt);
                if (resume_pending_) skip_resume("not_armed", 0, now, wt);
                bump();
                return;
            }
            log(EventType::Info, Origin::System, 0, 0, 0, "power_rearmed", to_string(mode_), now, wt);
        }
    }
    if (!resume_pending_) return;
    const int64_t window_s = static_cast<int64_t>(cfg_->power_loss.resume_window_min) * 60;
    if (!wt.valid) {
        // Without a clock the interruption lies at least the uptime back (no battery in the RTC: until SNTP).
        if (now - boot_ms_ >= static_cast<uint64_t>(window_s) * 1000) skip_resume("time_unknown", 0, now, wt);
        return;
    }
    if (resume_.utc == 0) { skip_resume("time_unknown", 0, now, wt); return; }
    const int64_t late = wt.utc - resume_.utc;
    if (late < 0) { skip_resume("time_inconsistent", 0, now, wt); return; }
    const uint32_t late_s = static_cast<uint32_t>(std::min<int64_t>(late, std::numeric_limits<uint32_t>::max()));
    if (late > window_s) { skip_resume("expired", late_s, now, wt); return; }
    if (!is_armed(mode_) || mode_ == Mode::Service) { skip_resume("not_armed", late_s, now, wt); return; }
    if (has_current_ || !queue_.empty() || phase_ != Phase::Idle) { skip_resume("busy", late_s, now, wt); return; }
    if (resume_.config_revision != cfg_->revision) { skip_resume("config_changed", late_s, now, wt); return; }
    if (inputs_.function_active_or_unknown(InputFunction::Stop)) {
        skip_resume("stop_input_active", late_s, now, wt);
        return;
    }
    std::vector<RunItem> items;
    if (resume_.has_current) {
        RunItem it = resume_.current;
        it.duration_s = it.duration_s > resume_.elapsed_s ? it.duration_s - resume_.elapsed_s : 0;
        it.soak_s = 0;  // the rest of a cycle that was watering: no soak in front of it
        if (it.duration_s >= kResumeMinS) items.push_back(it);
    }
    items.insert(items.end(), resume_.queue.begin(), resume_.queue.end());
    // A scheduled run follows the scheduler's rain rule; a manual one does not (as a manual start).
    const bool scheduled =
        std::any_of(items.begin(), items.end(), [](const RunItem& it) { return it.origin == Origin::Schedule; });
    if (scheduled && inputs_.function_active(InputFunction::Rain)) { skip_resume("rain", late_s, now, wt); return; }
    if (scheduled && inputs_.function_active_or_unknown(InputFunction::Rain)) {
        skip_resume("rain_unknown", late_s, now, wt);
        return;
    }
    // Same configuration revision as before the reset; checked again anyway.
    items.erase(std::remove_if(items.begin(), items.end(),
                               [&](const RunItem& it) {
                                   const Zone* z = cfg_->zone(it.zone_id);
                                   return !z || !z->enabled || it.duration_s < 1 || it.duration_s > z->max_s;
                               }),
                items.end());
    if (items.empty()) { skip_resume("nothing_left", late_s, now, wt); return; }
    if (items.size() > static_cast<size_t>(kMaxQueue)) { skip_resume("queue_full", late_s, now, wt); return; }
    uint64_t sum_ms = 0;
    for (const RunItem& it : items) sum_ms += it.duration_s * 1000ull;
    if (projected_busy_ms(now, sum_ms, items.size()) > cfg_->limits.cycle_max_s * 1000ull) {
        skip_resume("cycle_limit", late_s, now, wt);
        return;
    }
    std::map<uint32_t, uint32_t> runs;  // program run before the reset -> new number
    for (RunItem& it : items) {
        it.run_id = next_run_id_++;
        if (it.program_run != 0) {
            auto f = runs.find(it.program_run);
            if (f == runs.end()) f = runs.emplace(it.program_run, next_program_run_++).first;
            it.program_run = f->second;
        }
        // Cycle & Soak (ADR-042): when the previous cycle ended is unknown - a full soak from now.
        if (it.soak_s) zone_end_ms_[it.zone_id] = now;
        queue_.push_back(it);
    }
    resume_pending_ = false;
    resumes_ = static_cast<uint8_t>(resume_.resumes + 1);
    log(EventType::Info, Origin::System, 0, 0, late_s, "power_resumed", std::to_string(items.size()) + " steps", now, wt);
    bump();
    advance(now, wt);
}

Controller::PowerSig Controller::power_sig() const {
    PowerSig s;
    s.mode = rearm_pending_ ? rearm_mode_ : mode_;
    s.revision = cfg_->revision;
    s.current_run = has_current_ ? current_.run_id : 0;
    s.watering = has_current_ && phase_ == Phase::Watering;
    s.queued = queue_.size();
    for (const RunItem& q : queue_) s.queue_ids += q.run_id;  // ids only grow: any change alters size or sum
    s.rearm_pending = rearm_pending_;
    s.resume_pending = resume_pending_;
    s.resumes = resumes_;
    return s;
}

bool Controller::power_state_due(uint64_t now) const {
    if (!power_written_ || !(power_sig() == power_written_sig_)) return true;
    return has_current_ && phase_ == Phase::Watering && now - power_written_ms_ >= kPowerCheckpointMs;
}

std::string Controller::export_power_state(uint64_t now, const WallTime& wt) {
    PowerState s;
    s.mode = rearm_pending_ ? rearm_mode_ : mode_;  // a second outage while waiting must not lose the mode
    s.config_revision = cfg_->revision;
    const bool idle = !has_current_ && queue_.empty() && phase_ == Phase::Idle;
    if (resume_pending_ && idle) {
        // Still waiting: keep the original record, so the window keeps counting from the first interruption.
        s.utc = resume_.utc;
        s.resumes = resume_.resumes;
        s.pending = true;
        s.has_current = resume_.has_current;
        s.current = resume_.current;
        s.elapsed_s = resume_.elapsed_s;
        s.queue = resume_.queue;
    } else {
        s.utc = wt.valid ? wt.utc : 0;
        s.resumes = resumes_;
        if (has_current_) {
            s.has_current = true;
            s.watering = phase_ == Phase::Watering;
            s.current = current_;
            s.elapsed_s = s.watering && now > zone_started_ms_ ? static_cast<uint32_t>((now - zone_started_ms_) / 1000) : 0;
        }
        s.open_program = open_program();
        s.queue.assign(queue_.begin(), queue_.end());
    }
    power_written_ = true;
    power_written_sig_ = power_sig();
    power_written_ms_ = now;
    return encode_power_state(s);
}

CommandResult Controller::handle(const Command& c, uint64_t now, const WallTime& wt) {
    // Idempotency applies to the same command only (origin, type, target, request_id). Stopping and
    // disarming are always executed: a reused request_id must never swallow a stop.
    const bool dedupable = !c.request_id.empty() && c.type != CmdType::StopZone && c.type != CmdType::StopProgram &&
                           !(c.type == CmdType::SetMode && c.mode == Mode::Disarmed);
    const std::string key = dedupable ? std::string(to_string(c.origin)) + "|" + to_string(c.type) + "|" +
                                            std::to_string(c.id) + "|" + c.request_id
                                      : std::string();
    if (dedupable) {
        for (const auto& d : dedupe_) {
            if (d.id == key) {
                CommandResult r = d.result;
                r.duplicate = true;
                return r;
            }
        }
    }
    CommandResult r;
    switch (c.type) {
        case CmdType::Noop: break;
        case CmdType::StartZone: r = start_zone(c, now, wt); break;
        case CmdType::StopZone: r = stop_zone(c.id, c.origin, now, wt); break;
        case CmdType::StartProgram: r = start_program(c.id, c.origin, now, wt, 0); break;
        case CmdType::StopProgram: r = stop_program(c.id, c.origin, now, wt); break;
        case CmdType::SetMode: r = set_mode(c.mode, c.origin, now, wt); break;
        case CmdType::AckAlarm:
            if (alarms_.ack(c.alarm_id)) {
                log(EventType::AlarmAcked, c.origin, 0, 0, c.alarm_id, "ack", "", now, wt);
            } else {
                r.err = Err::NotFound;
            }
            break;
        case CmdType::AckAllAlarms:
            r.value = static_cast<uint32_t>(alarms_.ack_all());
            log(EventType::AlarmAcked, c.origin, 0, 0, r.value, "ack_all", "", now, wt);
            break;
        case CmdType::ApplyConfig: r = apply_config(c, now, wt); break;
        case CmdType::SetManualDuration: {
            const Zone* z = cfg_->zone(c.id);
            if (!z) r.err = Err::NotFound;
            else if (c.duration_s < 1 || c.duration_s > z->max_s) r.err = Err::InvalidDuration;
            else manual_duration_[c.id] = c.duration_s;
            break;
        }
        case CmdType::ReportAlarm:
            if (c.severity == Severity::Critical) enter_fault(c.code, c.detail, now, wt);
            else raise(c.code, c.severity, c.detail, now, wt);
            break;
        case CmdType::ClearAlarm: clear_alarm(c.code, now, wt, c.detail); break;
        case CmdType::SetMaintenance: r = set_maintenance(c.on, c.origin, now, wt); break;
        case CmdType::StartServiceTest: r = start_service_test(c, now, wt); break;
        case CmdType::StopServiceTest: r = stop_service_test(c.origin, now, wt); break;
        case CmdType::ResetUsage: r = reset_usage(c, now, wt); break;
    }
    if (r.err == Err::Ok) {
        ++commands_ok_;
    } else {
        ++commands_rejected_;
        log(EventType::CommandRejected, c.origin, c.type == CmdType::StartZone || c.type == CmdType::StopZone ? c.id : 0,
            c.type == CmdType::StartProgram || c.type == CmdType::StopProgram ? c.id : 0, 0, to_string(r.err),
            to_string(c.type), now, wt);
    }
    if (dedupable) {
        dedupe_.push_back({key, r});
        if (dedupe_.size() > kDedupeSize) dedupe_.pop_front();
    }
    bump();
    return r;
}

bool Controller::zone_active(uint16_t zone_id) const {
    if (has_current_ && current_.zone_id == zone_id) return true;
    return std::any_of(queue_.begin(), queue_.end(), [&](const RunItem& r) { return r.zone_id == zone_id; });
}

bool Controller::program_active(uint16_t program_id) const {
    if (has_current_ && current_.program_id == program_id) return true;
    return std::any_of(queue_.begin(), queue_.end(), [&](const RunItem& r) { return r.program_id == program_id; });
}

uint64_t Controller::projected_busy_ms(uint64_t now, uint64_t extra_ms, size_t extra_items) const {
    const Limits& L = cfg_->limits;
    uint64_t gap = static_cast<uint64_t>(L.gap_s) * 1000;
    uint64_t total = busy_ ? now - busy_since_ms_ : 0;
    if (has_current_) {
        if (phase_ == Phase::Watering) total += deadline_ms_ > now ? deadline_ms_ - now : 0;
        else if (phase_ == Phase::PreOpen)
            total += (phase_deadline_ms_ > now ? phase_deadline_ms_ - now : 0) + current_.duration_s * 1000ull;
    } else if (phase_ == Phase::Gap || phase_ == Phase::PostClose) {
        total += phase_deadline_ms_ > now ? phase_deadline_ms_ - now : 0;
    }
    const bool idle = !busy_ && !has_current_ && queue_.empty();
    for (const auto& q : queue_) total += (q.test ? 0 : gap) + q.duration_s * 1000ull;
    // From idle the first new item has no gap in front of it (same budget as program_run_seconds()).
    total += extra_ms + (idle && extra_items ? extra_items - 1 : extra_items) * gap;
    if (cfg_->master.enabled) total += (cfg_->master.lead_s + cfg_->master.lag_s) * 1000ull;
    return total;
}

CommandResult Controller::start_zone(const Command& c, uint64_t now, const WallTime& wt) {
    CommandResult r;
    if (mode_ == Mode::Fault) { r.err = Err::Fault; return r; }
    if (!is_armed(mode_)) { r.err = Err::Disarmed; return r; }
    if (inputs_.function_active_or_unknown(InputFunction::Stop)) { r.err = Err::StopInputActive; return r; }
    const Zone* z = cfg_->zone(c.id);
    if (!z) { r.err = Err::NotFound; return r; }
    if (!z->enabled) { r.err = Err::ZoneDisabled; return r; }
    uint32_t dur = c.duration_s;
    if (dur == 0) {
        auto it = manual_duration_.find(z->id);
        dur = it != manual_duration_.end() ? it->second : z->default_s;
    }
    if (dur < 1 || dur > z->max_s) { r.err = Err::InvalidDuration; return r; }
    if (mode_ == Mode::Service && dur > cfg_->limits.service_max_s) { r.err = Err::InvalidDuration; return r; }
    if (test_total_) { r.err = Err::Busy; return r; }  // quick test running (ADR-041)
    if (zone_active(z->id)) { r.err = Err::AlreadyActive; return r; }
    if (outs_.state(z->output) == OutState::Unknown) { r.err = Err::OutputUnknown; return r; }
    if (!outs_.output_healthy(z->output)) { r.err = Err::OutputUnavailable; return r; }
    if (queue_.size() >= static_cast<size_t>(kMaxQueue)) { r.err = Err::QueueFull; return r; }
    if (projected_busy_ms(now, dur * 1000ull, 1) > cfg_->limits.cycle_max_s * 1000ull) {
        r.err = Err::CycleLimit;
        return r;
    }
    RunItem it;
    it.run_id = next_run_id_++;
    it.origin = c.origin;
    it.zone_id = z->id;
    it.duration_s = dur;
    bool was_busy = busy_ || has_current_ || !queue_.empty();
    queue_.push_back(it);
    if (was_busy) log(EventType::Info, c.origin, z->id, 0, dur, "zone_queued", "", now, wt);
    r.value = it.run_id;
    advance(now, wt);
    return r;
}

CommandResult Controller::start_program(uint16_t id, Origin origin, uint64_t now, const WallTime& wt, int64_t sched_utc) {
    (void)sched_utc;
    CommandResult r;
    if (mode_ == Mode::Fault) { r.err = Err::Fault; return r; }
    if (!is_armed(mode_)) { r.err = Err::Disarmed; return r; }
    if (mode_ == Mode::Service) { r.err = Err::NotAllowed; return r; }
    if (inputs_.function_active_or_unknown(InputFunction::Stop)) { r.err = Err::StopInputActive; return r; }
    const Program* p = cfg_->program(id);
    if (!p) { r.err = Err::NotFound; return r; }
    if (!p->enabled) { r.err = Err::ProgramDisabled; return r; }
    if (program_active(id)) { r.err = Err::AlreadyActive; return r; }
    std::vector<RunItem> items;
    uint64_t sum_ms = 0;
    size_t steps = 0;
    const int month = wt.valid ? to_local(tz_, wt.utc).month : 0;  // of the start, for the whole run (ADR-048)
    if (month == 0 && cfg_->adjust_monthly.enabled)
        log(EventType::Info, origin, 0, id, 0, "adjust_month_unknown", "100%", now, wt);
    for (const auto& st : p->steps) {
        const Zone* z = cfg_->zone(st.zone_id);
        if (!z || !z->enabled) {
            log(EventType::Info, origin, st.zone_id, id, 0, "step_skipped_zone_disabled", "", now, wt);
            continue;
        }
        uint64_t d = adjusted_step_seconds(*cfg_, *z, st.duration_s, month);
        const uint64_t ppm = adjust_ppm(*cfg_, *z, month);
        const std::string pct = std::to_string((ppm + 5000) / 10000) + "%";
        if (d < 1) {
            log(EventType::Info, origin, st.zone_id, id, st.duration_s, "step_skipped_adjust", pct, now, wt);
            continue;
        }
        if (st.duration_s * ppm > z->max_s * 1000000ull)
            log(EventType::Info, origin, st.zone_id, id, static_cast<uint32_t>(d), "step_clamped_max", pct, now, wt);
        // Cycle & Soak (ADR-042): one queue item per cycle; cycles after the first wait for the soak time.
        const uint32_t n = step_cycles(*z, static_cast<uint32_t>(d));
        for (uint32_t k = 1; k <= n; ++k) {
            RunItem it;
            it.origin = origin;
            it.zone_id = z->id;
            it.program_id = id;
            it.duration_s = cycle_seconds(static_cast<uint32_t>(d), n, k);
            it.interleave = p->interleave;
            if (n > 1) {
                it.cycle = static_cast<uint8_t>(k);
                it.cycles = static_cast<uint8_t>(n);
                it.soak_s = k > 1 ? z->soak_s : 0;
            }
            items.push_back(it);
        }
        ++steps;
        sum_ms += d * 1000;
    }
    if (items.empty()) { r.err = Err::ProgramEmpty; return r; }
    if (queue_.size() + items.size() > static_cast<size_t>(kMaxQueue)) { r.err = Err::QueueFull; return r; }
    if (projected_busy_ms(now, sum_ms, items.size()) > cfg_->limits.cycle_max_s * 1000ull) {
        r.err = Err::CycleLimit;
        return r;
    }
    uint32_t prun = next_program_run_++;
    for (auto& it : items) {
        it.run_id = next_run_id_++;
        it.program_run = prun;
        queue_.push_back(it);
    }
    log(EventType::ProgramQueued, origin, 0, id, static_cast<uint32_t>(sum_ms / 1000), "queued",
        std::to_string(steps) + " steps" + (items.size() != steps ? " " + std::to_string(items.size()) + " cycles" : ""),
        now, wt);
    r.value = prun;
    advance(now, wt);
    return r;
}

CommandResult Controller::stop_zone(uint16_t id, Origin origin, uint64_t now, const WallTime& wt) {
    CommandResult r;
    if (!cfg_->zone(id)) { r.err = Err::NotFound; return r; }
    std::vector<RunItem> removed;
    for (const RunItem& q : queue_)
        if (q.zone_id == id) removed.push_back(q);
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [&](const RunItem& q) { return q.zone_id == id; }),
                 queue_.end());
    r.value = static_cast<uint32_t>(removed.size());
    if (r.value) log(EventType::Info, origin, id, 0, r.value, "zone_dequeued", "", now, wt);
    uint32_t ended = 0;  // several cycles of the zone may belong to one run (ADR-042)
    for (RunItem& q : removed) {
        if (q.program_run == ended) continue;
        ended = q.program_run;
        q.origin = origin;
        note_finished(q, "stopped", now, wt);
    }
    if (has_current_ && current_.zone_id == id) {
        current_.origin = origin;
        close_current(now, wt, "stopped");
        r.value++;
        advance(now, wt);
    }
    return r;
}

CommandResult Controller::stop_program(uint16_t id, Origin origin, uint64_t now, const WallTime& wt) {
    CommandResult r;
    if (!cfg_->program(id)) { r.err = Err::NotFound; return r; }
    size_t before = queue_.size();
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [&](const RunItem& q) { return q.program_id == id; }),
                 queue_.end());
    r.value = static_cast<uint32_t>(before - queue_.size());
    bool current = has_current_ && current_.program_id == id;
    if (r.value && !current) log(EventType::ProgramFinished, origin, 0, id, 0, "stopped", "", now, wt);
    if (current) {
        current_.origin = origin;
        close_current(now, wt, "stopped");
        r.value++;
        advance(now, wt);
    }
    return r;
}

CommandResult Controller::set_mode(Mode m, Origin origin, uint64_t now, const WallTime& wt) {
    CommandResult r;
    if (m == Mode::Fault) { r.err = Err::InvalidMode; return r; }
    if (m == mode_) {
        // Disarming a controller that still waits to re-arm itself after a power loss: the wait ends too (audit F-3).
        if (m == Mode::Disarmed) cancel_restore("disarmed", now, wt);
        return r;
    }
    if (m == Mode::Disarmed) {
        if (mode_ == Mode::Fault) return r;  // fault stays latched; already safe
        stop_all(origin, "disarm", now, wt);
        return r;
    }
    if (mode_ == Mode::Fault) { r.err = Err::Fault; return r; }
    if (maintenance_) { r.err = Err::Maintenance; return r; }
    if (origin == Origin::Mqtt && !cfg_->mqtt.allow_arm) { r.err = Err::NotAllowed; return r; }
    if (alarms_.blocking()) { r.err = Err::AlarmsPending; return r; }
    if (inputs_.function_active_or_unknown(InputFunction::Stop)) { r.err = Err::StopInputActive; return r; }
    if (is_armed(mode_)) {
        bool active = has_current_ || !queue_.empty() || phase_ != Phase::Idle;
        if ((m == Mode::Service || mode_ == Mode::Service) && active) { r.err = Err::Busy; return r; }
    } else {
        if (!outs_.all_confirmed_off() && !outs_.all_off(now)) { r.err = Err::OutputsNotOff; return r; }
    }
    Mode old = mode_;
    mode_ = m;
    log(EventType::ModeChanged, origin, 0, 0, 0, to_string(m), to_string(old), now, wt);
    bump();
    return r;
}

// Firmware update lock (docs/API.md "Aktualizacja firmware"). Checked here, in the owner thread, so the
// preconditions cannot change between the check and the update: disarmed (or fault with outputs confirmed off),
// nothing running or queued, every output confirmed off.
CommandResult Controller::set_maintenance(bool on, Origin origin, uint64_t now, const WallTime& wt) {
    CommandResult r;
    if (!on) {
        if (maintenance_) {
            maintenance_ = false;
            log(EventType::Info, origin, 0, 0, 0, "maintenance_off", "", now, wt);
            bump();
        }
        return r;
    }
    if (maintenance_) { r.err = Err::Maintenance; return r; }
    if (is_armed(mode_)) { r.err = Err::MustDisarm; return r; }
    if (has_current_ || !queue_.empty() || phase_ != Phase::Idle || busy_) { r.err = Err::Busy; return r; }
    if (!outs_.all_confirmed_off()) { r.err = Err::OutputsNotOff; return r; }
    maintenance_ = true;
    maintenance_since_ms_ = now;
    log(EventType::Info, origin, 0, 0, 0, "maintenance_on", "", now, wt);
    bump();
    return r;
}

// Service-mode quick test (ADR-041): every enabled zone in configuration order, one after another without the
// configured pause. Break-before-make stays: the next zone opens only after the previous OFF was confirmed.
CommandResult Controller::start_service_test(const Command& c, uint64_t now, const WallTime& wt) {
    CommandResult r;
    if (mode_ == Mode::Fault) { r.err = Err::Fault; return r; }
    if (!is_armed(mode_)) { r.err = Err::Disarmed; return r; }
    if (mode_ != Mode::Service) { r.err = Err::ServiceModeRequired; return r; }
    if (inputs_.function_active_or_unknown(InputFunction::Stop)) { r.err = Err::StopInputActive; return r; }
    if (test_total_ || has_current_ || !queue_.empty() || phase_ != Phase::Idle) { r.err = Err::Busy; return r; }
    const uint32_t dur = c.duration_s ? c.duration_s : kDefaultServiceTestS;
    if (dur < 1 || dur > cfg_->limits.service_max_s) { r.err = Err::InvalidDuration; return r; }
    std::vector<RunItem> items;
    uint64_t sum_ms = 0;
    for (const Zone& z : cfg_->zones) {
        if (!z.enabled) continue;
        if (outs_.state(z.output) == OutState::Unknown) { r.err = Err::OutputUnknown; return r; }
        if (!outs_.output_healthy(z.output)) { r.err = Err::OutputUnavailable; return r; }
        RunItem it;
        it.origin = c.origin;
        it.zone_id = z.id;
        it.duration_s = std::min(dur, z.max_s);
        it.test = true;
        items.push_back(it);
        sum_ms += it.duration_s * 1000ull;
    }
    if (items.empty()) { r.err = Err::NoZones; return r; }
    if (items.size() > static_cast<size_t>(kMaxQueue)) { r.err = Err::QueueFull; return r; }
    if (projected_busy_ms(now, sum_ms, 0) > cfg_->limits.cycle_max_s * 1000ull) { r.err = Err::CycleLimit; return r; }
    for (RunItem& it : items) {
        it.run_id = next_run_id_++;
        queue_.push_back(it);
    }
    test_total_ = static_cast<uint8_t>(items.size());
    test_duration_s_ = dur;
    log(EventType::Info, c.origin, 0, 0, test_total_, "service_test_started", std::to_string(dur) + " s", now, wt);
    r.value = test_total_;
    advance(now, wt);
    return r;
}

size_t Controller::test_items_left() const {
    size_t n = has_current_ && current_.test ? 1 : 0;
    for (const RunItem& q : queue_) n += q.test ? 1 : 0;
    return n;
}

void Controller::end_test(const char* reason, uint64_t now, const WallTime& wt) {
    if (!test_total_) return;
    const uint32_t done = static_cast<uint32_t>(test_total_ - std::min<size_t>(test_total_, test_items_left()));
    test_total_ = 0;
    log(EventType::Info, Origin::System, 0, 0, done, "service_test_finished", reason, now, wt);
    bump();
}

CommandResult Controller::stop_service_test(Origin origin, uint64_t now, const WallTime& wt) {
    CommandResult r;
    if (!test_total_) return r;  // nothing running: stopping is idempotent
    end_test("stopped", now, wt);  // first: counts the zones done before anything is removed
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [](const RunItem& q) { return q.test; }), queue_.end());
    if (has_current_ && current_.test) {
        current_.origin = origin;
        close_current(now, wt, "stopped");
    }
    advance(now, wt);
    return r;
}

CommandResult Controller::reset_usage(const Command& c, uint64_t now, const WallTime& wt) {
    CommandResult r;
    UsageTarget t;
    if (!parse_usage_target(c.code, t)) { r.err = Err::BadRequest; return r; }
    if (!usage_.reset(t, c.detail, c.id, wt)) { r.err = Err::NotFound; return r; }
    std::string what = c.code;
    if (t == UsageTarget::Output) what += " " + c.detail;
    log(EventType::Info, c.origin, t == UsageTarget::Zone ? c.id : 0, 0, 0, "usage_reset", what, now, wt);
    return r;
}

CommandResult Controller::apply_config(const Command& c, uint64_t now, const WallTime& wt) {
    CommandResult r;
    if (!c.config) { r.err = Err::BadRequest; return r; }
    if (maintenance_) { r.err = Err::Maintenance; return r; }
    if (has_current_ || !queue_.empty() || phase_ != Phase::Idle) { r.err = Err::Busy; return r; }
    if (c.expected_revision != cfg_->revision || c.config->revision != cfg_->revision + 1) {
        r.err = Err::RevisionConflict;
        return r;
    }
    Errors errs;
    if (!validate_config(*c.config, inv_, errs)) {
        r.err = Err::InvalidConfig;
        log(EventType::ConfigRejected, c.origin, 0, 0, 0, "invalid", errs.empty() ? "" : errs[0].path, now, wt);
        return r;
    }
    PosixTz tz;
    if (!parse_posix_tz(c.config->time.tz_posix, tz)) { r.err = Err::InvalidConfig; return r; }
    if (!outs_.all_confirmed_off() && !outs_.all_off(now)) { r.err = Err::OutputsNotOff; return r; }
    cfg_ = c.config;
    tz_ = tz;
    outs_.configure(*cfg_);
    inputs_.configure(switch_inputs(*cfg_), input_channels_, now);
    arm_press_ch_ = 0;
    for (auto it = manual_duration_.begin(); it != manual_duration_.end();) {
        const Zone* z = cfg_->zone(it->first);
        if (!z || it->second > z->max_s) it = manual_duration_.erase(it);
        else ++it;
    }
    zone_end_ms_.clear();  // nothing queued (checked above): no soak can be pending
    {
        std::vector<uint16_t> ids;
        for (const Zone& z : cfg_->zones) ids.push_back(z.id);
        usage_.prune(ids);
    }
    next_dirty_ = true;
    clear_alarm("config_invalid", now, wt);
    log(EventType::ConfigApplied, c.origin, 0, 0, cfg_->revision, "applied", "", now, wt);
    r.value = cfg_->revision;
    return r;
}

void Controller::stop_all(Origin origin, const char* reason, uint64_t now, const WallTime& wt, uint64_t requested_ms) {
    end_test("stop_all", now, wt);
    arm_press_ch_ = 0;  // STOP also cancels an arm button being held: arming needs a new press
    bool had_current = has_current_;
    RunItem cur = current_;
    uint32_t ran_s = (had_current && phase_ == Phase::Watering) ? static_cast<uint32_t>((now - zone_started_ms_) / 1000) : 0;
    size_t dropped = queue_.size();
    queue_.clear();
    has_current_ = false;
    phase_ = Phase::Idle;
    busy_ = false;
    master_open_ = false;
    bool ok = outs_.all_off(now);
    if (requested_ms && now >= requested_ms) last_stop_latency_ms_ = static_cast<uint32_t>(now - requested_ms);
    Mode old = mode_;
    if (mode_ != Mode::Fault) mode_ = Mode::Disarmed;
    cancel_restore("stopped", now, wt);
    if (had_current) log(EventType::ZoneStopped, origin, cur.zone_id, cur.program_id, ran_s, "stop_all", reason, now, wt);
    log(EventType::StopAll, origin, 0, 0, static_cast<uint32_t>(dropped), reason, ok ? "outputs_off" : "outputs_unknown",
        now, wt);
    if (old != mode_) log(EventType::ModeChanged, origin, 0, 0, 0, to_string(mode_), to_string(old), now, wt);
    if (!ok) enter_fault("output_unknown", "stop_all_write_failed", now, wt);
    bump();
}

void Controller::enter_fault(const std::string& code, const std::string& detail, uint64_t now, const WallTime& wt) {
    end_test("fault", now, wt);
    raise(code, Severity::Critical, detail, now, wt);
    // Fault events are momentary: they stay latched until acknowledged, but are not a persisting condition.
    // Persisting conditions (output_unknown) are cleared only by successful recovery.
    if (code != "output_unknown") alarms_.clear(code);
    if (has_current_) {
        uint32_t ran_s = phase_ == Phase::Watering ? static_cast<uint32_t>((now - zone_started_ms_) / 1000) : 0;
        log(EventType::ZoneStopped, Origin::System, current_.zone_id, current_.program_id, ran_s, "fault", code, now, wt);
    }
    queue_.clear();
    has_current_ = false;
    phase_ = Phase::Idle;
    busy_ = false;
    master_open_ = false;
    cancel_restore("fault", now, wt);
    outs_.all_off(now);  // best effort; failures remain UNKNOWN and keep the fault latched
    if (outs_.any_unknown()) raise("output_unknown", Severity::Critical, "after_fault", now, wt);
    if (mode_ != Mode::Fault) {
        log(EventType::ModeChanged, Origin::System, 0, 0, 0, "fault", to_string(mode_), now, wt);
        mode_ = Mode::Fault;
    }
    bump();
}

void Controller::after_zone(uint64_t now, bool prev_test) {
    bump();
    if (!queue_.empty() && is_armed(mode_)) {
        uint64_t gap_ms = cfg_->limits.gap_s * 1000ull;
        if (prev_test && queue_.front().test) gap_ms = 0;  // quick test: no pause (ADR-041)
        uint64_t ready = 0;
        if (pick_next(now + gap_ms, ready) >= 0) {
            phase_ = Phase::Gap;
            phase_deadline_ms_ = now + gap_ms;
            return;
        }
        // Cycle & Soak (ADR-042): nothing may start by the end of the gap - close the master valve and soak.
    }
    if (master_open_) {
        phase_ = Phase::PostClose;
        phase_deadline_ms_ = now + cfg_->master.lag_s * 1000ull;
    } else {
        phase_ = Phase::Idle;  // advance() moves on to the next item or into Phase::Soak
        busy_ = false;
    }
}

bool Controller::open_current(uint64_t now, const WallTime& wt) {
    const Zone* z = cfg_->zone(current_.zone_id);
    if (!z || !z->enabled || !outs_.output_healthy(z->output)) {
        const char* why = !z || !z->enabled ? "skipped_unavailable" : "skipped_output_unavailable";
        log(EventType::ZoneStopped, current_.origin, current_.zone_id, current_.program_id, 0, why, "", now, wt);
        has_current_ = false;
        note_finished(current_, why, now, wt);
        after_zone(now, current_.test);
        return true;
    }
    Err e = outs_.turn_on(z->output, is_armed(mode_), now);
    if (e != Err::Ok) {
        enter_fault("output_write_failed", z->output.str() + ":" + to_string(e), now, wt);
        return false;
    }
    phase_ = Phase::Watering;
    zone_started_ms_ = now;
    deadline_ms_ = now + current_.duration_s * 1000ull;
    log(EventType::ZoneStarted, current_.origin, current_.zone_id, current_.program_id, current_.duration_s,
        current_.test ? "test" : current_.program_id ? "program" : "manual",
        current_.cycles > 1 ? "cycle " + std::to_string(current_.cycle) + "/" + std::to_string(current_.cycles)
                            : std::string(),
        now, wt);
    bump();
    return true;
}

void Controller::close_current(uint64_t now, const WallTime& wt, const char* reason) {
    if (!has_current_) return;
    const Zone* z = cfg_->zone(current_.zone_id);
    const bool watered = phase_ == Phase::Watering;
    uint32_t ran_s = watered ? static_cast<uint32_t>((now - zone_started_ms_) / 1000) : 0;
    Err e = Err::Ok;
    if (z) e = outs_.turn_off(z->output, now);
    RunItem done = current_;
    has_current_ = false;
    if (watered) zone_end_ms_[done.zone_id] = now;  // soak of the next cycle counts from here (ADR-042)
    log(EventType::ZoneStopped, done.origin, done.zone_id, done.program_id, ran_s, reason, "", now, wt);
    if (e != Err::Ok) {
        enter_fault("output_write_failed", (z ? z->output.str() : std::string("?")) + ":off", now, wt);
        return;
    }
    note_finished(done, reason, now, wt);
    if (done.test && test_items_left() == 0) end_test(reason, now, wt);
    after_zone(now, done.test);
}

uint64_t Controller::ready_at(const RunItem& it) const {
    if (it.soak_s == 0) return 0;
    auto e = zone_end_ms_.find(it.zone_id);
    return e == zone_end_ms_.end() ? 0 : e->second + it.soak_s * 1000ull;
}

int Controller::pick_next(uint64_t now, uint64_t& ready) const {
    ready = std::numeric_limits<uint64_t>::max();
    if (queue_.empty()) return -1;
    const RunItem& front = queue_.front();
    // Interleaving looks at the whole program run at the front; runs are never mixed.
    size_t n = 1;
    if (front.program_run != 0 && front.interleave)
        while (n < queue_.size() && queue_[n].program_run == front.program_run) ++n;
    for (size_t i = 0; i < n; ++i) {
        const RunItem& it = queue_[i];
        bool blocked = false;  // an earlier cycle of the same zone goes first
        for (size_t j = 0; j < i && !blocked; ++j) blocked = queue_[j].zone_id == it.zone_id;
        if (blocked) continue;
        const uint64_t at = ready_at(it);
        if (at <= now) return static_cast<int>(i);
        ready = std::min(ready, at);
    }
    return -1;
}

RunItem Controller::take_queued(int idx) {
    auto it = queue_.begin() + idx;
    RunItem r = *it;
    queue_.erase(it);
    return r;
}

void Controller::note_started(uint64_t now, const WallTime& wt) {
    if (current_.program_id == 0 || current_.program_run == started_run_) return;
    started_run_ = current_.program_run;
    log(EventType::ProgramStarted, current_.origin, 0, current_.program_id, 0, "started", "", now, wt);
}

void Controller::note_finished(const RunItem& last, const char* reason, uint64_t now, const WallTime& wt) {
    if (last.program_run == 0 || (has_current_ && current_.program_run == last.program_run)) return;
    if (std::any_of(queue_.begin(), queue_.end(), [&](const RunItem& q) { return q.program_run == last.program_run; }))
        return;
    log(EventType::ProgramFinished, last.origin, 0, last.program_id, 0, reason, "", now, wt);
}

uint16_t Controller::open_program() const {
    if (current_.program_run == 0 || current_.program_run != started_run_) return 0;
    const bool open = (has_current_ && phase_ != Phase::Idle) ||
                      std::any_of(queue_.begin(), queue_.end(),
                                  [&](const RunItem& q) { return q.program_run == current_.program_run; });
    return open ? current_.program_id : 0;
}

void Controller::advance(uint64_t now, const WallTime& wt) {
    for (int guard = 0; guard < 8; ++guard) {
        switch (phase_) {
            case Phase::Idle: {
                if (queue_.empty()) return;
                if (is_armed(mode_) && outs_.pending()) return;  // wait for confirmation (async outputs)
                if (!is_armed(mode_)) {
                    log(EventType::Info, Origin::System, 0, 0, static_cast<uint32_t>(queue_.size()), "queue_dropped",
                        to_string(mode_), now, wt);
                    queue_.clear();
                    bump();
                    return;
                }
                uint64_t ready = 0;
                const int idx = pick_next(now, ready);
                if (idx < 0) {  // Cycle & Soak: every zone of the run is still soaking (ADR-042)
                    phase_ = Phase::Soak;
                    phase_deadline_ms_ = ready;
                    bump();
                    return;
                }
                current_ = take_queued(idx);
                has_current_ = true;
                busy_ = true;
                busy_since_ms_ = now;
                note_started(now, wt);
                {
                    const Zone* cz = cfg_->zone(current_.zone_id);
                    if (cz && cz->enabled && !outs_.output_healthy(cz->output)) {
                        // Driver failing its readback: skip before the master valve is opened.
                        log(EventType::ZoneStopped, current_.origin, current_.zone_id, current_.program_id, 0,
                            "skipped_output_unavailable", cz->output.str(), now, wt);
                        has_current_ = false;
                        busy_ = false;
                        note_finished(current_, "skipped_output_unavailable", now, wt);
                        bump();
                        continue;  // nothing was opened: next queued item directly
                    }
                }
                if (cfg_->master.enabled && !master_open_) {
                    Err e = outs_.turn_on(cfg_->master.output, is_armed(mode_), now);
                    if (e != Err::Ok) {
                        enter_fault("output_write_failed", "master:" + std::string(to_string(e)), now, wt);
                        return;
                    }
                    master_open_ = true;
                    phase_ = Phase::PreOpen;
                    phase_deadline_ms_ = now + cfg_->master.lead_s * 1000ull;
                    bump();
                    continue;
                }
                if (!open_current(now, wt)) return;
                continue;
            }
            case Phase::PreOpen:
                if (now < phase_deadline_ms_) return;
                if (outs_.pending()) return;  // break-before-make across asynchronous outputs
                if (!open_current(now, wt)) return;
                continue;
            case Phase::Watering:
                if (now < deadline_ms_) return;
                close_current(now, wt, "completed");
                continue;
            case Phase::Gap: {
                if (now < phase_deadline_ms_) return;
                if (!queue_.empty() && is_armed(mode_) && outs_.pending()) return;  // previous OFF unconfirmed
                uint64_t ready = 0;
                const int idx = !queue_.empty() && is_armed(mode_) ? pick_next(now, ready) : -1;
                if (idx < 0) {
                    // Queue emptied or disarmed meanwhile; or (Cycle & Soak) nothing may start yet: the items stay.
                    if (!is_armed(mode_)) queue_.clear();
                    if (master_open_) {
                        phase_ = Phase::PostClose;
                        phase_deadline_ms_ = now + cfg_->master.lag_s * 1000ull;
                    } else {
                        phase_ = Phase::Idle;
                        busy_ = false;
                    }
                    bump();
                    continue;
                }
                current_ = take_queued(idx);
                has_current_ = true;
                note_started(now, wt);
                if (!open_current(now, wt)) return;
                continue;
            }
            case Phase::PostClose:
                if (now < phase_deadline_ms_) return;
                if (master_open_) {
                    master_open_ = false;
                    if (outs_.turn_off(cfg_->master.output, now) != Err::Ok) {
                        enter_fault("output_write_failed", "master:off", now, wt);
                        return;
                    }
                }
                phase_ = Phase::Idle;
                busy_ = false;
                bump();
                continue;
            case Phase::Soak:
                // Everything is closed; the busy period (cycle limit) has ended. STOP/disarm clear the queue.
                if (!queue_.empty() && is_armed(mode_) && now < phase_deadline_ms_) return;
                phase_ = Phase::Idle;
                bump();
                continue;
        }
    }
}

void Controller::handle_violations(const std::vector<SupervisorViolation>& v, uint64_t now, const WallTime& wt) {
    bool read_failed = false;
    for (const auto& x : v) {
        std::string code = x.code;
        if (code == "readback_failed") {
            read_failed = true;
            continue;
        }
        if (code == "driver_reset") {
            raise("output_driver_reset", Severity::Warning, x.ref.driver, now, wt);
            continue;
        }
        enter_fault("supervisor_" + code, x.ref.str(), now, wt);
    }
    if (read_failed) {
        if (!readback_failing_) {
            readback_failing_ = true;
            readback_fail_since_ms_ = now;
        }
        raise("readback_failed", Severity::Warning, "", now, wt);
        bool any_on = false;
        for (const auto& c : outs_.channels()) any_on = any_on || c.state == OutState::On;
        if (any_on && now - readback_fail_since_ms_ > 3000) enter_fault("readback_failed_while_on", "", now, wt);
    }
}

void Controller::run_scheduler(uint64_t now, const WallTime& wt) {
    std::vector<DueOccurrence> due;
    std::vector<ScheduleNote> notes;
    sched_.evaluate(*cfg_, tz_, wt, due, notes);
    for (const auto& n : notes) {
        switch (n.kind) {
            case ScheduleNote::Kind::JumpForward:
                log(EventType::Time, Origin::System, 0, 0, static_cast<uint32_t>(n.value), "time_jump_forward",
                    "no_catch_up", now, wt);
                next_dirty_ = true;
                break;
            case ScheduleNote::Kind::JumpBackward:
                log(EventType::Time, Origin::System, 0, 0, static_cast<uint32_t>(n.value), "time_jump_backward", "", now,
                    wt);
                next_dirty_ = true;
                break;
            case ScheduleNote::Kind::Nonexistent:
                log(EventType::ProgramSkipped, Origin::Schedule, 0, n.program_id, static_cast<uint32_t>(n.value),
                    "nonexistent_local_time", "", now, wt);
                break;
            case ScheduleNote::Kind::BecameValid:
                log(EventType::Time, Origin::System, 0, 0, 0, "time_valid", "", now, wt);
                next_dirty_ = true;
                break;
            case ScheduleNote::Kind::BecameInvalid:
                log(EventType::Time, Origin::System, 0, 0, 0, "time_invalid", "", now, wt);
                next_dirty_ = true;
                break;
        }
    }
    for (const auto& d : due) {
        next_dirty_ = true;
        if (mode_ != Mode::Auto) {
            log(EventType::ProgramSkipped, Origin::Schedule, 0, d.program_id, d.minute, to_string(mode_), "", now, wt);
            continue;
        }
        if (inputs_.function_active(InputFunction::Rain)) {
            log(EventType::ProgramSkipped, Origin::Schedule, 0, d.program_id, d.minute, "rain", "", now, wt);
            continue;
        }
        if (inputs_.function_active_or_unknown(InputFunction::Rain)) {
            // Configured rain sensor that cannot be read: do not water automatically (conservative policy).
            log(EventType::ProgramSkipped, Origin::Schedule, 0, d.program_id, d.minute, "rain_unknown", "", now, wt);
            continue;
        }
        CommandResult r = start_program(d.program_id, Origin::Schedule, now, wt, d.utc);
        if (r.err != Err::Ok) {
            log(EventType::ProgramSkipped, Origin::Schedule, 0, d.program_id, d.minute, to_string(r.err), "", now, wt);
        }
    }
}

void Controller::recompute_next_runs(const WallTime& wt) {
    next_runs_.clear();
    for (const auto& p : cfg_->programs) {
        int64_t t = 0;
        if (!(wt.valid && Scheduler::next_run(p, tz_, wt.utc, t))) t = 0;
        next_runs_.push_back({p.id, t});
    }
}

void Controller::update_inputs(uint32_t raw_mask, bool ok, uint64_t now, const WallTime& wt) {
    std::vector<InputChange> changes;
    inputs_.update(raw_mask, ok, now, changes);
    if (!ok) raise("input_read_failed", Severity::Warning, "", now, wt);
    else if (alarms_.has("input_read_failed")) clear_alarm("input_read_failed", now, wt);
    bool stop = false;
    for (const auto& c : changes) {
        log(EventType::InputChanged, Origin::Input, 0, 0, c.active ? 1 : 0, "di" + std::to_string(c.channel), "", now,
            wt);
        const InputState& s = inputs_.states()[c.channel - 1];
        if (c.active && s.enabled && s.function == InputFunction::Stop) stop = true;
        if (c.active && s.enabled && s.function == InputFunction::Arm) {
            arm_press_ch_ = c.channel;
            arm_press_ms_ = now;
        }
    }
    // A STOP input that is active - or unreadable - while armed or watering always stops, also when it
    // became active without an edge (assigned while already pressed, first valid sample after an error).
    if (!stop && (is_armed(mode_) || busy_) && inputs_.function_active_or_unknown(InputFunction::Stop)) stop = true;
    if (stop) stop_all(Origin::Input, "input_stop", now, wt);  // always: also re-asserts outputs off
    arm_button_step(now, wt);
    if (!changes.empty()) bump();
}

// Arm button (ADR-045). Only a fresh press counts: a change from a known released state, held for kArmHoldMs. A button
// already active at boot, after a read error or when the function is assigned never arms. One attempt per press.
void Controller::arm_button_step(uint64_t now, const WallTime& wt) {
    if (!arm_press_ch_) return;
    const InputState& s = inputs_.states()[arm_press_ch_ - 1];
    if (!s.valid || !s.active) { arm_press_ch_ = 0; return; }  // released too early, or unreadable
    if (now - arm_press_ms_ < kArmHoldMs) return;
    arm_press_ch_ = 0;
    const bool already = mode_ == Mode::Auto;
    const CommandResult r = set_mode(Mode::Auto, Origin::Input, now, wt);
    // The signal runner confirms or refuses from these events (signals.cpp), so every attempt logs exactly one.
    if (r.err != Err::Ok) log(EventType::CommandRejected, Origin::Input, 0, 0, 0, to_string(r.err), "arm_button", now, wt);
    else if (already) log(EventType::Info, Origin::Input, 0, 0, 0, "arm_button", "already_armed", now, wt);
}

bool Controller::scheduled_run_active() const {
    if (has_current_ && current_.origin == Origin::Schedule) return true;
    return std::any_of(queue_.begin(), queue_.end(), [](const RunItem& q) { return q.origin == Origin::Schedule; });
}

// Not a STOP: outputs close in the normal order (zone, then the master valve after its lag), the mode stays and no
// alarm is raised. Runs started by hand ignore the rain, as their start does. An unreadable sensor interrupts nothing:
// it proves no rain, and a read error already raises input_read_failed.
void Controller::rain_step(uint64_t now, const WallTime& wt) {
    if (!cfg_->rain.interrupt || !scheduled_run_active()) return;
    if (inputs_.function_active_ms(InputFunction::Rain, now) < cfg_->rain.delay_s * 1000ull) return;
    const bool current = has_current_ && current_.origin == Origin::Schedule;
    std::map<uint32_t, uint16_t> waiting;  // runs without an open zone: run -> program
    for (const RunItem& q : queue_)
        if (q.origin == Origin::Schedule && !(current && q.program_run == current_.program_run))
            waiting[q.program_run] = q.program_id;
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [](const RunItem& q) { return q.origin == Origin::Schedule; }),
                 queue_.end());
    if (phase_ == Phase::Soak) phase_deadline_ms_ = now;  // nothing left to wait for (Cycle & Soak)
    if (current) close_current(now, wt, "rain");
    for (const auto& w : waiting) log(EventType::ProgramFinished, Origin::Schedule, 0, w.second, 0, "rain", "", now, wt);
    bump();
}

void Controller::tick(uint64_t now, const WallTime& wt) {
    std::vector<SupervisorViolation> v;
    outs_.supervise(now, v);
    bool did_readback = false;
    if (now - last_readback_ms_ >= kReadbackPeriodMs) {
        last_readback_ms_ = now;
        outs_.verify_readback(now, v);
        did_readback = true;
    }
    handle_violations(v, now, wt);
    if (did_readback && readback_failing_ &&
        std::none_of(v.begin(), v.end(), [](const SupervisorViolation& x) { return std::string(x.code) == "readback_failed"; })) {
        readback_failing_ = false;
        clear_alarm("readback_failed", now, wt);
    }

    // Recovery: retry switching everything off while any output state is unknown (only when not watering).
    if (outs_.any_unknown() && !busy_ && now - last_recovery_ms_ >= kRecoveryPeriodMs) {
        last_recovery_ms_ = now;
        if (outs_.all_off(now)) {
            clear_alarm("output_unknown", now, wt);
            log(EventType::Info, Origin::System, 0, 0, 0, "outputs_recovered", "", now, wt);
            bump();
        }
    }
    if (mode_ == Mode::Fault && !alarms_.blocking() && outs_.all_confirmed_off()) {
        mode_ = Mode::Disarmed;
        log(EventType::ModeChanged, Origin::System, 0, 0, 0, "disarmed", "fault_cleared", now, wt);
        bump();
    }
    if (busy_ && now - busy_since_ms_ > cfg_->limits.cycle_max_s * 1000ull + kCycleMarginMs) {
        enter_fault("cycle_limit_exceeded", "", now, wt);
    }

    if (maintenance_ && now - maintenance_since_ms_ >= kMaintenanceMaxMs) {
        maintenance_ = false;
        log(EventType::Info, Origin::System, 0, 0, 0, "maintenance_off", "timeout", now, wt);
        bump();
    }

    usage_.set_time(wt);
    if (rearm_pending_ || resume_pending_) restore_step(now, wt);
    rain_step(now, wt);  // before advance(): no further zone opens once the rain is confirmed
    advance(now, wt);
    if (test_total_ && test_items_left() == 0) end_test("completed", now, wt);  // last test zone was skipped
    if (resumes_ && !busy_ && !has_current_ && queue_.empty()) resumes_ = 0;  // the resumed run has ended
    run_scheduler(now, wt);

    if (!wt.valid) {
        if (!alarms_.has("time_invalid")) raise("time_invalid", Severity::Warning, "", now, wt);
    } else if (alarms_.has("time_invalid")) {
        clear_alarm("time_invalid", now, wt);
    }
    if (next_dirty_ || now - last_next_calc_ms_ >= 30000) {
        recompute_next_runs(wt);
        last_next_calc_ms_ = now;
        if (next_dirty_) bump();
        next_dirty_ = false;
    }
}

void Controller::fill(StatusSnapshot& s, uint64_t now, const WallTime& wt) const {
    s.taken_ms = now;
    s.wall = wt;
    s.version = version_;
    s.mode = mode_;
    s.phase = phase_;
    s.has_current = has_current_;
    s.current = current_;
    s.zone_started_ms = zone_started_ms_;
    s.deadline_ms = deadline_ms_;
    s.phase_deadline_ms = phase_deadline_ms_;
    s.busy_since_ms = busy_ ? busy_since_ms_ : 0;
    s.queue.assign(queue_.begin(), queue_.end());
    s.outputs = outs_.channels();
    s.inputs = inputs_.states();
    s.alarms = alarms_.list();
    s.next_runs = next_runs_;
    s.manual_duration_s = manual_duration_;
    s.config = cfg_;
    s.rain_active = inputs_.function_active(InputFunction::Rain);
    s.rain_configured = inputs_.function_configured(InputFunction::Rain);
    if (s.rain_active && cfg_->rain.interrupt && scheduled_run_active()) {
        const uint64_t left = cfg_->rain.delay_s * 1000ull - std::min<uint64_t>(cfg_->rain.delay_s * 1000ull,
                                                                               inputs_.function_active_ms(InputFunction::Rain, now));
        s.rain_interrupt_in_s = static_cast<int32_t>((left + 999) / 1000);
    }
    s.last_stop_latency_ms = last_stop_latency_ms_;
    s.maintenance = maintenance_;
    s.commands_ok = commands_ok_;
    s.commands_rejected = commands_rejected_;
    s.boot = boot_;
    s.rearm_pending = rearm_pending_;
    s.resume_pending = resume_pending_;
    s.test_total = test_total_;
    s.test_duration_s = test_duration_s_;
    s.usage = usage_.snapshot();
    s.resume_until_utc = resume_pending_ && resume_.utc
                             ? resume_.utc + static_cast<int64_t>(cfg_->power_loss.resume_window_min) * 60
                             : 0;
}

}  // namespace gc
