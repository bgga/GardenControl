// Local signalling: status RGB LED (WS2812) and buzzer (docs/API.md "signals", ADR-030).
// Informational only. The planner is pure logic on the monotonic clock (host-testable); the runner reads the
// engine snapshot and the event log from its own low-priority task/thread and never touches the engine, so a
// signalling fault cannot delay STOP or any output switching.
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

#include "gc/config.hpp"
#include "gc/controller.hpp"
#include "gc/events.hpp"
#include "gc/tz.hpp"

namespace gc {

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
    bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
    bool operator!=(const Rgb& o) const { return !(*this == o); }
};

// What the LED shows, highest priority first: Test > Boot > Stop / Armed / ArmRefused (2 s, the newest) > Fault >
// Watering > Warning > the idle mode (Disarmed, ManualIdle, ServiceIdle, AutoIdle).
// Off = LED disabled in the configuration (a test still lights it).
enum class LedState : uint8_t {
    Off, Boot, Disarmed, ManualIdle, ServiceIdle, AutoIdle, Watering, Warning, Fault, Stop, Armed, ArmRefused, Test
};
enum class Blink : uint8_t { None, Slow, Fast, Breathe };
const char* to_string(LedState s);
const char* to_string(Blink b);

// Full-scale colour of a state (before brightness) and its blink pattern.
Rgb led_base_color(LedState s);
Blink led_blink(LedState s);
// Scales a colour to pct (0..100); any non-zero channel stays >= 1 while pct > 0.
Rgb scale(Rgb c, uint8_t pct);

// Hardware sink: WS2812 + LEDC on the device, a recorder in the simulator and in tests.
class ISignalOutput {
public:
    virtual ~ISignalOutput() = default;
    virtual void set_led(Rgb c) = 0;
    virtual void set_buzzer(uint16_t hz) = 0;  // 0 = silent
};

struct SignalInput {
    bool valid = false;            // false until the engine published a snapshot
    Mode mode = Mode::Disarmed;
    Phase phase = Phase::Idle;
    bool fault = false;            // FAULT mode or any unacknowledged critical alarm (LED)
    bool unacked_critical = false; // an unacknowledged critical alarm exists (buzzer; acknowledging silences it)
    bool warning = false;          // an active, unacknowledged warning alarm
    bool time_valid = false;
    int local_minute = 0;          // minutes after local midnight (meaningful when time_valid)
};

SignalInput signal_input(const StatusSnapshot& s, const PosixTz& tz);
// True when minute lies in [start, end) of a window that may wrap past midnight.
bool in_quiet_window(int minute, uint16_t start_min, uint16_t end_min);

class SignalPlanner {
public:
    static constexpr uint32_t kStopShowMs = 2000;            // red after STOP ALL
    static constexpr uint32_t kArmShowMs = 2000;             // arm button: green (armed) or red (refused), fast blink
    static constexpr uint32_t kFaultRepeatMs = 10 * 60 * 1000;  // until acknowledged
    static constexpr uint32_t kTestStepMs = 600;             // red, green, blue, white
    static constexpr uint32_t kTestMs = 4 * kTestStepMs;
    static constexpr uint8_t kTestMinPct = 20;
    static constexpr uint32_t kToneGapMs = 150;              // between queued patterns
    static constexpr size_t kMaxTones = 16;
    static constexpr uint32_t kBreathePeriodMs = 4000;      // dim -> bright -> dim
    static constexpr uint32_t kBreatheFloorPermille = 200;  // darkest point, share of the configured brightness

    enum class Pattern : uint8_t { Stop, Armed, ArmRefused, Fault, WaterStart, WaterEnd, Test };

    void configure(const SignalsCfg& c) { cfg_ = c; }
    const SignalsCfg& config() const { return cfg_; }
    // Feed the latest controller state; detects edges (new critical alarm, watering start/end) and queues tones.
    void update(uint64_t now, const SignalInput& in);
    void on_stop(uint64_t now);     // STOP ALL accepted (not from the system itself)
    void on_arm_button(uint64_t now, bool armed);  // arm button held: armed (or already armed) / refused
    void start_test(uint64_t now);  // explicit user action: ignores "enabled" flags and quiet hours

    LedState led_state(uint64_t now) const;
    uint8_t led_pct(uint64_t now) const;
    Rgb led(uint64_t now) const;  // what to send to the LED now (blink and brightness applied)
    // Pattern of the current state: led_blink(), or Breathe for calm states when signals.led_breathe is on
    // (never during quiet hours, never for warnings, faults, STOP or the test).
    Blink blink(uint64_t now) const;
    bool buzzer_on(uint64_t now) const;
    bool quiet() const { return quiet_; }
    size_t queued_tones() const { return tones_.size(); }

private:
    struct Tone {
        uint64_t at = 0;
        uint32_t ms = 0;
    };
    void add(Pattern p, uint64_t now);
    void prune(uint64_t now);
    bool may_beep(bool flag) const { return cfg_.buzzer_enabled && flag && !quiet_; }

    SignalsCfg cfg_;
    SignalInput in_;
    bool quiet_ = false;
    LedState flash_ = LedState::Stop;  // shown until flash_until_: Stop, Armed or ArmRefused
    bool have_prev_ = false;
    bool prev_crit_ = false;
    bool prev_busy_ = false;
    bool fault_due_set_ = false;
    uint64_t fault_due_ = 0;
    uint64_t flash_until_ = 0;
    uint64_t test_start_ = 0;
    uint64_t test_until_ = 0;
    std::deque<Tone> tones_;
};

struct SignalStatus {
    LedState state = LedState::Boot;
    Rgb color;                 // full-scale colour of the state (what it means)
    Blink blink = Blink::None;
    uint8_t brightness_pct = 0;
    bool buzzer = false;
    uint16_t tone_hz = 0;
    bool quiet = false;
    uint32_t tests = 0;        // signal tests run since boot
};

// Adds "signals" {led, color, blink, brightness_pct, buzzer, quiet} to a JSON object (GET status).
void add_signal_status(cJSON* parent, const SignalStatus& s, bool simulated);

// Glue shared by the device task and the simulator thread: call step() every ~20 ms from one thread.
class SignalRunner {
public:
    static constexpr uint32_t kPeriodMs = 20;

    SignalRunner(ISignalOutput& out, uint16_t tone_hz) : out_(out), tone_hz_(tone_hz) {}
    void step(uint64_t now, const std::shared_ptr<const StatusSnapshot>& snap, const EventLog& log);
    void request_test() { test_req_.store(true); }  // any thread
    SignalStatus status() const;                    // any thread

private:
    ISignalOutput& out_;
    uint16_t tone_hz_;
    SignalPlanner planner_;
    PosixTz tz_;
    std::string tz_str_;
    bool started_ = false;
    uint32_t last_seq_ = 0;
    bool have_out_ = false;
    Rgb last_led_;
    bool last_bz_ = false;
    uint32_t tests_ = 0;
    std::atomic<bool> test_req_{false};
    mutable std::mutex mu_;
    SignalStatus status_;
};

}  // namespace gc
