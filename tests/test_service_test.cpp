// Service-mode quick test (ADR-041): every enabled zone in turn, no pause between them, break-before-make kept.
#include <string>

#include "engine_rig.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

CommandResult start_test(gctest::Rig& r, uint32_t dur, const std::string& req = "t1") {
    Command c;
    c.type = CmdType::StartServiceTest;
    c.origin = Origin::Web;
    c.duration_s = dur;
    c.request_id = req;
    return r.cmd(c);
}

CommandResult stop_test(gctest::Rig& r) {
    Command c;
    c.type = CmdType::StopServiceTest;
    c.origin = Origin::Web;
    return r.cmd(c);
}

const Event* last_event(const gctest::Rig& r, EventType t, const std::string& code, std::vector<Event>& keep) {
    keep = r.log.since(0, 100000);
    for (auto it = keep.rbegin(); it != keep.rend(); ++it)
        if (it->type == t && it->code == code) return &*it;
    return nullptr;
}

StatusSnapshot snap(gctest::Rig& r) {
    StatusSnapshot s;
    r.ctl->fill(s, r.clock.mono_ms(), r.clock.wall());
    return s;
}

}  // namespace

TEST("service test: every enabled zone in configuration order, no pause, one zone at a time") {
    Config c = gctest::base_config();
    c.limits.gap_s = 5;           // the configured pause does not apply between test zones
    c.zones[1].enabled = false;   // zone 2 is skipped
    gctest::Rig r(true, c);
    REQUIRE(r.arm(Mode::Service).err == Err::Ok);
    CommandResult res = start_test(r, 10);
    REQUIRE(res.err == Err::Ok);
    CHECK_EQ(res.value, 2u);
    CHECK(r.on(1));
    CHECK_EQ(snap(r).test_total, 2);
    r.run_ms(9900);
    CHECK(r.on(1));
    CHECK(!r.on(3));
    r.run_ms(100);  // 10.0 s: zone 1 off and zone 3 on in the same step
    CHECK(!r.on(1));
    CHECK(r.on(3));
    CHECK(!r.on(2));
    r.run_ms(10000);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->phase() == Phase::Idle);
    CHECK(r.ctl->mode() == Mode::Service);  // the test does not leave service mode
    CHECK_EQ(r.local.max_simultaneous(), 1u);
    CHECK_EQ(r.count_events(EventType::ZoneStarted, "test"), 2);
    std::vector<Event> keep;
    const Event* f = last_event(r, EventType::Info, "service_test_finished", keep);
    REQUIRE(f != nullptr);
    CHECK_EQ(f->detail, "completed");
    CHECK_EQ(f->value, 2u);
    CHECK_EQ(snap(r).test_total, 0);
    // A manual start afterwards uses the configured pause again.
    REQUIRE(r.start_zone(1, 3).err == Err::Ok);
    REQUIRE(r.start_zone(3, 3).err == Err::Ok);
    r.run_ms(3000);
    CHECK(!r.on(1));
    CHECK(!r.on(3));
    r.run_ms(5000);
    CHECK(r.on(3));
}

TEST("service test: refused outside service mode, while busy, with a bad duration or without zones") {
    gctest::Rig r;
    CHECK(start_test(r, 10, "x1").err == Err::Disarmed);
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    CHECK(start_test(r, 10, "x2").err == Err::ServiceModeRequired);
    r.stop_all();
    REQUIRE(r.arm(Mode::Service).err == Err::Ok);
    CHECK(start_test(r, 121, "a").err == Err::InvalidDuration);  // limits.service_max_s = 120
    REQUIRE(r.start_zone(1, 30).err == Err::Ok);
    CHECK(start_test(r, 10, "b").err == Err::Busy);
    REQUIRE(r.stop_zone(1).err == Err::Ok);
    r.run_ms(3000);
    REQUIRE(start_test(r, 0, "c").err == Err::Ok);  // 0 = default 10 s
    CHECK_EQ(snap(r).test_duration_s, kDefaultServiceTestS);
    CHECK(r.start_zone(2, 30).err == Err::Busy);  // no manual starts into a running test
    CHECK(start_test(r, 10, "d").err == Err::Busy);

    Config none = gctest::base_config();
    for (Zone& z : none.zones) z.enabled = false;
    none.programs.clear();
    gctest::Rig r2(true, none);
    REQUIRE(r2.arm(Mode::Service).err == Err::Ok);
    CHECK(start_test(r2, 10).err == Err::NoZones);
}

