#include "gc/controller.hpp"

#include <algorithm>

namespace gc {

namespace {
constexpr size_t kDedupeSize = 32;
}

Controller::Controller(SafeOutputs& outputs, EventLog& log, uint8_t input_channels)
    : outs_(outputs), log_(log), input_channels_(input_channels) {
    inv_ = outs_.inventory(input_channels);
    cfg_ = std::make_shared<Config>(default_config(inv_));
    parse_posix_tz(cfg_->time.tz_posix, tz_);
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

void Controller::clear_alarm(const std::string& code, uint64_t now, const WallTime& wt) {
    if (!alarms_.has(code)) return;
    if (alarms_.clear(code)) {
        log(EventType::AlarmCleared, Origin::System, 0, 0, 0, code, "", now, wt);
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
    inputs_.configure(cfg_->inputs, input_channels_, now);
    mode_ = Mode::Disarmed;
    phase_ = Phase::Idle;
    queue_.clear();
    has_current_ = false;
    busy_ = false;
    master_open_ = false;
    bool off_ok = outs_.all_off(now);
    log(EventType::Boot, Origin::System, 0, 0, cfg_->revision, info.reset_reason, off_ok ? "outputs_off" : "outputs_unknown",
        now, wt);
    if (info.config_corrupt) raise("config_load_failed", Severity::Warning, "defaults_in_use", now, wt, true);
    if (info.reset_abnormal) raise("reset_abnormal", Severity::Warning, info.reset_reason, now, wt, true);
    if (!off_ok) enter_fault("output_unknown", "boot_all_off_failed", now, wt);
    next_dirty_ = true;
    bump();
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
        case CmdType::ClearAlarm: clear_alarm(c.code, now, wt); break;
        case CmdType::SetMaintenance: r = set_maintenance(c.on, c.origin, now, wt); break;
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
    for (const auto& q : queue_) total += gap + q.duration_s * 1000ull;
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
    for (const auto& st : p->steps) {
        const Zone* z = cfg_->zone(st.zone_id);
        if (!z || !z->enabled) {
            log(EventType::Info, origin, st.zone_id, id, 0, "step_skipped_zone_disabled", "", now, wt);
            continue;
        }
        uint64_t d = adjusted_step_seconds(*cfg_, *z, st.duration_s);
        if (d < 1) {
            log(EventType::Info, origin, st.zone_id, id, st.duration_s, "step_skipped_adjust",
                std::to_string(cfg_->adjust_pct) + "%", now, wt);
            continue;
        }
        if (static_cast<uint64_t>(st.duration_s) * static_cast<uint64_t>(cfg_->adjust_pct) > z->max_s * 100ull)
            log(EventType::Info, origin, st.zone_id, id, static_cast<uint32_t>(d), "step_clamped_max",
                std::to_string(cfg_->adjust_pct) + "%", now, wt);
        RunItem it;
        it.origin = origin;
        it.zone_id = z->id;
        it.program_id = id;
        it.duration_s = static_cast<uint32_t>(d);
        items.push_back(it);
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
        std::to_string(items.size()) + " steps", now, wt);
    r.value = prun;
    advance(now, wt);
    return r;
}

CommandResult Controller::stop_zone(uint16_t id, Origin origin, uint64_t now, const WallTime& wt) {
    CommandResult r;
    if (!cfg_->zone(id)) { r.err = Err::NotFound; return r; }
    size_t before = queue_.size();
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [&](const RunItem& q) { return q.zone_id == id; }),
                 queue_.end());
    r.value = static_cast<uint32_t>(before - queue_.size());
    if (r.value) log(EventType::Info, origin, id, 0, r.value, "zone_dequeued", "", now, wt);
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
    if (m == mode_) return r;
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
    inputs_.configure(cfg_->inputs, input_channels_, now);
    for (auto it = manual_duration_.begin(); it != manual_duration_.end();) {
        const Zone* z = cfg_->zone(it->first);
        if (!z || it->second > z->max_s) it = manual_duration_.erase(it);
        else ++it;
    }
    next_dirty_ = true;
    clear_alarm("config_invalid", now, wt);
    log(EventType::ConfigApplied, c.origin, 0, 0, cfg_->revision, "applied", "", now, wt);
    r.value = cfg_->revision;
    return r;
}

void Controller::stop_all(Origin origin, const char* reason, uint64_t now, const WallTime& wt, uint64_t requested_ms) {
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
    if (had_current) log(EventType::ZoneStopped, origin, cur.zone_id, cur.program_id, ran_s, "stop_all", reason, now, wt);
    log(EventType::StopAll, origin, 0, 0, static_cast<uint32_t>(dropped), reason, ok ? "outputs_off" : "outputs_unknown",
        now, wt);
    if (old != mode_) log(EventType::ModeChanged, origin, 0, 0, 0, to_string(mode_), to_string(old), now, wt);
    if (!ok) enter_fault("output_unknown", "stop_all_write_failed", now, wt);
    bump();
}

void Controller::enter_fault(const std::string& code, const std::string& detail, uint64_t now, const WallTime& wt) {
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
    outs_.all_off(now);  // best effort; failures remain UNKNOWN and keep the fault latched
    if (outs_.any_unknown()) raise("output_unknown", Severity::Critical, "after_fault", now, wt);
    if (mode_ != Mode::Fault) {
        log(EventType::ModeChanged, Origin::System, 0, 0, 0, "fault", to_string(mode_), now, wt);
        mode_ = Mode::Fault;
    }
    bump();
}

void Controller::after_zone(uint64_t now) {
    if (!queue_.empty() && is_armed(mode_)) {
        phase_ = Phase::Gap;
        phase_deadline_ms_ = now + cfg_->limits.gap_s * 1000ull;
    } else if (master_open_) {
        phase_ = Phase::PostClose;
        phase_deadline_ms_ = now + cfg_->master.lag_s * 1000ull;
    } else {
        phase_ = Phase::Idle;
        busy_ = false;
    }
    bump();
}

bool Controller::open_current(uint64_t now, const WallTime& wt) {
    const Zone* z = cfg_->zone(current_.zone_id);
    if (!z || !z->enabled || !outs_.output_healthy(z->output)) {
        log(EventType::ZoneStopped, current_.origin, current_.zone_id, current_.program_id, 0,
            !z || !z->enabled ? "skipped_unavailable" : "skipped_output_unavailable", "", now, wt);
        has_current_ = false;
        after_zone(now);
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
        current_.program_id ? "program" : "manual", "", now, wt);
    bump();
    return true;
}

void Controller::close_current(uint64_t now, const WallTime& wt, const char* reason) {
    if (!has_current_) return;
    const Zone* z = cfg_->zone(current_.zone_id);
    uint32_t ran_s = phase_ == Phase::Watering ? static_cast<uint32_t>((now - zone_started_ms_) / 1000) : 0;
    Err e = Err::Ok;
    if (z) e = outs_.turn_off(z->output, now);
    RunItem done = current_;
    has_current_ = false;
    log(EventType::ZoneStopped, done.origin, done.zone_id, done.program_id, ran_s, reason, "", now, wt);
    if (e != Err::Ok) {
        enter_fault("output_write_failed", (z ? z->output.str() : std::string("?")) + ":off", now, wt);
        return;
    }
    if (done.program_run != 0 &&
        std::none_of(queue_.begin(), queue_.end(), [&](const RunItem& q) { return q.program_run == done.program_run; })) {
        log(EventType::ProgramFinished, done.origin, 0, done.program_id, 0, reason, "", now, wt);
    }
    after_zone(now);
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
                current_ = queue_.front();
                queue_.pop_front();
                has_current_ = true;
                busy_ = true;
                busy_since_ms_ = now;
                if (current_.program_id != 0)
                    log(EventType::ProgramStarted, current_.origin, 0, current_.program_id, 0, "started", "", now, wt);
                {
                    const Zone* cz = cfg_->zone(current_.zone_id);
                    if (cz && cz->enabled && !outs_.output_healthy(cz->output)) {
                        // Driver failing its readback: skip before the master valve is opened.
                        log(EventType::ZoneStopped, current_.origin, current_.zone_id, current_.program_id, 0,
                            "skipped_output_unavailable", cz->output.str(), now, wt);
                        has_current_ = false;
                        busy_ = false;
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
                if (queue_.empty() || !is_armed(mode_)) {
                    queue_.clear();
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
                uint32_t prev_run = current_.program_run;
                current_ = queue_.front();
                queue_.pop_front();
                has_current_ = true;
                if (current_.program_id != 0 && current_.program_run != prev_run)
                    log(EventType::ProgramStarted, current_.origin, 0, current_.program_id, 0, "started", "", now, wt);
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
    }
    // A STOP input that is active - or unreadable - while armed or watering always stops, also when it
    // became active without an edge (assigned while already pressed, first valid sample after an error).
    if (!stop && (is_armed(mode_) || busy_) && inputs_.function_active_or_unknown(InputFunction::Stop)) stop = true;
    if (stop) stop_all(Origin::Input, "input_stop", now, wt);  // always: also re-asserts outputs off
    if (!changes.empty()) bump();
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

    advance(now, wt);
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
    s.last_stop_latency_ms = last_stop_latency_ms_;
    s.maintenance = maintenance_;
    s.commands_ok = commands_ok_;
    s.commands_rejected = commands_rejected_;
    s.boot = boot_;
}

}  // namespace gc
