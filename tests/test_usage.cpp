// Usage counters (ADR-043): switch-ons and ON time per relay, zone (valve) and master valve.
#include <atomic>
#include <memory>
#include <string>

#include "engine_rig.hpp"
#include "gc/usage.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

Config master_config() {
    Config c = gctest::base_config();
    c.master.enabled = true;
    c.master.output = {"local", 8};
    c.master.lead_s = 1;
    c.master.lag_s = 1;
    return c;
}

const UsageCounter* out_counter(const UsageSnapshot& u, const std::string& ref) {
    for (const auto& e : u.outputs)
        if (e.first == ref) return &e.second;
    return nullptr;
}

const UsageCounter* zone_counter(const UsageSnapshot& u, uint16_t id) {
    for (const auto& e : u.zones)
        if (e.first == id) return &e.second;
    return nullptr;
}

std::shared_ptr<const UsageSnapshot> usage_of(gctest::Rig& r) {
    StatusSnapshot s;
    r.ctl->fill(s, r.clock.mono_ms(), r.clock.wall());
    return s.usage;
}

CommandResult reset(gctest::Rig& r, const char* target, const std::string& ref = "", uint16_t zone = 0) {
    Command c;
    c.type = CmdType::ResetUsage;
    c.origin = Origin::Web;
    c.code = target;
    c.detail = ref;
    c.id = zone;
    return r.cmd(c);
}

}  // namespace

TEST("usage: counts switch-ons and ON time per relay, zone and master valve") {
    gctest::Rig r(true, master_config());
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    REQUIRE(r.start_zone(1, 30).err == Err::Ok);
    r.run_ms(40000);
    REQUIRE(r.start_zone(2, 20).err == Err::Ok);
    r.run_ms(30000);
    CHECK_EQ(r.phys(), 0u);
    auto u = usage_of(r);
    REQUIRE(u);
    const UsageCounter* o1 = out_counter(*u, "local:1");
    const UsageCounter* o2 = out_counter(*u, "local:2");
    const UsageCounter* o8 = out_counter(*u, "local:8");
    REQUIRE(o1 && o2 && o8);
    CHECK_EQ(o1->count, 1u);
    CHECK_EQ(o1->on_ms, 30000u);
    CHECK_EQ(o2->count, 1u);
    CHECK_EQ(o2->on_ms, 20000u);
    CHECK_EQ(o8->count, 2u);
    CHECK_EQ(o8->on_ms, 54000u);  // lead + zone + lag, twice
    CHECK(out_counter(*u, "local:3") == nullptr);  // never switched
    const UsageCounter* z1 = zone_counter(*u, 1);
    REQUIRE(z1);
    CHECK_EQ(z1->count, 1u);
    CHECK_EQ(z1->on_ms, 30000u);
    CHECK(u->has_master);
    CHECK_EQ(u->master.count, 2u);
    CHECK_EQ(u->master.on_ms, 54000u);
    CHECK_EQ(z1->since_utc, gctest::kMonday0500Local + 1);  // the zone opened after the 1 s master lead
}

TEST("usage: a zone moved to another relay keeps its counter; the relay keeps its own") {
    gctest::Rig r;
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    REQUIRE(r.start_zone(1, 10).err == Err::Ok);
    r.run_ms(12000);
    r.stop_all();
    auto next = std::make_shared<Config>(gctest::base_config());
    next->zones[0].output = {"local", 5};
    next->revision = r.ctl->config().revision + 1;
    Command c;
    c.type = CmdType::ApplyConfig;
    c.origin = Origin::Web;
    c.config = next;
    c.expected_revision = r.ctl->config().revision;
    REQUIRE(r.cmd(c).err == Err::Ok);
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    REQUIRE(r.start_zone(1, 10).err == Err::Ok);
    r.run_ms(12000);
    auto u = usage_of(r);
    CHECK_EQ(zone_counter(*u, 1)->count, 2u);
    CHECK_EQ(zone_counter(*u, 1)->on_ms, 20000u);
    CHECK_EQ(out_counter(*u, "local:1")->count, 1u);
    CHECK_EQ(out_counter(*u, "local:5")->count, 1u);
}

TEST("usage: an output leaving ON through a readback mismatch still adds its ON time") {
    gctest::Rig r;
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    REQUIRE(r.start_zone(1, 60).err == Err::Ok);
    r.run_ms(5000);
    r.local.corrupt_register(1, false);  // expander lost the bit: the supervisor turns it UNKNOWN and off
    r.run_ms(2000);
    CHECK(r.ctl->mode() == Mode::Fault);
    auto u = usage_of(r);
    const UsageCounter* o1 = out_counter(*u, "local:1");
    REQUIRE(o1);
    CHECK_EQ(o1->count, 1u);
    CHECK(o1->on_ms >= 5000u && o1->on_ms <= 6000u);
    CHECK_EQ(zone_counter(*u, 1)->on_ms, o1->on_ms);
}

