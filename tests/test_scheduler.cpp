#include "rig.hpp"
#include "testing.hpp"

using namespace gc;
using gctest::Rig;

// Local 05:00 CEST Monday 2026-06-01; program starts 06:00 local daily.

TEST("schedule: fires once at start time in AUTO mode") {
    Rig r;
    r.arm(Mode::Auto);
    r.run_ms(3599000, 1000);
    CHECK(!r.on(1));
    r.run_ms(2000, 1000);
    CHECK(r.on(1));
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 1);
    r.run_ms(600000, 1000);
    CHECK_EQ(r.phys(), 0u);
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 1);
}

TEST("schedule: weekdays and multiple start times") {
    gc::Config c = gctest::base_config();
    c.programs[0].weekdays = 0x02;  // Tuesday only
    c.programs[0].start_minutes = {5 * 60 + 30, 23 * 60};
    c.programs[0].steps = {{1, 30}};
    Rig r(true, c);
    r.arm(Mode::Auto);
    r.run_ms(24 * 3600 * 1000ull, 1000);  // Monday 05:00 -> Tuesday 05:00
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 0);
    r.run_ms(24 * 3600 * 1000ull, 1000);  // Tuesday 05:30 and 23:00
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 2);
}

TEST("schedule: MANUAL / DISARMED skip with logged reason") {
    Rig r;
    r.arm(Mode::Manual);
    r.run_ms(3700000, 1000);
    CHECK_EQ(r.count_events(EventType::ProgramSkipped, "manual"), 1);
    CHECK_EQ(r.phys(), 0u);
    Rig d;
    d.run_ms(3700000, 1000);
    CHECK_EQ(d.count_events(EventType::ProgramSkipped, "disarmed"), 1);
}

TEST("schedule: invalid wall time -> no automatic start and warning alarm") {
    Rig r(false);
    r.arm(Mode::Auto);
    r.run_ms(26 * 3600 * 1000ull, 5000);
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 0);
    CHECK(r.ctl->alarms().has("time_invalid"));
    // Time becomes valid at 05:59:30 local: no catch-up, but the 06:00 start fires.
    r.clock.set_wall(gctest::kMonday0500Local + 3570);
    r.run_ms(60000, 1000);
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 1);
    CHECK(!r.ctl->alarms().has("time_invalid"));
}

TEST("schedule: forward time jump over start -> no catch-up") {
    Rig r;
    r.arm(Mode::Auto);
    r.run_ms(3500000, 1000);                             // 05:58:20
    r.clock.set_wall(gctest::kMonday0500Local + 7200);   // NTP jumps to 07:00
    r.run_ms(10000, 1000);
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 0);
    CHECK_EQ(r.count_events(EventType::Time, "time_jump_forward"), 1);
}

TEST("schedule: backward time jump does not repeat a fired start") {
    Rig r;
    r.arm(Mode::Auto);
    r.run_ms(3610000, 1000);  // 06:00:10, program started
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 1);
    r.clock.set_wall(gctest::kMonday0500Local + 3590);  // back to 05:59:50
    r.run_ms(60000, 1000);
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 1);
    CHECK_EQ(r.count_events(EventType::Time, "time_jump_backward"), 1);
}

TEST("schedule: restart inside the start minute does not catch up") {
    Rig r;
    r.clock.set_wall(gctest::kMonday0500Local + 3605);  // 06:00:05, just after start
    r.boot();
    r.arm(Mode::Auto);
    r.run_ms(120000, 1000);
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 0);
}

TEST("schedule: DST spring forward skips nonexistent 02:30") {
    gc::Config c = gctest::base_config();
    c.programs[0].start_minutes = {2 * 60 + 30};
    c.programs[0].steps = {{1, 30}};
    Rig r(true, c);
    r.clock.set_wall(1774744200 - 1800);  // 2026-03-29 00:00 UTC = 01:00 CET
    r.boot();
    r.arm(Mode::Auto);
    r.run_ms(3 * 3600 * 1000ull, 1000);
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 0);
    CHECK_EQ(r.count_events(EventType::ProgramSkipped, "nonexistent_local_time"), 1);
}

TEST("schedule: DST fall back runs ambiguous 02:30 only once") {
    gc::Config c = gctest::base_config();
    c.programs[0].start_minutes = {2 * 60 + 30};
    c.programs[0].steps = {{1, 30}};
    Rig r(true, c);
    r.clock.set_wall(1792888200 - 3600);  // 2026-10-24 23:30 UTC = 01:30 CEST
    r.boot();
    r.arm(Mode::Auto);
    r.run_ms(4 * 3600 * 1000ull, 1000);
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 1);
}

TEST("schedule: overlapping program is queued, duplicate run prevented") {
    gc::Config c = gctest::base_config();
    gc::Program p2;
    p2.id = 2;
    p2.name = "Second";
    p2.enabled = true;
    p2.steps = {{3, 30}};
    p2.weekdays = 0x7F;
    p2.start_minutes = {6 * 60};
    c.programs.push_back(p2);
    Rig r(true, c);
    r.arm(Mode::Auto);
    r.run_ms(3601000, 1000);
    CHECK_EQ(r.count_events(EventType::ProgramQueued), 2);
    r.run_ms(600000, 1000);
    CHECK_EQ(r.local.max_simultaneous(), 1u);
    CHECK_EQ(r.count_events(EventType::ProgramFinished), 2);
}

TEST("schedule: rain input blocks automatic start (P1)") {
    gc::Config c = gctest::base_config();
    c.inputs[0].function = InputFunction::Rain;
    c.inputs[0].debounce_ms = 0;
    Rig r(true, c);
    r.arm(Mode::Auto);
    uint64_t t = 0;
    while (t < 3700000) {
        r.clock.advance_ms(1000);
        t += 1000;
        r.ctl->update_inputs(1, true, r.clock.mono_ms(), r.clock.wall());
        r.tick();
    }
    CHECK_EQ(r.count_events(EventType::ProgramSkipped, "rain"), 1);
    CHECK_EQ(r.phys(), 0u);
}

TEST("schedule: next run calculation") {
    PosixTz tz;
    parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0/3", tz);
    gc::Program p;
    p.enabled = true;
    p.weekdays = 0x01;  // Monday
    p.start_minutes = {6 * 60};
    int64_t t = 0;
    REQUIRE(Scheduler::next_run(p, tz, gctest::kMonday0500Local, t));
    CHECK_EQ(t, gctest::kMonday0500Local + 3600);
    REQUIRE(Scheduler::next_run(p, tz, gctest::kMonday0500Local + 3600, t));
    CHECK_EQ(t, gctest::kMonday0500Local + 3600 + 7 * 86400);
    p.enabled = false;
    CHECK(!Scheduler::next_run(p, tz, gctest::kMonday0500Local, t));
}

TEST("schedule: fired-set persistence round trip") {
    Scheduler s;
    s.import_fired("1:20605:360;2:20605:1380;bogus;3:x:1;");
    std::string out = s.export_fired();
    CHECK_EQ(out, std::string("1:20605:360;2:20605:1380;"));
}
