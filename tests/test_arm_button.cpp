// Arm button: digital input with the "arm" function (ADR-045). Configuration, controller rules, signals, API rights.
#include <string>

#include "engine_rig.hpp"
#include "gc/config.hpp"
#include "gc/engine.hpp"
#include "gc/signals.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;
using gctest::Rig;

namespace {

constexpr uint32_t kArm = 1u << 3;   // DI4
constexpr uint32_t kStop = 1u << 2;  // DI3

Config arm_config() {
    Config c = gctest::base_config();
    c.inputs[2].function = InputFunction::Stop;
    c.inputs[3].function = InputFunction::Arm;
    return c;
}

struct ButtonRig : Rig {
    explicit ButtonRig(Config c = arm_config(), uint32_t initial = 0) : Rig(true, std::move(c)) { hold(initial, 200); }
    // Feeds the same input levels for ms, in 10 ms engine steps.
    void hold(uint32_t mask, uint32_t ms, bool ok = true) {
        for (uint32_t t = 0; t < ms; t += 10) {
            clock.advance_ms(10);
            ctl->update_inputs(mask, ok, clock.mono_ms(), clock.wall());
            tick();
        }
    }
    void press() { hold(kArm, 1200); }  // 50 ms debounce + 1 s hold
    void release() { hold(0, 200); }
    int refused(const char* err) {
        int n = 0;
        for (const Event& e : log.since(0, 1024))
            n += e.type == EventType::CommandRejected && e.origin == Origin::Input && e.code == err && e.detail == "arm_button";
        return n;
    }
    int armed_by_input() {
        int n = 0;
        for (const Event& e : log.since(0, 1024))
            n += e.type == EventType::ModeChanged && e.origin == Origin::Input && e.code == "auto";
        return n;
    }
};

}  // namespace

TEST("arm button: configuration round trip; an inverted (NC) contact is refused") {
    Config c = arm_config();
    c.signals.beep_arm = false;
    Json j = config_to_json(c);
    Config back;
    Errors errs;
    REQUIRE(config_from_json(j.get(), back, errs));
    CHECK(back.inputs[3].function == InputFunction::Arm);
    CHECK_EQ(std::string(to_string(back.inputs[3].function)), "arm");
    CHECK(!back.signals.beep_arm);

    cJSON_DeleteItemFromObjectCaseSensitive(cJSON_GetObjectItemCaseSensitive(j.get(), "signals"), "beep_arm");
    Config older;
    REQUIRE(config_from_json(j.get(), older, errs));
    CHECK(older.signals.beep_arm);  // missing in older configurations: on

    Inventory inv;
    inv.outputs.push_back({"local", 8, false, false});
    inv.inputs = 8;
    CHECK(validate_config(back, inv, errs));
    back.inputs[3].invert = true;  // a broken wire would read as "pressed"
    CHECK(!validate_config(back, inv, errs));
    REQUIRE(errs.size() == 1);
    CHECK_EQ(errs[0].path + ":" + errs[0].code, std::string("inputs[3].invert:arm_requires_no"));
    back.inputs[3].function = InputFunction::Stop;  // NC stays right for STOP
    errs.clear();
    CHECK(validate_config(back, inv, errs));
}

TEST("arm button: holding it arms the automatic mode once, a short press does nothing") {
    ButtonRig r;
    r.hold(kArm, 500);
    r.release();
    r.hold(kArm, 500);  // two short presses do not add up
    r.release();
    CHECK(r.ctl->mode() == Mode::Disarmed);

    r.hold(kArm, 1000);  // debounced 50 ms after the press: 950 ms held so far
    CHECK(r.ctl->mode() == Mode::Disarmed);
    r.hold(kArm, 100);
    CHECK(r.ctl->mode() == Mode::Auto);
    CHECK_EQ(r.phys(), 0u);  // arming switches nothing on
    r.hold(kArm, 5000);
    CHECK_EQ(r.armed_by_input(), 1);

    r.release();
    r.press();  // already armed: confirmed, nothing changes
    CHECK(r.ctl->mode() == Mode::Auto);
    CHECK_EQ(r.armed_by_input(), 1);
    CHECK_EQ(r.count_events(EventType::Info, "arm_button"), 1);
}

