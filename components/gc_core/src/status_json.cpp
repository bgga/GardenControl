#include "gc/status_json.hpp"

#include "gc/tz.hpp"

namespace gc {

static uint32_t ceil_s(uint64_t ms) { return static_cast<uint32_t>((ms + 999) / 1000); }

bool program_in_progress(const StatusSnapshot& s, uint16_t program_id) {
    if (program_id == 0) return false;
    if (s.has_current) return s.current.program_id == program_id;
    const bool pause = s.phase == Phase::Gap || s.phase == Phase::PostClose || s.phase == Phase::Soak;
    return pause && !s.queue.empty() && s.queue.front().program_id == program_id;
}

uint32_t remaining_s(const StatusSnapshot& s, uint64_t now_ms) {
    if (!s.has_current || s.phase != Phase::Watering) return s.has_current ? s.current.duration_s : 0;
    return s.deadline_ms > now_ms ? ceil_s(s.deadline_ms - now_ms) : 0;
}

static const char* role_str(OutRole r) {
    switch (r) {
        case OutRole::Zone: return "zone";
        case OutRole::Master: return "master";
        default: return "unassigned";
    }
}

void add_link_info(cJSON* o) {
    jadd_int(o, "proto", kLinkProto);
    cJSON* caps = cJSON_AddArrayToObject(o, "caps");
    for (const char* c : {"cmd_json", "cmd_result_v1", "event_stream", "api_tokens", "history_rest", "config_rest"})
        cJSON_AddItemToArray(caps, cJSON_CreateString(c));
}

Json device_json(const DeviceInfo& d) {
    Json o = Json::object();
    jadd_str(o.get(), "id", d.device_id);
    jadd_str(o.get(), "fw_version", d.fw_version);
    jadd_str(o.get(), "build", d.build);
    jadd_str(o.get(), "board", d.board);
    jadd_bool(o.get(), "simulated", d.simulated);
    jadd_str(o.get(), "hw_status", d.hw_status);
    if (!d.hil_report.empty()) jadd_str(o.get(), "hil_report", d.hil_report);
    return o;
}

Json alarm_json(const Alarm& a) {
    Json o = Json::object();
    jadd_int(o.get(), "id", a.id);
    jadd_str(o.get(), "code", a.code);
    jadd_str(o.get(), "detail", a.detail);
    jadd_str(o.get(), "severity", to_string(a.severity));
    jadd_bool(o.get(), "active", a.active);
    jadd_bool(o.get(), "acked", a.acked);
    jadd_bool(o.get(), "latched", a.latched);
    jadd_int(o.get(), "count", a.count);
    jadd_int(o.get(), "raised_utc", a.raised_utc);
    return o;
}

Json alarms_json(const StatusSnapshot& s) {
    Json arr = Json::array();
    for (const Alarm& a : s.alarms) cJSON_AddItemToArray(arr.get(), alarm_json(a).release());
    return arr;
}

Json event_json(const Event& e) {
    Json o = Json::object();
    jadd_int(o.get(), "seq", e.seq);
    jadd_int(o.get(), "utc", e.utc);
    jadd_int(o.get(), "mono_ms", static_cast<int64_t>(e.mono_ms));
    jadd_str(o.get(), "type", to_string(e.type));
    jadd_str(o.get(), "origin", to_string(e.origin));
    if (e.zone_id) jadd_int(o.get(), "zone_id", e.zone_id);
    if (e.program_id) jadd_int(o.get(), "program_id", e.program_id);
    jadd_int(o.get(), "value", e.value);
    jadd_str(o.get(), "code", e.code);
    jadd_str(o.get(), "detail", e.detail);
    return o;
}

static Json run_item_json(const RunItem& r, const Config* cfg) {
    Json o = Json::object();
    jadd_int(o.get(), "run_id", r.run_id);
    jadd_int(o.get(), "zone_id", r.zone_id);
    const Zone* z = cfg ? cfg->zone(r.zone_id) : nullptr;
    jadd_str(o.get(), "zone_name", z ? z->name : std::string());
    jadd_int(o.get(), "program_id", r.program_id);
    jadd_str(o.get(), "origin", to_string(r.origin));
    jadd_int(o.get(), "duration_s", r.duration_s);
    if (r.cycles > 1) {  // Cycle & Soak (ADR-042)
        jadd_int(o.get(), "cycle", r.cycle);
        jadd_int(o.get(), "cycles", r.cycles);
    }
    if (r.test) jadd_bool(o.get(), "test", true);  // service-mode quick test (ADR-041)
    return o;
}

Json status_json(const StatusSnapshot& s, uint64_t now_ms, const DeviceInfo& d) {
    const Config* cfg = s.config.get();
    Json o = Json::object();
    cJSON* r = o.get();
    cJSON_AddItemToObject(r, "device", device_json(d).release());
    jadd_int(r, "version", s.version);
    jadd_str(r, "mode", to_string(s.mode));
    jadd_bool(r, "armed", is_armed(s.mode));
    jadd_bool(r, "maintenance", s.maintenance);
    jadd_str(r, "phase", to_string(s.phase));
    jadd_int(r, "revision", cfg ? cfg->revision : 0);
    jadd_int(r, "uptime_s", static_cast<int64_t>(now_ms / 1000));
    jadd_str(r, "boot_id", s.boot.boot_id);

    Json t = Json::object();
    jadd_bool(t.get(), "valid", s.wall.valid);
    if (s.wall.valid) {
        jadd_int(t.get(), "utc", s.wall.utc);
        PosixTz tz;
        if (cfg && parse_posix_tz(cfg->time.tz_posix, tz)) jadd_str(t.get(), "local", format_local_iso(tz, s.wall.utc));
    }
    if (cfg) jadd_str(t.get(), "tz", cfg->time.tz_name);
    cJSON_AddItemToObject(r, "time", t.release());

    if (s.has_current) {
        Json c = run_item_json(s.current, cfg);
        uint32_t rem = remaining_s(s, now_ms);
        jadd_int(c.get(), "remaining_s", rem);
        uint32_t elapsed = (s.phase == Phase::Watering && now_ms > s.zone_started_ms)
                               ? static_cast<uint32_t>((now_ms - s.zone_started_ms) / 1000)
                               : 0;
        jadd_int(c.get(), "elapsed_s", elapsed);
        cJSON_AddItemToObject(r, "current", c.release());
    } else {
        jadd_null(r, "current");
    }
    jadd_int(r, "phase_remaining_s",
             s.phase != Phase::Idle && s.phase_deadline_ms > now_ms ? ceil_s(s.phase_deadline_ms - now_ms) : 0);

    Json q = Json::array();
    for (const RunItem& it : s.queue) cJSON_AddItemToArray(q.get(), run_item_json(it, cfg).release());
    cJSON_AddItemToObject(r, "queue", q.release());

    if (s.test_total) {
        uint32_t left = s.has_current && s.current.test ? 1 : 0;
        for (const RunItem& it : s.queue) left += it.test ? 1 : 0;
        Json st = Json::object();
        jadd_int(st.get(), "total", s.test_total);
        jadd_int(st.get(), "done", s.test_total > left ? s.test_total - left : 0);
        jadd_int(st.get(), "duration_s", s.test_duration_s);
        cJSON_AddItemToObject(r, "service_test", st.release());
    } else {
        jadd_null(r, "service_test");
    }

    Json outs = Json::array();
    for (const OutputChannelState& c : s.outputs) {
        Json x = Json::object();
        jadd_str(x.get(), "ref", c.ref.str());
        jadd_str(x.get(), "role", role_str(c.role));
        if (c.zone_id) jadd_int(x.get(), "zone_id", c.zone_id);
        jadd_str(x.get(), "state", to_string(c.state));
        jadd_bool(x.get(), "simulated", c.simulated);
        // Only the commanded/register state is known; relay contacts are never measured (SAFETY.md).
        jadd_str(x.get(), "confirmation", c.simulated ? "simulated" : "register_only");
        cJSON_AddItemToArray(outs.get(), x.release());
    }
    cJSON_AddItemToObject(r, "outputs", outs.release());

    Json ins = Json::array();
    for (const InputState& i : s.inputs) {
        Json x = Json::object();
        jadd_int(x.get(), "channel", i.channel);
        const InputCfg* ic = nullptr;
        if (cfg) {
            for (const InputCfg& c : cfg->inputs) {
                if (c.channel == i.channel) ic = &c;
            }
        }
        jadd_str(x.get(), "name", ic ? ic->name : std::string());
        jadd_bool(x.get(), "enabled", i.enabled);
        const bool pulses = cfg && cfg->flow.enabled && cfg->flow.input == i.channel;  // counted by the flow meter
        jadd_str(x.get(), "function", pulses ? "flow" : to_string(i.function));
        jadd_bool(x.get(), "valid", i.valid);
        jadd_bool(x.get(), "active", i.active);
        jadd_bool(x.get(), "raw", i.raw);
        cJSON_AddItemToArray(ins.get(), x.release());
    }
    cJSON_AddItemToObject(r, "inputs", ins.release());

    cJSON_AddItemToObject(r, "alarms", alarms_json(s).release());
    bool blocking = false;
    for (const Alarm& a : s.alarms) {
        if (a.severity == Severity::Critical && (a.active || !a.acked)) blocking = true;
    }
    jadd_bool(r, "alarms_blocking", blocking);

    Json rain = Json::object();
    jadd_bool(rain.get(), "configured", s.rain_configured);
    jadd_bool(rain.get(), "active", s.rain_active);
    if (s.rain_interrupt_in_s >= 0) jadd_int(rain.get(), "interrupt_in_s", s.rain_interrupt_in_s);
    cJSON_AddItemToObject(r, "rain", rain.release());

    Json nr = Json::array();
    for (const auto& p : s.next_runs) {
        Json x = Json::object();
        jadd_int(x.get(), "program_id", p.first);
        if (p.second) jadd_int(x.get(), "utc", p.second);
        else jadd_null(x.get(), "utc");
        cJSON_AddItemToArray(nr.get(), x.release());
    }
    cJSON_AddItemToObject(r, "next_runs", nr.release());

    Json st = Json::object();
    jadd_int(st.get(), "last_stop_latency_ms", s.last_stop_latency_ms);
    jadd_int(st.get(), "commands_ok", s.commands_ok);
    jadd_int(st.get(), "commands_rejected", s.commands_rejected);
    cJSON_AddItemToObject(r, "stats", st.release());

    Json b = Json::object();
    jadd_str(b.get(), "reset_reason", s.boot.reset_reason);
    jadd_bool(b.get(), "reset_abnormal", s.boot.reset_abnormal);
    jadd_bool(b.get(), "config_loaded", s.boot.config_loaded);
    jadd_bool(b.get(), "config_corrupt", s.boot.config_corrupt);
    // Power-loss policy (ADR-040): restore steps still waiting after this boot.
    jadd_bool(b.get(), "rearm_pending", s.rearm_pending);
    jadd_bool(b.get(), "resume_pending", s.resume_pending);
    if (s.resume_until_utc) jadd_int(b.get(), "resume_until", s.resume_until_utc);
    else jadd_null(b.get(), "resume_until");
    cJSON_AddItemToObject(r, "boot", b.release());
    return o;
}

static Json usage_counter_json(const UsageCounter* c, uint64_t live_ms) {
    Json o = Json::object();
    jadd_int(o.get(), "count", c ? c->count : 0);
    jadd_int(o.get(), "on_s", static_cast<int64_t>(((c ? c->on_ms : 0) + live_ms) / 1000));
    if (c && c->since_utc) jadd_int(o.get(), "since_utc", c->since_utc);
    else jadd_null(o.get(), "since_utc");
    return o;
}

Json usage_json(const StatusSnapshot& s, uint64_t now_ms) {
    Json o = Json::object();
    cJSON* r = o.get();
    const UsageSnapshot* u = s.usage.get();
    const Config* cfg = s.config.get();
    auto live = [&](const OutputChannelState& c) -> uint64_t {
        return c.state == OutState::On && now_ms > c.on_since_ms ? now_ms - c.on_since_ms : 0;
    };
    // Outputs in channel order; the one switched on now includes its running time.
    Json outs = Json::array();
    for (const OutputChannelState& c : s.outputs) {
        const std::string ref = c.ref.str();
        const UsageCounter* uc = nullptr;
        if (u)
            for (const auto& e : u->outputs)
                if (e.first == ref) uc = &e.second;
        Json x = usage_counter_json(uc, live(c));
        jadd_str(x.get(), "ref", ref);
        jadd_str(x.get(), "role", role_str(c.role));
        if (c.zone_id) jadd_int(x.get(), "zone_id", c.zone_id);
        jadd_bool(x.get(), "on", c.state == OutState::On);
        cJSON_AddItemToArray(outs.get(), x.release());
    }
    cJSON_AddItemToObject(r, "outputs", outs.release());
    // Zones: configured ones in configuration order, then deleted zones that still have counters.
    auto zone_live = [&](uint16_t id) -> uint64_t {
        for (const OutputChannelState& c : s.outputs)
            if (c.role == OutRole::Zone && c.zone_id == id) return live(c);
        return 0;
    };
    auto zone_counter = [&](uint16_t id) -> const UsageCounter* {
        if (u)
            for (const auto& e : u->zones)
                if (e.first == id) return &e.second;
        return nullptr;
    };
    Json zs = Json::array();
    if (cfg) {
        for (const Zone& z : cfg->zones) {
            Json x = usage_counter_json(zone_counter(z.id), zone_live(z.id));
            jadd_int(x.get(), "zone_id", z.id);
            jadd_str(x.get(), "name", z.name);
            jadd_bool(x.get(), "configured", true);
            cJSON_AddItemToArray(zs.get(), x.release());
        }
    }
    if (u) {
        for (const auto& e : u->zones) {
            if (cfg && cfg->zone(e.first)) continue;
            Json x = usage_counter_json(&e.second, 0);
            jadd_int(x.get(), "zone_id", e.first);
            jadd_str(x.get(), "name", "");
            jadd_bool(x.get(), "configured", false);
            cJSON_AddItemToArray(zs.get(), x.release());
        }
    }
    cJSON_AddItemToObject(r, "zones", zs.release());
    const bool master_cfg = cfg && cfg->master.enabled;
    if (master_cfg || (u && u->has_master)) {
        uint64_t ml = 0;
        for (const OutputChannelState& c : s.outputs)
            if (c.role == OutRole::Master) ml = live(c);
        Json m = usage_counter_json(u && u->has_master ? &u->master : nullptr, ml);
        jadd_bool(m.get(), "configured", master_cfg);
        cJSON_AddItemToObject(r, "master", m.release());
    } else {
        jadd_null(r, "master");
    }
    jadd_bool(r, "restored", u && u->restored);
    return o;
}

Json zones_json(const StatusSnapshot& s, uint64_t now_ms) {
    Json arr = Json::array();
    const Config* cfg = s.config.get();
    if (!cfg) return arr;
    for (const Zone& z : cfg->zones) {
        Json x = Json::object();
        jadd_int(x.get(), "id", z.id);
        jadd_str(x.get(), "name", z.name);
        jadd_str(x.get(), "description", z.description);
        jadd_str(x.get(), "type", to_string(z.type));
        jadd_bool(x.get(), "enabled", z.enabled);
        jadd_str(x.get(), "output", z.output.str());
        jadd_int(x.get(), "default_s", z.default_s);
        jadd_int(x.get(), "max_s", z.max_s);
        auto md = s.manual_duration_s.find(z.id);
        jadd_int(x.get(), "manual_duration_s", md != s.manual_duration_s.end() ? md->second : z.default_s);
        bool active = s.has_current && s.current.zone_id == z.id;
        jadd_bool(x.get(), "active", active && s.phase == Phase::Watering);
        jadd_bool(x.get(), "pending", active && s.phase == Phase::PreOpen);
        jadd_int(x.get(), "remaining_s", active ? remaining_s(s, now_ms) : 0);
        bool queued = false;
        for (const RunItem& it : s.queue) queued = queued || it.zone_id == z.id;
        jadd_bool(x.get(), "queued", queued);
        const char* out_state = "unknown";
        for (const OutputChannelState& c : s.outputs) {
            if (c.ref.driver == z.output.driver && c.ref.channel == z.output.channel) out_state = to_string(c.state);
        }
        jadd_str(x.get(), "output_state", out_state);
        cJSON_AddItemToArray(arr.get(), x.release());
    }
    return arr;
}

Json programs_json(const StatusSnapshot& s) {
    Json arr = Json::array();
    const Config* cfg = s.config.get();
    if (!cfg) return arr;
    for (const Program& p : cfg->programs) {
        Json x = Json::object();
        jadd_int(x.get(), "id", p.id);
        jadd_str(x.get(), "name", p.name);
        jadd_bool(x.get(), "enabled", p.enabled);
        uint32_t total = 0;
        for (const ProgramStep& st : p.steps) total += st.duration_s;
        jadd_int(x.get(), "steps", static_cast<int64_t>(p.steps.size()));
        jadd_int(x.get(), "total_s", total);
        bool running = program_in_progress(s, p.id);
        bool queued = false;
        for (const RunItem& it : s.queue) queued = queued || it.program_id == p.id;
        jadd_bool(x.get(), "running", running);
        jadd_bool(x.get(), "queued", queued && !running);
        int64_t next = 0;
        for (const auto& n : s.next_runs) {
            if (n.first == p.id) next = n.second;
        }
        if (next) jadd_int(x.get(), "next_utc", next);
        else jadd_null(x.get(), "next_utc");
        cJSON_AddItemToArray(arr.get(), x.release());
    }
    return arr;
}

}  // namespace gc
