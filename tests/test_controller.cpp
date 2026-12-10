#include "rig.hpp"
#include "testing.hpp"

using namespace gc;
using gctest::Rig;

TEST("boot: all outputs off and disarmed, even if expander latch was left on") {
    Rig r;
    r.local.corrupt_register(3, true);  // expander kept state across MCU reset
    r.boot();
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->mode() == Mode::Disarmed);
    CHECK_EQ(r.count_events(EventType::Boot), 2);
}

TEST("boot: restart during active watering does not resume and stays disarmed") {
    Rig r;
    REQUIRE(r.arm().err == Err::Ok);
    REQUIRE(r.start_zone(1, 120).err == Err::Ok);
    r.run_ms(10000);
    CHECK(r.on(1));
    BootInfo bi;
    bi.reset_reason = "task_wdt";
    bi.reset_abnormal = true;
    r.boot(bi);  // simulated watchdog reset; driver latch keeps state
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->mode() == Mode::Disarmed);
    r.run_ms(200000);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->alarms().has("reset_abnormal"));
    CHECK(!r.ctl->alarms().blocking());  // warning only, arming still possible
}

TEST("boot: invalid stored config falls back to inert defaults") {
    gc::Config bad = gctest::base_config();
    bad.zones[1].output = bad.zones[0].output;
    Rig r(true, bad);
    CHECK(r.ctl->config().zones.empty());
    CHECK(r.ctl->alarms().has("config_invalid"));
    REQUIRE(r.arm().err == Err::Ok);
    CHECK(r.start_zone(1, 10).err == Err::NotFound);
}

TEST("manual: rejected while disarmed, runs for exact duration when armed") {
    Rig r;
    CHECK(r.start_zone(1, 30).err == Err::Disarmed);
    CHECK_EQ(r.phys(), 0u);
    REQUIRE(r.arm().err == Err::Ok);
    REQUIRE(r.start_zone(1, 30).err == Err::Ok);
    CHECK(r.on(1));
    r.run_ms(29900);
    CHECK(r.on(1));
    r.run_ms(200);
    CHECK(!r.on(1));
    CHECK_EQ(r.count_events(EventType::ZoneStopped, "completed"), 1);
    CHECK(r.ctl->phase() == Phase::Idle);
}

TEST("manual: invalid durations, unknown and disabled zones") {
    gc::Config c = gctest::base_config();
    c.zones[2].enabled = false;
    Rig r(true, c);
    r.arm();
    CHECK(r.start_zone(1, 301).err == Err::InvalidDuration);  // > zone max 300
    CHECK(r.start_zone(1, 0xFFFFFFFF).err == Err::InvalidDuration);
    CHECK(r.start_zone(42, 10).err == Err::NotFound);
    CHECK(r.start_zone(3, 10).err == Err::ZoneDisabled);
    CHECK_EQ(r.phys(), 0u);
    // duration 0 = zone default (60 s)
    REQUIRE(r.start_zone(1, 0).err == Err::Ok);
    r.run_ms(59900);
    CHECK(r.on(1));
    r.run_ms(200);
    CHECK(!r.on(1));
}

TEST("manual: repeated start never extends the deadline") {
    Rig r;
    r.arm();
    REQUIRE(r.start_zone(1, 60).err == Err::Ok);
    r.run_ms(30000);
    CHECK(r.start_zone(1, 300).err == Err::AlreadyActive);
    r.run_ms(30100);
    CHECK(!r.on(1));
}

TEST("manual: duplicate request id replays result without new action") {
    Rig r;
    r.arm();
    CommandResult a = r.start_zone(1, 60, "req-1");
    REQUIRE(a.err == Err::Ok);
    CommandResult b = r.start_zone(1, 60, "req-1");
    CHECK(b.duplicate);
    CHECK(b.err == Err::Ok);
    CHECK_EQ(b.value, a.value);
    r.run_ms(60100);
    CHECK(!r.on(1));
    CHECK_EQ(r.count_events(EventType::ZoneStarted), 1);
}