TEST("arm button: from manual to automatic without stopping the watering; refused while service is busy") {
    ButtonRig r;
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    REQUIRE(r.start_zone(1, 120).err == Err::Ok);
    REQUIRE(r.on(1));
    r.press();
    CHECK(r.ctl->mode() == Mode::Auto);
    CHECK(r.on(1));
    r.hold(kStop, 200);
    REQUIRE(r.ctl->mode() == Mode::Disarmed);
    r.release();

    REQUIRE(r.arm(Mode::Service).err == Err::Ok);
    REQUIRE(r.start_zone(1, 30).err == Err::Ok);
    r.press();
    CHECK(r.ctl->mode() == Mode::Service);
    CHECK_EQ(r.refused("busy"), 1);
}

TEST("arm button: STOP wins, also over a press in progress") {
    ButtonRig r;
    r.hold(kArm | kStop, 1500);  // both held
    CHECK(r.ctl->mode() == Mode::Disarmed);
    r.hold(kArm, 3000);  // STOP released, arm still held: no arming without a new press
    CHECK(r.ctl->mode() == Mode::Disarmed);
    CHECK_EQ(r.armed_by_input(), 0);
    r.release();

    r.hold(kStop, 200);
    r.hold(kStop | kArm, 1500);  // STOP held before the press
    CHECK(r.ctl->mode() == Mode::Disarmed);
    CHECK_EQ(r.refused("stop_input_active"), 1);
    r.release();

    r.hold(kArm, 600);  // STOP from the panel while the button is held
    r.ctl->stop_all(Origin::Web, "stop", r.clock.mono_ms(), r.clock.wall());
    r.hold(kArm, 3000);
    CHECK(r.ctl->mode() == Mode::Disarmed);
    r.release();
    r.press();
    CHECK(r.ctl->mode() == Mode::Auto);
    r.hold(kArm | kStop, 200);  // STOP works while the arm button is still held
    CHECK(r.ctl->mode() == Mode::Disarmed);
}

TEST("arm button: a stuck button, a read error or a new assignment never arms") {
    {
        ButtonRig r(arm_config(), kArm);  // held (or shorted) since power-on
        r.hold(kArm, 5000);
        CHECK(r.ctl->mode() == Mode::Disarmed);
        r.release();
        r.press();
        CHECK(r.ctl->mode() == Mode::Auto);
    }
    {
        Config c = arm_config();
        c.inputs[2].function = InputFunction::None;  // an unreadable STOP input would refuse arming anyway
        ButtonRig r(c);
        r.hold(kArm, 500);
        r.hold(0, 10, false);  // read error in the middle of the press
        r.hold(kArm, 5000);
        CHECK(r.ctl->mode() == Mode::Disarmed);
    }
    {
        Config c = arm_config();
        c.inputs[3].function = InputFunction::None;
        ButtonRig r(c, kArm);
        auto next = std::make_shared<Config>(r.ctl->config());
        next->inputs[3].function = InputFunction::Arm;
        next->revision = r.ctl->config().revision + 1;
        Command ac;
        ac.type = CmdType::ApplyConfig;
        ac.config = next;
        ac.expected_revision = r.ctl->config().revision;
        REQUIRE(r.cmd(ac).err == Err::Ok);
        r.hold(kArm, 5000);
        CHECK(r.ctl->mode() == Mode::Disarmed);
    }
    {
        Config c = arm_config();
        c.inputs[3].enabled = false;
        ButtonRig r(c);
        r.press();
        CHECK(r.ctl->mode() == Mode::Disarmed);
    }
}