TEST("usage: the record round-trips and malformed records are rejected without touching the counters") {
    gctest::Rig r(true, master_config());
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    REQUIRE(r.start_zone(3, 15).err == Err::Ok);
    r.run_ms(20000);
    const std::string rec = r.ctl->usage().export_state(r.clock.mono_ms());
    UsageCounters fresh;
    REQUIRE(fresh.import_state(rec));
    auto a = usage_of(r);
    auto b = fresh.snapshot();
    REQUIRE(a->outputs.size() == b->outputs.size());
    for (size_t i = 0; i < a->outputs.size(); ++i) {
        CHECK_EQ(a->outputs[i].first, b->outputs[i].first);
        CHECK_EQ(a->outputs[i].second.count, b->outputs[i].second.count);
        CHECK_EQ(a->outputs[i].second.on_ms, b->outputs[i].second.on_ms);
        CHECK_EQ(a->outputs[i].second.since_utc, b->outputs[i].second.since_utc);
    }
    REQUIRE(b->zones.size() == 1u);
    CHECK_EQ(b->zones[0].first, 3);
    CHECK_EQ(b->zones[0].second.on_ms, 15000u);
    CHECK(b->has_master);
    CHECK_EQ(b->master.count, 1u);
    CHECK(b->restored);
    CHECK(!a->restored);
    for (const char* badrec : {"", "{}", "[]", R"({"v":2,"o":[],"z":[]})", R"({"v":1,"o":{},"z":[]})",
                               R"({"v":1,"o":[{"k":"local:1","n":-1,"t":0,"s":0}],"z":[]})",
                               R"({"v":1,"o":[],"z":[{"k":0,"n":1,"t":0,"s":0}]})",
                               R"({"v":1,"o":[{"k":"","n":1,"t":0,"s":0}],"z":[]})",
                               R"({"v":1,"o":[],"z":[],"m":{"n":1}})"}) {
        if (fresh.import_state(badrec)) gctest::report(__FILE__, __LINE__, std::string("accepted: ") + badrec);
    }
    CHECK_EQ(fresh.snapshot()->zones.size(), 1u);  // unchanged by the rejected records
}

TEST("usage: saving is due at most once a minute after a change") {
    gctest::Rig r;
    UsageCounters& u = r.ctl->usage();
    CHECK(!u.save_due(r.clock.mono_ms() + 120000));  // nothing changed
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    REQUIRE(r.start_zone(1, 5).err == Err::Ok);
    r.run_ms(6000);
    CHECK(u.save_due(r.clock.mono_ms() + 60000));
    const uint64_t t0 = r.clock.mono_ms() + 60000;
    u.export_state(t0);
    CHECK(!u.save_due(t0 + 200000));  // nothing changed since
    REQUIRE(r.start_zone(1, 5).err == Err::Ok);
    r.run_ms(6000);
    CHECK(!u.save_due(t0 + 59000));
    CHECK(u.save_due(t0 + 60000));
}

TEST("usage: counters started without a clock are dated once it is known; reset zeroes and re-dates") {
    gctest::Rig r(false);
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    REQUIRE(r.start_zone(1, 5).err == Err::Ok);
    r.run_ms(6000);
    CHECK_EQ(zone_counter(*usage_of(r), 1)->since_utc, 0);
    r.clock.set_wall(gctest::kMonday0500Local);
    r.tick();
    CHECK_EQ(zone_counter(*usage_of(r), 1)->since_utc, gctest::kMonday0500Local);
    CHECK_EQ(out_counter(*usage_of(r), "local:1")->since_utc, gctest::kMonday0500Local);

    r.run_ms(3600000);
    const int64_t later = r.clock.wall().utc;
    CHECK(reset(r, "zone", "", 2).err == Err::NotFound);  // never used
    CHECK(reset(r, "output", "local:7").err == Err::NotFound);
    CHECK(reset(r, "master").err == Err::NotFound);
    CHECK(reset(r, "bogus").err == Err::BadRequest);
    REQUIRE(reset(r, "zone", "", 1).err == Err::Ok);
    auto u = usage_of(r);
    CHECK_EQ(zone_counter(*u, 1)->count, 0u);
    CHECK_EQ(zone_counter(*u, 1)->since_utc, later);
    CHECK_EQ(out_counter(*u, "local:1")->count, 1u);  // the relay keeps its count
    REQUIRE(reset(r, "output", "local:1").err == Err::Ok);
    CHECK_EQ(out_counter(*usage_of(r), "local:1")->count, 0u);
    REQUIRE(r.start_zone(2, 5).err == Err::Ok);
    r.run_ms(6000);
    REQUIRE(reset(r, "all").err == Err::Ok);
    for (const auto& e : usage_of(r)->outputs) CHECK_EQ(e.second.count, 0u);
    for (const auto& e : usage_of(r)->zones) CHECK_EQ(e.second.on_ms, 0u);
    CHECK_EQ(r.count_events(EventType::Info, "usage_reset"), 3);
}