TEST("manual: stop zone mid-run") {
    Rig r;
    r.arm();
    r.start_zone(2, 120);
    r.run_ms(5000);
    CHECK(r.on(2));
    CHECK(r.stop_zone(2).err == Err::Ok);
    CHECK(!r.on(2));
    CHECK_EQ(r.count_events(EventType::ZoneStopped, "stopped"), 1);
    CHECK(r.stop_zone(2).err == Err::Ok);  // idempotent
    CHECK(r.stop_zone(77).err == Err::NotFound);
}

TEST("sequence: queued zones never overlap and respect the gap (break-before-make)") {
    Rig r;
    r.arm();
    REQUIRE(r.start_zone(1, 10).err == Err::Ok);
    REQUIRE(r.start_zone(2, 10).err == Err::Ok);
    REQUIRE(r.start_zone(3, 10).err == Err::Ok);
    CHECK(r.on(1));
    CHECK(!r.on(2));
    uint64_t off1 = 0, on2 = 0;
    for (int i = 0; i < 400; ++i) {
        bool was1 = r.on(1), was2 = r.on(2);
        r.run_ms(100);
        if (was1 && !r.on(1)) off1 = r.clock.mono_ms();
        if (!was2 && r.on(2)) on2 = r.clock.mono_ms();
        CHECK(__builtin_popcount(r.phys()) <= 1);
    }
    CHECK(on2 >= off1 + 2000);  // default gap 2 s
    CHECK_EQ(r.local.max_simultaneous(), 1u);
    CHECK_EQ(r.count_events(EventType::ZoneStarted), 3);
    CHECK_EQ(r.phys(), 0u);
}

TEST("program: sequential steps, adjustment and clamping") {
    gc::Config c = gctest::base_config();
    c.adjust_pct = 50;
    Rig r(true, c);
    r.arm();
    REQUIRE(r.start_program(1).err == Err::Ok);
    CHECK(r.start_program(1).err == Err::AlreadyActive);
    CHECK(r.on(1));
    r.run_ms(30100);  // 60 s * 50 %
    CHECK(!r.on(1));
    r.run_ms(2000);
    CHECK(r.on(2));
    r.run_ms(60000);
    CHECK(!r.on(2));
    CHECK_EQ(r.count_events(EventType::ProgramFinished), 1);

    gc::Config c2 = gctest::base_config();
    c2.adjust_pct = 200;
    c2.programs[0].steps = {{1, 200}};
    Rig r2(true, c2);
    r2.arm();
    REQUIRE(r2.start_program(1).err == Err::Ok);
    r2.run_ms(299900);
    CHECK(r2.on(1));
    r2.run_ms(200);
    CHECK(!r2.on(1));  // clamped to zone max 300 s, not 400 s
}

TEST("program: disabled program and service mode rejected") {
    gc::Config c = gctest::base_config();
    c.programs[0].enabled = false;
    Rig r(true, c);
    r.arm();
    CHECK(r.start_program(1).err == Err::ProgramDisabled);
    CHECK(r.start_program(5).err == Err::NotFound);
    Rig s;
    s.arm(Mode::Service);
    CHECK(s.start_program(1).err == Err::NotAllowed);
    CHECK(s.start_zone(1, 121).err == Err::InvalidDuration);  // service max 120 s
    CHECK(s.start_zone(1, 120).err == Err::Ok);
}

TEST("master valve: opens before zone, closes after last zone") {
    gc::Config c = gctest::base_config();
    c.master.enabled = true;
    c.master.output = {"local", 8};
    c.master.lead_s = 2;
    c.master.lag_s = 3;
    Rig r(true, c);
    r.arm();
    REQUIRE(r.start_zone(1, 10).err == Err::Ok);
    CHECK(r.on(8));
    CHECK(!r.on(1));
    r.run_ms(2000);
    CHECK(r.on(1));
    r.run_ms(10000);
    CHECK(!r.on(1));
    CHECK(r.on(8));
    r.run_ms(3100);
    CHECK(!r.on(8));
    CHECK_EQ(r.phys(), 0u);
}