TEST("service test: zone max_s caps the time; the master valve stays open between test zones") {
    Config c = gctest::base_config();
    c.zones[0].max_s = 5;
    c.zones[0].default_s = 5;
    c.programs.clear();  // program 1 waters zone 1 for 60 s, above its new max_s
    c.master.enabled = true;
    c.master.output = {"local", 8};
    c.master.lead_s = 1;
    c.master.lag_s = 1;
    gctest::Rig r(true, c);
    REQUIRE(r.arm(Mode::Service).err == Err::Ok);
    REQUIRE(start_test(r, 10).err == Err::Ok);
    CHECK(r.on(8));
    CHECK(!r.on(1));
    r.run_ms(1000);  // master lead
    CHECK(r.on(1));
    r.run_ms(5000);  // zone 1: 5 s (its max_s)
    CHECK(!r.on(1));
    CHECK(r.on(2));
    CHECK(r.on(8));
    r.run_ms(10000);
    CHECK(r.on(3));
    CHECK(r.on(8));
    r.run_ms(10000);
    CHECK(!r.on(3));
    CHECK(r.on(8));  // master lag
    r.run_ms(1100);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->mode() == Mode::Service);
    CHECK_EQ(r.local.max_simultaneous(), 2u);  // one zone + the master valve
    CHECK(!r.ctl->alarms().blocking());
}

TEST("service test: stopping keeps service mode; STOP ALL ends it and disarms") {
    gctest::Rig r;
    REQUIRE(r.arm(Mode::Service).err == Err::Ok);
    REQUIRE(start_test(r, 10).err == Err::Ok);
    r.run_ms(3000);
    REQUIRE(stop_test(r).err == Err::Ok);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->mode() == Mode::Service);
    CHECK_EQ(snap(r).test_total, 0);
    std::vector<Event> keep;
    const Event* f = last_event(r, EventType::Info, "service_test_finished", keep);
    REQUIRE(f != nullptr);
    CHECK_EQ(f->detail, "stopped");
    CHECK_EQ(f->value, 0u);
    CHECK(stop_test(r).err == Err::Ok);  // idempotent

    r.run_ms(3000);
    REQUIRE(start_test(r, 10, "t2").err == Err::Ok);
    r.run_ms(12000);  // zone 1 done, zone 2 running
    CHECK(r.on(2));
    r.stop_all();
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->mode() == Mode::Disarmed);
    f = last_event(r, EventType::Info, "service_test_finished", keep);
    REQUIRE(f != nullptr);
    CHECK_EQ(f->detail, "stop_all");
    CHECK_EQ(f->value, 1u);
    CHECK_EQ(snap(r).test_total, 0);
}

TEST("service test: a fault during the test ends it and switches everything off") {
    gctest::Rig r;
    REQUIRE(r.arm(Mode::Service).err == Err::Ok);
    REQUIRE(start_test(r, 10).err == Err::Ok);
    r.run_ms(2000);
    r.local.fail_reads(true);  // relay expander readback lost while zone 1 is on
    r.run_ms(5000);
    CHECK(r.ctl->mode() == Mode::Fault);
    CHECK_EQ(snap(r).test_total, 0);
    std::vector<Event> keep;
    const Event* f = last_event(r, EventType::Info, "service_test_finished", keep);
    REQUIRE(f != nullptr);
    CHECK_EQ(f->detail, "fault");
    r.local.fail_reads(false);
    r.run_ms(2000);
    CHECK_EQ(r.phys(), 0u);
}

TEST("api: service/test needs a request id, shows its progress in status and can be stopped") {
    gctest::EngineRig r;
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 200);
    gc::HttpResponse wrong = r.post("/api/v1/service/test", "{\"request_id\":\"q1\"}");
    CHECK_EQ(wrong.status, 409);
    CHECK_EQ(gctest::jstr(wrong.body, "error"), "service_mode_required");
    CHECK_EQ(r.post("/api/v1/disarm").status, 200);
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"service\"}").status, 200);
    CHECK_EQ(r.post("/api/v1/service/test", "{}").status, 400);
    CHECK_EQ(r.post("/api/v1/service/test", "{\"request_id\":\"q2\",\"duration_s\":601}").status, 422);
    gc::HttpResponse ok = r.post("/api/v1/service/test", "{\"request_id\":\"q3\",\"duration_s\":10}");
    REQUIRE(ok.status == 200);
    CHECK_EQ(gctest::jstr(ok.body, "value"), "3");
    gc::Json st = gc::Json::parse(r.get("/api/v1/status").body);
    REQUIRE(st);
    const cJSON* t = cJSON_GetObjectItemCaseSensitive(st.get(), "service_test");
    REQUIRE(cJSON_IsObject(t));
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(t, "total")->valueint, 3);
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(t, "done")->valueint, 0);
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(t, "duration_s")->valueint, 10);
    const cJSON* cur = cJSON_GetObjectItemCaseSensitive(st.get(), "current");
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(cur, "test")));
    r.advance(10000);
    gc::Json st2 = gc::Json::parse(r.get("/api/v1/status").body);
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(st2.get(), "service_test"), "done")->valueint, 1);
    CHECK_EQ(r.post("/api/v1/service/test/stop").status, 200);
    CHECK_EQ(gctest::jstr(r.get("/api/v1/status").body, "service_test"), "null");
    CHECK_EQ(gctest::jstr(r.get("/api/v1/status").body, "mode"), "service");
    CHECK_EQ(r.local.physical(), 0u);
}