TEST("usage: counters of deleted zones are kept until the entry limit gets tight") {
    UsageCounters u;
    OutputChannelState c;
    c.ref = {"local", 1};
    c.role = OutRole::Zone;
    for (uint16_t id = 1; id <= 40; ++id) {
        c.zone_id = id;
        u.switched_on(c, 0);
        u.switched_off(c, 1000, 1000);
    }
    CHECK_EQ(u.snapshot()->zones.size(), 40u);
    u.prune({1, 2, 3});
    CHECK_EQ(u.snapshot()->zones.size(), 32u);  // only unconfigured ones dropped, down to half the limit
    bool kept = false;
    for (const auto& e : u.snapshot()->zones) kept = kept || e.first == 2;
    CHECK(kept);
    UsageCounters small;
    for (uint16_t id = 1; id <= 5; ++id) {
        c.zone_id = id;
        small.switched_on(c, 0);
    }
    small.prune({1});
    CHECK_EQ(small.snapshot()->zones.size(), 5u);
}

TEST("api: GET usage lists relays, zones and the master valve; only a password session may reset") {
    std::atomic<int> saves{0};  // the engine thread hands the record over
    gctest::EngineRig r(master_config(), true, 512, [&saves](gctest::EngineRig& er, ApiHooks&) {
        er.engine.set_usage_persist([&saves](const std::string& s) {
            if (!s.empty()) ++saves;
        });
    });
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 200);
    CHECK_EQ(r.post("/api/v1/zones/1/start", "{\"duration_s\":30,\"request_id\":\"u1\"}").status, 200);
    r.advance(1000);  // master lead
    r.advance(10000);
    Json j = Json::parse(r.get("/api/v1/usage").body);
    REQUIRE(j);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j.get(), "persistent")));
    const cJSON* outs = cJSON_GetObjectItemCaseSensitive(j.get(), "outputs");
    REQUIRE(cJSON_GetArraySize(outs) == 8);
    const cJSON* o1 = cJSON_GetArrayItem(outs, 0);
    CHECK_EQ(std::string(cJSON_GetObjectItemCaseSensitive(o1, "ref")->valuestring), "local:1");
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(o1, "count")->valueint, 1);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o1, "on")));
    const int live = cJSON_GetObjectItemCaseSensitive(o1, "on_s")->valueint;  // includes the running time
    CHECK(live >= 9 && live <= 11);
    const cJSON* zones = cJSON_GetObjectItemCaseSensitive(j.get(), "zones");
    REQUIRE(cJSON_GetArraySize(zones) == 3);
    const cJSON* z1 = cJSON_GetArrayItem(zones, 0);
    CHECK_EQ(std::string(cJSON_GetObjectItemCaseSensitive(z1, "name")->valuestring), "Zone 1");
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(z1, "count")->valueint, 1);
    CHECK(cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(z1, "since_utc")));
    CHECK(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(zones, 1), "since_utc")));
    const cJSON* m = cJSON_GetObjectItemCaseSensitive(j.get(), "master");
    REQUIRE(cJSON_IsObject(m));
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(m, "count")->valueint, 1);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(m, "configured")));

    r.advance(60000);  // zone done; a minute after the change the record is handed to the platform
    CHECK(saves.load() >= 1);

    // An API token (GardenControl Server) may read but not reset.
    gc::HttpResponse tk = r.post("/api/v1/auth/tokens", "{\"name\":\"srv\"}");
    REQUIRE(tk.status == 200);
    const std::string session = r.token;
    r.token = gctest::jstr(tk.body, "token");
    CHECK_EQ(r.get("/api/v1/usage").status, 200);
    CHECK_EQ(r.post("/api/v1/usage/reset", "{\"target\":\"all\"}").status, 403);
    r.token = session;
    CHECK_EQ(r.post("/api/v1/usage/reset", "{\"target\":\"nope\"}").status, 400);
    CHECK_EQ(r.post("/api/v1/usage/reset", "{\"target\":\"output\"}").status, 400);
    CHECK_EQ(r.post("/api/v1/usage/reset", "{\"target\":\"zone\",\"zone_id\":3}").status, 404);
    CHECK_EQ(r.post("/api/v1/usage/reset", "{\"target\":\"zone\",\"zone_id\":1}").status, 200);
    Json k = Json::parse(r.get("/api/v1/usage").body);
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(k.get(), "zones"), 0),
                                              "count")->valueint, 0);
    CHECK_EQ(r.post("/api/v1/usage/reset", "{\"target\":\"output\",\"ref\":\"local:1\"}").status, 200);
    CHECK_EQ(r.post("/api/v1/usage/reset", "{\"target\":\"all\"}").status, 200);
}