TEST("stop all: clears queue, closes everything, disarms, later starts rejected") {
    gc::Config c = gctest::base_config();
    c.master.enabled = true;
    c.master.output = {"local", 8};
    c.master.lead_s = 0;
    Rig r(true, c);
    r.arm(Mode::Auto);
    r.start_zone(1, 100);
    r.start_zone(2, 100);
    CHECK(r.on(1));
    CHECK(r.on(8));
    r.stop_all();
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->mode() == Mode::Disarmed);
    CHECK(r.start_zone(2, 10).err == Err::Disarmed);
    r.run_ms(300000);
    CHECK_EQ(r.phys(), 0u);
}

TEST("fault: write failure while closing -> FAULT, UNKNOWN, no further starts") {
    Rig r;
    r.arm();
    r.start_zone(1, 10);
    r.start_zone(2, 10);
    r.local.fail_writes(true);
    r.run_ms(10100);
    CHECK(r.ctl->mode() == Mode::Fault);
    CHECK(r.ctl->alarms().blocking());
    bool unknown = false;
    for (const auto& ch : r.outs.channels()) unknown = unknown || ch.state == OutState::Unknown;
    CHECK(unknown);
    CHECK(r.start_zone(2, 10).err == Err::Fault);
    CHECK(r.arm().err == Err::Fault);
    // Recovery: bus works again, outputs confirmed off, but ack is required and it never auto-arms.
    r.local.fail_writes(false);
    r.run_ms(2000);
    CHECK(r.ctl->mode() == Mode::Fault);
    gc::Command ack;
    ack.type = CmdType::AckAllAlarms;
    r.cmd(ack);
    r.run_ms(200);
    CHECK(r.ctl->mode() == Mode::Disarmed);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.arm().err == Err::Ok);
}

TEST("fault: write failure while opening -> FAULT and zone not left on") {
    Rig r;
    r.arm();
    r.local.fail_writes(true);
    r.start_zone(1, 10);
    CHECK(r.ctl->mode() == Mode::Fault);
    r.local.fail_writes(false);
    r.run_ms(1500);
    CHECK_EQ(r.phys(), 0u);
}

TEST("fault: register readback mismatch is detected") {
    Rig r;
    r.arm();
    r.start_zone(1, 100);
    r.run_ms(1000);
    r.local.corrupt_register(5, true);  // something else switched channel 5 on
    r.run_ms(1100);
    CHECK(r.ctl->mode() == Mode::Fault);
    CHECK(!r.on(5));
    CHECK(!r.on(1));
}

TEST("fault: readback failures escalate only while an output is on") {
    Rig r;
    r.local.fail_reads(true);
    r.run_ms(5000);
    CHECK(r.ctl->mode() == Mode::Disarmed);
    CHECK(r.ctl->alarms().has("readback_failed"));
    r.local.fail_reads(false);
    r.run_ms(1100);
    CHECK(!r.ctl->alarms().has("readback_failed"));
    r.arm();
    r.start_zone(1, 100);
    r.local.fail_reads(true);
    r.run_ms(5000);
    CHECK(r.ctl->mode() == Mode::Fault);
    CHECK_EQ(r.phys(), 0u);
}

TEST("limits: cycle limit and queue capacity") {
    gc::Config c = gctest::base_config();
    c.limits.cycle_max_s = 400;
    c.limits.zone_max_s = 300;
    Rig r(true, c);
    r.arm();
    REQUIRE(r.start_zone(1, 300).err == Err::Ok);
    CHECK(r.start_zone(2, 120).err == Err::CycleLimit);
    CHECK(r.start_zone(2, 50).err == Err::Ok);
    r.run_ms(500000);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->mode() == Mode::Manual);  // never needed the emergency cycle stop
}

TEST("config: apply rejected while busy and on revision conflict") {
    Rig r;
    r.arm();
    r.start_zone(1, 30);
    auto nc = std::make_shared<gc::Config>(gctest::base_config());
    nc->revision = 1;
    gc::Command c;
    c.type = CmdType::ApplyConfig;
    c.config = nc;
    c.expected_revision = 0;
    CHECK(r.cmd(c).err == Err::Busy);
    r.run_ms(31000);
    c.expected_revision = 5;
    CHECK(r.cmd(c).err == Err::RevisionConflict);
    c.expected_revision = 0;
    CHECK(r.cmd(c).err == Err::Ok);
    CHECK_EQ(r.ctl->config().revision, 1u);
}

