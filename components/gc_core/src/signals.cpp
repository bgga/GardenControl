#include "gc/signals.hpp"

#include <algorithm>
#include <cstdio>

#include "gc/json.hpp"

namespace gc {

const char* to_string(LedState s) {
    switch (s) {
        case LedState::Off: return "off";
        case LedState::Boot: return "boot";
        case LedState::Disarmed: return "disarmed";
        case LedState::ManualIdle: return "manual_idle";
        case LedState::ServiceIdle: return "service_idle";
        case LedState::AutoIdle: return "auto_idle";
        case LedState::Watering: return "watering";
        case LedState::Warning: return "warning";
        case LedState::Fault: return "fault";
        case LedState::Stop: return "stop";
        case LedState::Armed: return "armed";
        case LedState::ArmRefused: return "arm_refused";
        case LedState::Test: return "test";
    }
    return "off";
}

const char* to_string(Blink b) {
    switch (b) {
        case Blink::None: return "none";
        case Blink::Slow: return "slow";
        case Blink::Fast: return "fast";
        case Blink::Breathe: return "breathe";
    }
    return "none";
}

// One hue per mode, 60 degrees apart, so they can be told apart without the panel; red always means "look here".
Rgb led_base_color(LedState s) {
    switch (s) {
        case LedState::Off: return {0, 0, 0};
        case LedState::Boot: return {255, 255, 255};
        case LedState::Disarmed: return {255, 170, 0};     // yellow
        case LedState::ManualIdle: return {255, 0, 255};   // magenta
        case LedState::ServiceIdle: return {0, 255, 255};  // cyan
        case LedState::AutoIdle:  // green: automatic, idle
        case LedState::Armed:     // green, fast blink (led_blink)
            return {0, 255, 0};
        case LedState::Watering: return {0, 0, 255};     // blue: water flowing (valve sequence active)
        case LedState::Warning:  // red, slow blink (led_blink)
        case LedState::Fault:    // red, fast blink
        case LedState::ArmRefused:  // red, fast blink
        case LedState::Stop:     // red, steady
            return {255, 0, 0};
        case LedState::Test: return {255, 255, 255};     // the test cycles R, G, B, W
    }
    return {0, 0, 0};
}

Blink led_blink(LedState s) {
    if (s == LedState::Fault || s == LedState::Armed || s == LedState::ArmRefused) return Blink::Fast;
    if (s == LedState::Warning) return Blink::Slow;
    return Blink::None;
}

Rgb scale(Rgb c, uint8_t pct) {
    if (pct > 100) pct = 100;
    auto f = [pct](uint8_t v) -> uint8_t {
        if (v == 0 || pct == 0) return 0;
        unsigned x = (static_cast<unsigned>(v) * pct + 50) / 100;
        return static_cast<uint8_t>(x == 0 ? 1 : x);
    };
    return {f(c.r), f(c.g), f(c.b)};
}

bool in_quiet_window(int minute, uint16_t start_min, uint16_t end_min) {
    if (start_min == end_min) return false;
    if (start_min < end_min) return minute >= start_min && minute < end_min;
    return minute >= start_min || minute < end_min;  // wraps past midnight
}

SignalInput signal_input(const StatusSnapshot& s, const PosixTz& tz) {
    SignalInput in;
    in.valid = true;
    in.mode = s.mode;
    in.phase = s.phase;
    for (const Alarm& a : s.alarms) {
        if (a.acked) continue;
        if (a.severity == Severity::Critical) in.unacked_critical = true;
        else if (a.severity == Severity::Warning && a.active) in.warning = true;
    }
    in.fault = s.mode == Mode::Fault || in.unacked_critical;
    in.time_valid = s.wall.valid;
    if (s.wall.valid) {
        CivilTime lt = to_local(tz, s.wall.utc);
        in.local_minute = lt.hour * 60 + lt.minute;
    }
    return in;
}

// ---- planner -------------------------------------------------------------------------------------------------

void SignalPlanner::update(uint64_t now, const SignalInput& in) {
    in_ = in;
    quiet_ = cfg_.quiet_enabled && in.time_valid && in_quiet_window(in.local_minute, cfg_.quiet_start_min, cfg_.quiet_end_min);
    if (in.valid) {
        const bool crit = in.unacked_critical;
        const bool busy = in.phase != Phase::Idle;
        if (crit && !(have_prev_ && prev_crit_)) {
            fault_due_ = now;  // new critical alarm (or booted with one): beep now
            fault_due_set_ = true;
        }
        if (!crit) fault_due_set_ = false;  // acknowledged or gone: silence the repeats
        if (fault_due_set_ && now >= fault_due_) {
            if (may_beep(cfg_.beep_fault)) add(Pattern::Fault, now);
            fault_due_ = now + kFaultRepeatMs;  // muted repeats keep their rhythm
        }
        if (have_prev_ && busy != prev_busy_ && may_beep(cfg_.beep_watering))
            add(busy ? Pattern::WaterStart : Pattern::WaterEnd, now);
        prev_crit_ = crit;
        prev_busy_ = busy;
        have_prev_ = true;
    }
    prune(now);
}

void SignalPlanner::on_stop(uint64_t now) {
    flash_ = LedState::Stop;
    flash_until_ = now + kStopShowMs;
    if (cfg_.buzzer_enabled && cfg_.beep_stop) add(Pattern::Stop, now);  // also during quiet hours
}

void SignalPlanner::on_arm_button(uint64_t now, bool armed) {
    flash_ = armed ? LedState::Armed : LedState::ArmRefused;
    flash_until_ = now + kArmShowMs;
    if (cfg_.buzzer_enabled && cfg_.beep_arm) add(armed ? Pattern::Armed : Pattern::ArmRefused, now);  // also at night
}

void SignalPlanner::start_test(uint64_t now) {
    test_start_ = now;
    test_until_ = now + kTestMs;
    add(Pattern::Test, now);
}

void SignalPlanner::add(Pattern p, uint64_t now) {
    // {on, off, on, off, ...} in ms
    static const uint32_t kStop[] = {400};
    static const uint32_t kArmed[] = {100, 100, 400};    // short, long
    static const uint32_t kRefused[] = {400, 200, 400};  // long, long
    static const uint32_t kFault[] = {150, 120, 150, 120, 150};
    static const uint32_t kStart[] = {80, 100, 80};
    static const uint32_t kEnd[] = {80};
    static const uint32_t kTest[] = {200};
    const uint32_t* seq = kStop;
    size_t n = 1;
    switch (p) {
        case Pattern::Stop: seq = kStop; n = 1; break;
        case Pattern::Armed: seq = kArmed; n = 3; break;
        case Pattern::ArmRefused: seq = kRefused; n = 3; break;
        case Pattern::Fault: seq = kFault; n = 5; break;
        case Pattern::WaterStart: seq = kStart; n = 3; break;
        case Pattern::WaterEnd: seq = kEnd; n = 1; break;
        case Pattern::Test: seq = kTest; n = 1; break;
    }
    uint64_t t = now;
    if (!tones_.empty()) t = std::max(t, tones_.back().at + tones_.back().ms + kToneGapMs);
    for (size_t i = 0; i < n; i += 2) {
        if (tones_.size() >= kMaxTones) return;  // bounded: drop the rest rather than grow
        tones_.push_back({t, seq[i]});
        t += seq[i] + (i + 1 < n ? seq[i + 1] : 0);
    }
}

void SignalPlanner::prune(uint64_t now) {
    while (!tones_.empty() && tones_.front().at + tones_.front().ms <= now) tones_.pop_front();
}

bool SignalPlanner::buzzer_on(uint64_t now) const {
    for (const Tone& t : tones_)
        if (now >= t.at && now < t.at + t.ms) return true;
    return false;
}

LedState SignalPlanner::led_state(uint64_t now) const {
    if (now < test_until_) return LedState::Test;
    if (!in_.valid) return cfg_.led_enabled ? LedState::Boot : LedState::Off;
    if (!cfg_.led_enabled) return LedState::Off;
    if (now < flash_until_) return flash_;
    if (in_.fault) return LedState::Fault;
    if (in_.phase != Phase::Idle) return LedState::Watering;
    if (in_.warning) return LedState::Warning;
    switch (in_.mode) {
        case Mode::Auto: return LedState::AutoIdle;
        case Mode::Manual: return LedState::ManualIdle;
        case Mode::Service: return LedState::ServiceIdle;
        case Mode::Disarmed:
        case Mode::Fault: break;  // FAULT is shown above (in_.fault)
    }
    return LedState::Disarmed;
}

uint8_t SignalPlanner::led_pct(uint64_t now) const {
    LedState s = led_state(now);
    if (s == LedState::Off) return 0;
    if (s == LedState::Test) return std::max<uint8_t>(cfg_.led_brightness_pct, kTestMinPct);
    return quiet_ ? cfg_.led_night_pct : cfg_.led_brightness_pct;
}

Blink SignalPlanner::blink(uint64_t now) const {
    LedState s = led_state(now);
    Blink b = led_blink(s);
    const bool calm = s == LedState::Disarmed || s == LedState::ManualIdle || s == LedState::ServiceIdle ||
                      s == LedState::AutoIdle || s == LedState::Watering;
    if (calm && cfg_.led_breathe && !quiet_) return Blink::Breathe;
    return b;
}

// Brightness share (permille) of a breathing LED: smoothstep between the floor and full, symmetric over the period.
static uint32_t breathe_permille(uint64_t now) {
    constexpr uint32_t half = SignalPlanner::kBreathePeriodMs / 2;
    uint32_t ph = static_cast<uint32_t>(now % SignalPlanner::kBreathePeriodMs);
    uint32_t x = ph < half ? ph : SignalPlanner::kBreathePeriodMs - ph;  // 0..half
    uint64_t f = static_cast<uint64_t>(x) * 1000 / half;                 // 0..1000
    uint64_t smooth = f * f * (3000 - 2 * f) / 1000000;                  // smoothstep, 0..1000
    constexpr uint32_t floor = SignalPlanner::kBreatheFloorPermille;
    return floor + static_cast<uint32_t>(smooth * (1000 - floor) / 1000);
}

Rgb SignalPlanner::led(uint64_t now) const {
    LedState s = led_state(now);
    Rgb c = led_base_color(s);
    if (s == LedState::Test) {
        static const Rgb kSeq[] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
        c = kSeq[std::min<uint64_t>((now - test_start_) / kTestStepMs, 3)];
    }
    switch (blink(now)) {
        case Blink::Fast:
            if (now % 500 >= 250) return {};
            break;
        case Blink::Slow:
            if (now % 2000 >= 1000) return {};
            break;
        case Blink::Breathe: {
            // Per-channel scaling (not whole percent steps) keeps the ramp smooth at low configured brightness.
            const uint32_t k = static_cast<uint32_t>(led_pct(now)) * breathe_permille(now);  // 0..100000
            auto f = [k](uint8_t v) -> uint8_t {
                if (v == 0 || k == 0) return 0;
                uint32_t x = (static_cast<uint32_t>(v) * k + 50000) / 100000;
                return static_cast<uint8_t>(x == 0 ? 1 : x);
            };
            return {f(c.r), f(c.g), f(c.b)};
        }
        case Blink::None: break;
    }
    return scale(c, led_pct(now));
}

// ---- runner ----------------------------------------------------------------------------------------------------

// Result of an arm button press (Controller::arm_button_step): true / false in `armed`, or not such an event.
static bool arm_button_result(const Event& e, bool& armed) {
    if (e.origin != Origin::Input) return false;
    armed = e.type != EventType::CommandRejected;
    return (e.type == EventType::ModeChanged && e.code == to_string(Mode::Auto)) ||
           (e.type == EventType::Info && e.code == "arm_button") ||
           (e.type == EventType::CommandRejected && e.detail == "arm_button");
}

void SignalRunner::step(uint64_t now, const std::shared_ptr<const StatusSnapshot>& snap, const EventLog& log) {
    if (!started_) {
        last_seq_ = log.last_seq();  // react to new events only, not to the history replayed at boot
        started_ = true;
    }
    if (snap && snap->config) {
        planner_.configure(snap->config->signals);
        if (snap->config->time.tz_posix != tz_str_) {
            tz_str_ = snap->config->time.tz_posix;
            if (!parse_posix_tz(tz_str_, tz_)) tz_ = PosixTz{};
        }
    }
    constexpr size_t kBatch = 16;
    for (;;) {
        std::vector<Event> ev = log.since(last_seq_, kBatch);
        for (const Event& e : ev) {
            last_seq_ = e.seq;
            bool armed = false;
            if (e.type == EventType::StopAll && e.origin != Origin::System) planner_.on_stop(now);
            else if (arm_button_result(e, armed)) planner_.on_arm_button(now, armed);
        }
        if (ev.size() < kBatch) break;
    }
    if (test_req_.exchange(false)) {
        planner_.start_test(now);
        ++tests_;
    }
    planner_.update(now, snap ? signal_input(*snap, tz_) : SignalInput{});

    Rgb c = planner_.led(now);
    bool bz = planner_.buzzer_on(now);
    if (!have_out_ || c != last_led_) out_.set_led(c);
    if (!have_out_ || bz != last_bz_) out_.set_buzzer(bz ? tone_hz_ : 0);
    have_out_ = true;
    last_led_ = c;
    last_bz_ = bz;

    LedState s = planner_.led_state(now);
    std::lock_guard<std::mutex> lk(mu_);
    status_.state = s;
    status_.color = led_base_color(s);
    status_.blink = planner_.blink(now);
    status_.brightness_pct = planner_.led_pct(now);
    status_.buzzer = bz;
    status_.tone_hz = tone_hz_;
    status_.quiet = planner_.quiet();
    status_.tests = tests_;
}

SignalStatus SignalRunner::status() const {
    std::lock_guard<std::mutex> lk(mu_);
    return status_;
}

void add_signal_status(cJSON* parent, const SignalStatus& s, bool simulated) {
    cJSON* o = cJSON_AddObjectToObject(parent, "signals");
    char hex[8];
    std::snprintf(hex, sizeof hex, "#%02x%02x%02x", s.color.r, s.color.g, s.color.b);
    jadd_str(o, "led", to_string(s.state));
    jadd_str(o, "color", hex);
    jadd_str(o, "blink", to_string(s.blink));
    jadd_int(o, "brightness_pct", s.brightness_pct);
    jadd_bool(o, "buzzer", s.buzzer);
    jadd_bool(o, "quiet", s.quiet);
    jadd_bool(o, "simulated", simulated);
}

}  // namespace gc
