#include "gc/safe_outputs.hpp"

#include <algorithm>

namespace gc {

SafeOutputs::SafeOutputs(std::vector<IOutputDriver*> drivers) : drivers_(std::move(drivers)) {
    for (IOutputDriver* d : drivers_) reset_seen_.push_back(d->reset_count());
    readback_ok_.assign(drivers_.size(), true);
    for (IOutputDriver* d : drivers_) {
        for (uint8_t c = 1; c <= d->channel_count(); ++c) {
            if (ch_.size() >= static_cast<size_t>(kMaxOutputs)) break;
            OutputChannelState s;
            s.ref.driver = d->id();
            s.ref.channel = c;
            s.simulated = d->simulated();
            ch_.push_back(s);
        }
    }
}

Inventory SafeOutputs::inventory(uint8_t input_count) const {
    Inventory inv;
    size_t total = 0;
    for (IOutputDriver* d : drivers_) {
        OutputDriverInfo i;
        i.id = d->id();
        uint8_t n = d->channel_count();
        if (total + n > static_cast<size_t>(kMaxOutputs)) n = static_cast<uint8_t>(kMaxOutputs - total);
        i.channels = n;
        i.simulated = d->simulated();
        i.remote = d->remote();
        total += n;
        inv.outputs.push_back(i);
    }
    inv.inputs = input_count;
    return inv;
}

IOutputDriver* SafeOutputs::driver(const std::string& id) const {
    for (IOutputDriver* d : drivers_)
        if (id == d->id()) return d;
    return nullptr;
}

OutputChannelState* SafeOutputs::find(const OutputRef& ref) {
    for (auto& c : ch_)
        if (c.ref == ref) return &c;
    return nullptr;
}

const OutputChannelState* SafeOutputs::find(const OutputRef& ref) const {
    for (const auto& c : ch_)
        if (c.ref == ref) return &c;
    return nullptr;
}

void SafeOutputs::configure(const Config& cfg) {
    for (auto& c : ch_) {
        c.role = OutRole::Unassigned;
        c.zone_id = 0;
        c.max_on_ms = 0;
    }
    for (const auto& z : cfg.zones) {
        if (OutputChannelState* c = find(z.output)) {
            c->role = OutRole::Zone;
            c->zone_id = z.id;
            c->max_on_ms = z.max_s * 1000u + kOnMarginMs;
        }
    }
    if (cfg.master.enabled) {
        if (OutputChannelState* c = find(cfg.master.output)) {
            c->role = OutRole::Master;
            c->max_on_ms = (cfg.limits.cycle_max_s + cfg.master.lead_s + cfg.master.lag_s) * 1000u + kOnMarginMs;
        }
    }
    master_idle_max_ms_ =
        std::max({cfg.master.lead_s, cfg.master.lag_s, cfg.limits.gap_s}) * 1000u + kMasterIdleMaxMs;
    master_idle_since_ms_ = 0;
}

// After OFF writes: a channel whose readback still shows ON is not off (write ACKed without switching,
// stuck register). Unreadable drivers keep the write result; readback failures are handled by
// verify_readback(). Returns false when any channel of `d` (or only `channel`) is still on.
void SafeOutputs::set_state(OutputChannelState& c, OutState s, uint64_t now_ms) {
    const OutState old = c.state;
    c.state = s;
    if (!observer_ || old == s) return;
    if (s == OutState::On) observer_->switched_on(c, now_ms);
    else if (old == OutState::On) observer_->switched_off(c, now_ms > c.on_since_ms ? now_ms - c.on_since_ms : 0, now_ms);
}

bool SafeOutputs::confirm_off(IOutputDriver* d, uint8_t channel, uint64_t now_ms) {
    uint32_t mask = 0;
    if (d->read_back(mask) != HalStatus::Ok) return true;
    bool ok = true;
    for (auto& c : ch_) {
        if (c.ref.driver != d->id() || c.state != OutState::Off) continue;
        if (channel && c.ref.channel != channel) continue;
        if ((mask >> (c.ref.channel - 1)) & 1u) {
            set_state(c, OutState::Unknown, now_ms);
            ok = false;
        }
    }
    return ok;
}

bool SafeOutputs::all_off(uint64_t now_ms) {
    bool ok = true;
    for (IOutputDriver* d : drivers_) {
        HalStatus st = d->all_off();
        bool any_written = false;
        for (auto& c : ch_) {
            if (c.ref.driver != d->id()) continue;
            if (st == HalStatus::Ok) {
                set_state(c, OutState::Off, now_ms);
                any_written = true;
                continue;
            }
            // Bulk write failed: try channel by channel; failures remain UNKNOWN. A timeout means the device
            // is unreachable - per-channel retries would only multiply the blocking time (e.g. Modbus).
            if (st != HalStatus::Timeout && d->set(c.ref.channel, false) == HalStatus::Ok) {
                set_state(c, OutState::Off, now_ms);
                any_written = true;
            } else {
                set_state(c, OutState::Unknown, now_ms);
                ok = false;
            }
        }
        if (any_written && !confirm_off(d, 0, now_ms)) ok = false;
    }
    master_idle_since_ms_ = 0;
    return ok;
}

Err SafeOutputs::turn_on(const OutputRef& ref, bool armed, uint64_t now_ms) {
    if (!armed) return Err::Disarmed;
    OutputChannelState* c = find(ref);
    IOutputDriver* d = driver(ref.driver);
    if (!c || !d) return Err::OutputUnavailable;
    if (c->role == OutRole::Unassigned) return Err::NotAllowed;
    if (c->state == OutState::Unknown) return Err::OutputUnknown;
    if (c->state == OutState::On) return Err::Ok;  // idempotent: never resets on_since
    if (pending()) return Err::Busy;                // previous switching not confirmed yet
    for (const auto& o : ch_) {
        if (&o == c) continue;
        if (o.state == OutState::Unknown) return Err::OutputUnknown;
        if (o.state == OutState::On && o.role != OutRole::Master && c->role == OutRole::Zone) return Err::Busy;
        if (o.state == OutState::On && o.role == OutRole::Unassigned) return Err::Busy;
    }
    HalStatus st = d->set(ref.channel, true);
    if (st == HalStatus::Ok) {
        c->on_since_ms = now_ms;
        set_state(*c, OutState::On, now_ms);
        return Err::Ok;
    }
    // Write failed: the latch may or may not have changed. Try to force it off.
    set_state(*c, d->set(ref.channel, false) == HalStatus::Ok ? OutState::Off : OutState::Unknown, now_ms);
    return Err::HalError;
}

Err SafeOutputs::turn_off(const OutputRef& ref, uint64_t now_ms) {
    OutputChannelState* c = find(ref);
    IOutputDriver* d = driver(ref.driver);
    if (!c || !d) return Err::OutputUnavailable;
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (d->set(ref.channel, false) == HalStatus::Ok) {
            set_state(*c, OutState::Off, now_ms);
            if (confirm_off(d, ref.channel, now_ms)) return Err::Ok;
        }
    }
    set_state(*c, OutState::Unknown, now_ms);
    return Err::HalError;
}