TEST("mqtt origin cannot arm unless allowed") {
    Rig r;
    gc::Command c;
    c.type = CmdType::SetMode;
    c.mode = Mode::Auto;
    c.origin = Origin::Mqtt;
    CHECK(r.cmd(c).err == Err::NotAllowed);
    r.arm();
    c.mode = Mode::Disarmed;
    CHECK(r.cmd(c).err == Err::Ok);  // disarming via MQTT is always allowed
    CHECK(r.ctl->mode() == Mode::Disarmed);
}

TEST("inputs: debounce and NC inversion") {
    gc::Config c = gctest::base_config();
    c.inputs[0].debounce_ms = 100;
    c.inputs[1].invert = true;
    Rig r(true, c);
    // Feed raw samples directly.
    auto feed = [&](uint32_t mask, uint64_t ms) {
        for (uint64_t t = 0; t < ms; t += 10) {
            r.clock.advance_ms(10);
            r.ctl->update_inputs(mask, true, r.clock.mono_ms(), r.clock.wall());
        }
    };
    feed(0, 300);
    StatusSnapshot s;
    r.ctl->fill(s, r.clock.mono_ms(), r.clock.wall());
    CHECK(s.inputs[0].valid);
    CHECK(!s.inputs[0].active);
    CHECK(s.inputs[1].active);  // NC contact closed => raw 0 => inverted active
    feed(1, 50);                // glitch shorter than debounce
    feed(0, 50);
    r.ctl->fill(s, r.clock.mono_ms(), r.clock.wall());
    CHECK(!s.inputs[0].active);
    feed(1, 150);
    r.ctl->fill(s, r.clock.mono_ms(), r.clock.wall());
    CHECK(s.inputs[0].active);
    r.ctl->update_inputs(0, false, r.clock.mono_ms(), r.clock.wall());
    r.ctl->fill(s, r.clock.mono_ms(), r.clock.wall());
    CHECK(!s.inputs[0].valid);
    CHECK(r.ctl->alarms().has("input_read_failed"));
}

TEST("inputs: STOP input stops watering, disarms and blocks arming while active or unknown") {
    gc::Config c = gctest::base_config();
    c.inputs[2].function = InputFunction::Stop;
    c.inputs[2].debounce_ms = 0;
    Rig r(true, c);
    auto feed = [&](uint32_t mask) {
        r.clock.advance_ms(10);
        r.ctl->update_inputs(mask, true, r.clock.mono_ms(), r.clock.wall());
    };
    // Before the first valid sample the STOP input is unknown => arming refused (fail-safe).
    CHECK(r.arm().err == Err::StopInputActive);
    feed(0);
    feed(0);
    REQUIRE(r.arm().err == Err::Ok);
    REQUIRE(r.start_zone(1, 120).err == Err::Ok);
    r.tick();
    CHECK(r.phys() != 0u);
    feed(1u << 2);  // button pressed
    feed(1u << 2);
    CHECK_EQ(r.phys(), 0u);
    StatusSnapshot s;
    r.ctl->fill(s, r.clock.mono_ms(), r.clock.wall());
    CHECK(s.mode == Mode::Disarmed);
    CHECK_EQ(r.count_events(EventType::StopAll, "input_stop"), 1);
    CHECK(r.arm().err == Err::StopInputActive);  // still held
    feed(0);
    feed(0);
    CHECK(r.arm().err == Err::Ok);
    // Read failure makes the STOP input unknown again.
    r.ctl->update_inputs(0, false, r.clock.mono_ms(), r.clock.wall());
    CHECK(r.ctl->handle([] {
        gc::Command x;
        x.type = gc::CmdType::SetMode;
        x.mode = Mode::Disarmed;
        return x;
    }(), r.clock.mono_ms(), r.clock.wall()).err == Err::Ok);
    CHECK(r.arm().err == Err::StopInputActive);
}