TEST("arm button: the checks of a panel arm apply (fault, maintenance)") {
    ButtonRig r;
    Command m;
    m.type = CmdType::SetMaintenance;
    m.on = true;
    REQUIRE(r.cmd(m).err == Err::Ok);
    r.press();
    CHECK(r.ctl->mode() == Mode::Disarmed);
    CHECK_EQ(r.refused("maintenance"), 1);
    m.on = false;
    REQUIRE(r.cmd(m).err == Err::Ok);
    r.release();

    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    REQUIRE(r.start_zone(1, 60).err == Err::Ok);
    r.local.fail_writes(true);
    r.local.fail_reads(true);
    r.hold(0, 10000);
    REQUIRE(r.ctl->mode() == Mode::Fault);
    r.press();
    CHECK(r.ctl->mode() == Mode::Fault);  // the button neither acknowledges alarms nor leaves FAULT
    CHECK_EQ(r.refused("fault"), 1);
}

TEST("arm button: LED and buzzer confirm or refuse, also during quiet hours") {
    FakeClock clock;
    clock.set_wall(gctest::kMonday0500Local);  // 05:00: quiet hours by default
    FakeOutputDriver d{"local", 8, false};
    FakeInputDriver di{8};
    SafeOutputs so{{&d}};
    EventLog log;
    Engine e(clock, so, &di, log, 8);
    e.boot(std::make_shared<Config>(arm_config()));
    struct Out : ISignalOutput {
        bool on = false;
        int beeps = 0;
        void set_led(Rgb) override {}
        void set_buzzer(uint16_t hz) override {
            if (hz && !on) ++beeps;
            on = hz != 0;
        }
    } out;
    SignalRunner run(out, 4000);
    auto go = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 10) {
            clock.advance_ms(10);
            e.step(0);
            run.step(clock.mono_ms(), e.snapshot(), log);
        }
    };
    auto led = [&] { return std::string(to_string(run.status().state)); };
    go(200);
    CHECK_EQ(led(), std::string("disarmed"));
    di.set(4, true);
    go(1200);
    CHECK(run.status().quiet);
    CHECK_EQ(led(), std::string("armed"));
    CHECK(run.status().blink == Blink::Fast);
    go(SignalPlanner::kArmShowMs);
    CHECK_EQ(led(), std::string("auto_idle"));
    CHECK_EQ(out.beeps, 2);  // short, long
    di.set(4, false);
    go(200);
    di.set(4, true);  // already armed: the same confirmation
    go(1200);
    CHECK_EQ(led(), std::string("armed"));
    go(1000);
    CHECK_EQ(out.beeps, 4);

    di.set(4, false);
    di.set(3, true);  // STOP pressed and held
    go(200);
    CHECK_EQ(led(), std::string("stop"));
    go(3000);
    CHECK_EQ(out.beeps, 5);
    CHECK_EQ(led(), std::string("disarmed"));
    di.set(4, true);
    go(1200);
    CHECK_EQ(led(), std::string("arm_refused"));
    go(3000);
    CHECK_EQ(out.beeps, 7);  // long, long
    CHECK_EQ(led(), std::string("disarmed"));

    di.set(3, false);
    di.set(4, false);
    go(200);
    e.bus().request_stop(Origin::Web, clock.mono_ms());  // arming from the panel does not use this signal
    go(3000);
    const int before = out.beeps;
    Command c;
    c.type = CmdType::SetMode;
    c.mode = Mode::Auto;
    c.origin = Origin::Web;
    REQUIRE(e.bus().post(c));
    go(100);
    CHECK_EQ(led(), std::string("auto_idle"));
    CHECK_EQ(out.beeps, before);
}

TEST("arm button: beep_arm and buzzer_enabled switch the sound off, the LED still confirms") {
    for (int i = 0; i < 2; ++i) {
        SignalsCfg cfg;
        if (i) cfg.buzzer_enabled = false;
        else cfg.beep_arm = false;
        SignalPlanner p;
        p.configure(cfg);
        SignalInput in;
        in.valid = true;
        p.update(0, in);
        p.on_arm_button(10, true);
        CHECK_EQ(p.queued_tones(), 0u);
        CHECK(p.led_state(10) == LedState::Armed);
        p.on_stop(20);  // the newest signal shows
        CHECK(p.led_state(20) == LedState::Stop);
    }
}
