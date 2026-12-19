// Rain during a running scheduled program (ADR-053).
#include <memory>
#include <string>

#include "engine_rig.hpp"
#include "gc/status_json.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

constexpr uint32_t kRain = 1u << 0;  // DI1

// Program 1 at 06:00: zone 1 for 200 s, zone 2 for 200 s. Rain sensor on DI1, 50 ms debounce.
Config rain_config() {
    Config c = gctest::base_config();
    c.inputs[0].function = InputFunction::Rain;
    c.programs[0].steps = {{1, 200}, {2, 200}};
    return c;
}

struct RainRig : gctest::Rig {
    explicit RainRig(Config c = rain_config()) : Rig(true, std::move(c)) {}
    void feed(uint32_t mask, double sec, bool ok = true) {
        for (int i = 0; i < static_cast<int>(sec * 10); ++i) {
            clock.advance_ms(100);
            ctl->update_inputs(mask, ok, clock.mono_ms(), clock.wall());
            tick();
        }
    }
    // Arms the automatic mode and runs to `after_s` seconds past the scheduled start at 06:00.
    void to_schedule(double after_s) {
        feed(0, 1);
        arm(Mode::Auto);
        clock.set_wall(gctest::kMonday0500Local + 3600 - 5);
        feed(0, 5 + after_s);
    }
    StatusSnapshot snap() {
        StatusSnapshot s;
        ctl->fill(s, clock.mono_ms(), clock.wall());
        return s;
    }
    bool idle() { return phys() == 0 && ctl->phase() == Phase::Idle && snap().queue.empty(); }
};

}  // namespace

TEST("rain interrupt: ends a scheduled run after the delay, stays armed, raises no alarm, does not resume") {
    RainRig r;
    r.to_schedule(10);
    REQUIRE(r.on(1));
    CHECK_EQ(r.snap().rain_interrupt_in_s, -1);
    r.feed(kRain, 59);
    CHECK(r.on(1));  // not confirmed yet
    const int32_t left = r.snap().rain_interrupt_in_s;
    CHECK(left >= 1 && left <= 2);
    r.feed(kRain, 2);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->mode() == Mode::Auto);
    CHECK(r.ctl->alarms().list().empty());
    CHECK_EQ(r.count_events(EventType::ZoneStopped, "rain"), 1);
    CHECK_EQ(r.count_events(EventType::ProgramFinished, "rain"), 1);
    CHECK_EQ(r.count_events(EventType::StopAll), 0);
    CHECK_EQ(r.snap().rain_interrupt_in_s, -1);
    r.feed(0, 600);  // the rain is over
    CHECK(r.idle());
    CHECK_EQ(r.count_events(EventType::ZoneStarted), 1);
    // The next scheduled start runs normally.
    r.clock.set_wall(gctest::kMonday0500Local + 86400 + 3600 - 2);
    r.feed(0, 5);
    CHECK(r.on(1));
}

TEST("rain interrupt: splashes shorter than the delay never add up") {
    RainRig r;
    r.to_schedule(5);
    for (int i = 0; i < 3; ++i) {
        r.feed(kRain, 50);
        r.feed(0, 5);
    }
    CHECK(r.on(1));
    CHECK_EQ(r.count_events(EventType::ZoneStopped), 0);
}

TEST("rain interrupt: a zone or a program started by hand ignores the rain") {
    RainRig r;
    r.feed(0, 1);
    r.arm(Mode::Auto);
    REQUIRE(r.start_program(1).err == Err::Ok);
    r.feed(kRain, 150);
    CHECK(r.on(1));
    CHECK_EQ(r.snap().rain_interrupt_in_s, -1);
    r.stop_all();
    r.arm(Mode::Manual);
    REQUIRE(r.start_zone(3, 200).err == Err::Ok);
    r.feed(kRain, 150);
    CHECK(r.on(3));
}

TEST("rain interrupt: a manual zone queued behind the scheduled run still waters") {
    RainRig r;
    r.to_schedule(5);
    REQUIRE(r.start_zone(3, 100).err == Err::Ok);
    r.feed(kRain, 61);
    CHECK(!r.on(1));
    r.feed(kRain, 5);  // pause between zones
    CHECK(r.on(3));
    CHECK(!r.on(2));
    r.feed(kRain, 100);
    CHECK(r.idle());
    CHECK_EQ(r.count_events(EventType::ZoneStopped, "completed"), 1);
}

TEST("rain interrupt: every scheduled run in the queue ends, also one that has not started") {
    Config c = rain_config();
    Program p = c.programs[0];
    p.id = 2;
    p.steps = {{3, 100}};
    c.programs.push_back(p);  // same start time: waits behind program 1
    RainRig r(c);
    r.to_schedule(5);
    CHECK_EQ(r.snap().queue.size(), 2u);
    r.feed(kRain, 61);
    r.feed(kRain, 10);
    CHECK(r.idle());
    CHECK_EQ(r.count_events(EventType::ProgramFinished, "rain"), 2);
    CHECK_EQ(r.count_events(EventType::ZoneStopped, "rain"), 1);
}