void SafeOutputs::supervise(uint64_t now_ms, std::vector<SupervisorViolation>& out) {
    bool zone_on = false, master_on = false;
    for (const auto& c : ch_) {
        if (c.state == OutState::On && c.role == OutRole::Zone) zone_on = true;
        if (c.state == OutState::On && c.role == OutRole::Master) master_on = true;
    }
    // The idle timer runs only while the master is on without a zone; any other state restarts it
    // (a stale value from the previous cycle must not fault the next one).
    if (!master_on || zone_on) master_idle_since_ms_ = 0;
    for (auto& c : ch_) {
        if (c.state != OutState::On) continue;
        const char* code = nullptr;
        if (c.role == OutRole::Unassigned || c.max_on_ms == 0) {
            code = "unassigned_on";
        } else if (now_ms - c.on_since_ms > c.max_on_ms) {
            code = "on_too_long";
        } else if (c.role == OutRole::Master && !zone_on) {
            if (master_idle_since_ms_ == 0) master_idle_since_ms_ = now_ms;
            if (now_ms - master_idle_since_ms_ > master_idle_max_ms_) code = "master_without_zone";
        }
        if (c.role == OutRole::Master && zone_on) master_idle_since_ms_ = 0;
        if (code) {
            bool ok = turn_off(c.ref, now_ms) == Err::Ok;
            out.push_back({c.ref, code, ok});
        }
    }
}

void SafeOutputs::verify_readback(uint64_t now_ms, std::vector<SupervisorViolation>& out) {
    for (size_t di = 0; di < drivers_.size(); ++di) {
        IOutputDriver* d = drivers_[di];
        uint32_t mask = 0;
        HalStatus st = d->read_back(mask);
        readback_ok_[di] = st == HalStatus::Ok;
        uint32_t resets = d->reset_count();
        if (resets != reset_seen_[di]) {
            // The hardware lost its state (supply glitch): outputs are OFF now. Any channel we
            // believed ON is caught below as a mismatch; report the reset itself in any case.
            reset_seen_[di] = resets;
            OutputRef r;
            r.driver = d->id();
            out.push_back({r, "driver_reset", true});
        }
        if (st != HalStatus::Ok) {
            OutputRef r;
            r.driver = d->id();
            out.push_back({r, "readback_failed", false});
            continue;
        }
        for (auto& c : ch_) {
            if (c.ref.driver != d->id() || c.state == OutState::Unknown) continue;
            bool latched_on = (mask >> (c.ref.channel - 1)) & 1u;
            bool commanded_on = c.state == OutState::On;
            if (latched_on != commanded_on) {
                set_state(c, OutState::Unknown, now_ms);
                bool ok = turn_off(c.ref, now_ms) == Err::Ok;
                out.push_back({c.ref, "readback_mismatch", ok});
            }
        }
    }
}

bool SafeOutputs::output_healthy(const OutputRef& ref) const {
    for (size_t i = 0; i < drivers_.size(); ++i)
        if (ref.driver == drivers_[i]->id()) return readback_ok_[i];
    return false;
}

OutState SafeOutputs::state(const OutputRef& ref) const {
    const OutputChannelState* c = find(ref);
    return c ? c->state : OutState::Unknown;
}

bool SafeOutputs::pending() const {
    return std::any_of(drivers_.begin(), drivers_.end(), [](IOutputDriver* d) { return d->pending(); });
}

bool SafeOutputs::all_confirmed_off() const {
    return !pending() &&
           std::all_of(ch_.begin(), ch_.end(), [](const OutputChannelState& c) { return c.state == OutState::Off; });
}

bool SafeOutputs::any_unknown() const {
    return std::any_of(ch_.begin(), ch_.end(), [](const OutputChannelState& c) { return c.state == OutState::Unknown; });
}

bool SafeOutputs::any_zone_on() const {
    return std::any_of(ch_.begin(), ch_.end(),
                       [](const OutputChannelState& c) { return c.state == OutState::On && c.role == OutRole::Zone; });
}

}  // namespace gc