TEST("rain interrupt: the master valve closes after its lag, also when the zone has not opened yet") {
    Config c = rain_config();
    c.master.enabled = true;
    c.master.output = {"local", 8};
    c.master.lead_s = 20;
    c.master.lag_s = 5;
    c.rain.delay_s = 10;
    RainRig r(c);
    r.to_schedule(30);
    REQUIRE(r.on(1) && r.on(8));
    r.feed(kRain, 11);
    CHECK(!r.on(1));
    CHECK(r.on(8));
    r.feed(kRain, 6);
    CHECK(r.idle());

    RainRig q(c);  // rain confirmed while the master valve leads
    q.to_schedule(2);
    REQUIRE(q.on(8) && !q.on(1));
    q.feed(kRain, 11);
    CHECK(!q.on(1));
    q.feed(kRain, 6);
    CHECK(q.idle());
    CHECK_EQ(q.count_events(EventType::ZoneStarted), 0);
    CHECK_EQ(q.count_events(EventType::ProgramFinished, "rain"), 1);
}

TEST("rain interrupt: works in the pause between zones and while the run soaks") {
    Config c = rain_config();
    c.limits.gap_s = 30;
    c.rain.delay_s = 10;
    RainRig r(c);
    r.to_schedule(205);
    REQUIRE(r.ctl->phase() == Phase::Gap);
    r.feed(kRain, 11);
    r.feed(kRain, 30);
    CHECK(r.idle());
    CHECK_EQ(r.count_events(EventType::ZoneStarted), 1);
    CHECK_EQ(r.count_events(EventType::ProgramFinished, "rain"), 1);

    Config s = rain_config();
    s.programs[0].steps = {{1, 120}};
    s.zones[0].cycle_s = 60;
    s.zones[0].soak_s = 600;
    RainRig q(s);
    q.to_schedule(70);
    REQUIRE(q.ctl->phase() == Phase::Soak);
    REQUIRE(q.start_zone(3, 60).err == Err::Ok);  // by hand, waits for the soaking run
    q.feed(kRain, 62);
    CHECK(q.on(3));  // does not wait for the soak of a run that is gone
    q.feed(kRain, 70);
    CHECK(q.idle());
    CHECK_EQ(q.count_events(EventType::ProgramFinished, "rain"), 1);
}

TEST("rain interrupt: an unreadable sensor does not interrupt and restarts the delay") {
    RainRig r;
    r.to_schedule(5);
    r.feed(kRain, 50);
    r.feed(kRain, 70, false);  // read error
    CHECK(r.on(1));
    r.feed(kRain, 50);
    CHECK(r.on(1));
    r.feed(kRain, 12);
    CHECK(!r.on(1));
    CHECK_EQ(r.count_events(EventType::ZoneStopped, "rain"), 1);
}

TEST("rain interrupt: switched off, rain only skips scheduled starts") {
    Config c = rain_config();
    c.rain.interrupt = false;
    RainRig r(c);
    r.to_schedule(5);
    r.feed(kRain, 150);
    CHECK(r.on(1));
    CHECK_EQ(r.snap().rain_interrupt_in_s, -1);
}

TEST("rain interrupt: an interrupted run leaves nothing to resume after a power loss") {
    Config c = rain_config();
    c.power_loss.rearm = c.power_loss.resume = true;
    RainRig r(c);
    r.to_schedule(5);
    r.feed(kRain, 70);
    CHECK(r.idle());
    const std::string rec = r.ctl->export_power_state(r.clock.mono_ms(), r.clock.wall());
    PowerState p;
    REQUIRE(decode_power_state(rec, p));
    CHECK(!p.has_current);
    CHECK(p.queue.empty());
}

TEST("rain interrupt: configuration is on by default, range-checked, round-trips and needs a password session") {
    Config c;
    Errors e;
    REQUIRE(config_from_text("{\"schema_version\":1}", c, e));  // configuration of an older firmware
    CHECK(c.rain.interrupt);
    CHECK_EQ(c.rain.delay_s, 60u);
    REQUIRE(config_from_text("{\"schema_version\":1,\"rain\":{\"interrupt\":false,\"delay_s\":30}}", c, e));
    Config back;
    REQUIRE(config_from_json(config_to_json(c).get(), back, e));
    CHECK(!back.rain.interrupt);
    CHECK_EQ(back.rain.delay_s, 30u);
    for (const char* bad : {"9", "601", "\"60\""}) {
        Errors errs;
        Config x;
        CHECK(!config_from_text(std::string("{\"schema_version\":1,\"rain\":{\"delay_s\":") + bad + "}}", x, errs));
    }

    gctest::EngineRig r;
    const std::string token = gctest::jstr(r.post("/api/v1/auth/tokens", "{\"name\":\"server\"}").body, "token");
    auto put = [&](const std::string& auth) {
        Json cfg = Json::parse(r.get("/api/v1/config").body);
        cJSON* cj = cJSON_GetObjectItemCaseSensitive(cfg.get(), "config");
        cJSON_ReplaceItemInObjectCaseSensitive(cJSON_GetObjectItemCaseSensitive(cj, "rain"), "interrupt", cJSON_CreateBool(0));
        HttpRequest q;
        q.method = "PUT";
        q.path = "/api/v1/config";
        q.content_type = "application/json";
        q.authorization = "Bearer " + auth;
        q.body = "{\"expected_revision\":" + gctest::jstr(r.get("/api/v1/config").body, "revision") +
                 ",\"config\":" + json_dump(cj) + "}";
        return r.api->handle(q).status;
    };
    CHECK_EQ(put(token), 403);
    CHECK_EQ(put(r.token), 200);
}

TEST("rain interrupt: status shows the time left") {
    RainRig r;
    r.to_schedule(5);
    r.feed(kRain, 20);
    DeviceInfo info;
    const std::string j = status_json(r.snap(), r.clock.mono_ms(), info).dump();
    CHECK(j.find("\"rain\":{\"configured\":true,\"active\":true,\"interrupt_in_s\":4") != std::string::npos);
}
