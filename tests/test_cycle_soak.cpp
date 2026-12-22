// Cycle & Soak (ADR-042): program steps split into cycles with a soak time between cycles of the same zone,
// optionally interleaving the other zones of the run while one soaks.
#include <memory>
#include <string>

#include "gc/status_json.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

// Zones 1 and 2: cycles of at most 60 s, at least 120 s soak. Program 1: zone 1 150 s (3 x 50 s), zone 2 120 s
// (2 x 60 s). The pause between zones is 2 s (default).
Config cs_config(bool interleave) {
    Config c = gctest::base_config();
    for (int i : {0, 1}) {
        c.zones[i].cycle_s = 60;
        c.zones[i].soak_s = 120;
    }
    c.programs[0].steps = {{1, 150}, {2, 120}};
    c.programs[0].interleave = interleave;
    return c;
}

// Runs the rig to `sec` seconds after `t0` (monotonic ms).
void run_to(gctest::Rig& r, uint64_t t0, double sec) {
    const uint64_t target = t0 + static_cast<uint64_t>(sec * 1000);
    if (target > r.clock.mono_ms()) r.run_ms(target - r.clock.mono_ms());
}

StatusSnapshot snap(gctest::Rig& r) {
    StatusSnapshot s;
    r.ctl->fill(s, r.clock.mono_ms(), r.clock.wall());
    return s;
}

}  // namespace

TEST("cycle&soak: config fields default off, are range-checked and round-trip") {
    Config d;
    Zone z;
    CHECK_EQ(z.cycle_s, 0u);
    CHECK_EQ(z.soak_s, 0u);
    Program p;
    CHECK(p.interleave);

    Inventory inv;
    inv.outputs.push_back({"local", 8, false, false});
    inv.inputs = 8;
    Errors errs;
    Config c = cs_config(false);
    CHECK(validate_config(c, inv, errs));
    Config back;
    Errors perr;
    REQUIRE(config_from_json(config_to_json(c).get(), back, perr));
    CHECK_EQ(back.zones[0].cycle_s, 60u);
    CHECK_EQ(back.zones[0].soak_s, 120u);
    CHECK(!back.programs[0].interleave);
    CHECK_EQ(back.zones[2].cycle_s, 0u);

    // Older configuration without the fields: no Cycle & Soak, interleaving on (has no effect without cycles).
    Json oj = config_to_json(gctest::base_config());
    const cJSON* zj;
    cJSON_ArrayForEach(zj, cJSON_GetObjectItemCaseSensitive(oj.get(), "zones")) {
        cJSON_DeleteItemFromObjectCaseSensitive(const_cast<cJSON*>(zj), "cycle_s");
        cJSON_DeleteItemFromObjectCaseSensitive(const_cast<cJSON*>(zj), "soak_s");
    }
    cJSON_DeleteItemFromObjectCaseSensitive(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(oj.get(), "programs"), 0),
                                           "interleave");
    for (const char* section : {"zones", "programs"}) {
        const cJSON* row;
        cJSON_ArrayForEach(row, cJSON_GetObjectItemCaseSensitive(oj.get(), section)) {
            for (const char* key : {"cycle_s", "soak_s", "interleave"}) REQUIRE(!cJSON_GetObjectItemCaseSensitive(row, key));
        }
    }
    Config old;
    REQUIRE(config_from_json(oj.get(), old, perr));
    CHECK_EQ(old.zones[0].cycle_s, 0u);
    CHECK(old.programs[0].interleave);

    auto bad = [&](const std::function<void(Config&)>& f, const std::string& path, const std::string& code) {
        Config x = cs_config(true);
        f(x);
        Errors e;
        CHECK(!validate_config(x, inv, e));
        bool found = false;
        for (const auto& fe : e) found = found || (fe.path == path && fe.code == code);
        if (!found) gctest::report(__FILE__, __LINE__, "missing " + path + ":" + code);
    };
    bad([](Config& x) { x.zones[0].cycle_s = 30; }, "zones[0].cycle_s", "range");
    bad([](Config& x) { x.zones[0].cycle_s = 301; }, "zones[0].cycle_s", "range");  // above max_s
    bad([](Config& x) { x.zones[0].soak_s = 30; }, "zones[0].soak_s", "range");
    bad([](Config& x) { x.zones[2].soak_s = kHardSoakMaxS + 1; }, "zones[2].soak_s", "range");
    // Every cycle is a queue item: 3 zones x 300 s in 60 s cycles = 15 items fit, 8 zones would not.
    bad([](Config& x) {
            x.programs[0].steps.clear();
            for (uint16_t i = 1; i <= 8; ++i) {
                Zone zz;
                zz.id = static_cast<uint16_t>(10 + i);
                zz.name = "Z" + std::to_string(i);
                zz.output = {"local", static_cast<uint8_t>(i)};
                zz.max_s = 300;
                zz.default_s = 60;
                zz.cycle_s = 60;
                zz.soak_s = 60;
                x.programs[0].steps.push_back({zz.id, 300});
                x.zones.push_back(zz);
            }
            x.zones.erase(x.zones.begin(), x.zones.begin() + 3);
        }, "programs[0].steps", "too_many_cycles");
    // The cycle budget counts the pause before every cycle: 300 + 290 s fit 600 s, in 60 s cycles they do not.
    bad([](Config& x) {
            x.limits.zone_max_s = 300;
            x.limits.cycle_max_s = 600;
            x.programs[0].steps = {{1, 300}, {2, 290}};
        }, "programs[0].steps", "exceeds_cycle_limit");
    Config fits = cs_config(true);
    fits.limits.zone_max_s = 300;
    fits.limits.cycle_max_s = 600;
    fits.zones[0].cycle_s = fits.zones[1].cycle_s = 0;
    fits.programs[0].steps = {{1, 300}, {2, 290}};
    Errors fe;
    CHECK(validate_config(fits, inv, fe));
}

TEST("cycle&soak: equal cycles, the first ones one second longer") {
    Zone z;
    z.max_s = 1800;
    CHECK_EQ(step_cycles(z, 600), 1u);  // off
    z.cycle_s = 300;
    CHECK_EQ(step_cycles(z, 300), 1u);
    CHECK_EQ(step_cycles(z, 301), 2u);
    CHECK_EQ(step_cycles(z, 1000), 4u);
    uint32_t sum = 0;
    for (uint32_t k = 1; k <= 4; ++k) {
        const uint32_t s = cycle_seconds(1001, 4, k);
        CHECK(s == 250 || s == 251);
        CHECK(s <= z.cycle_s);
        sum += s;
    }
    CHECK_EQ(sum, 1001u);
    CHECK_EQ(cycle_seconds(1001, 4, 1), 251u);
    CHECK_EQ(cycle_seconds(1001, 4, 2), 250u);
    CHECK_EQ(cycle_seconds(90, 1, 1), 90u);
}

TEST("cycle&soak: without interleaving the run waits for each soak and nothing else waters meanwhile") {
    gctest::Rig r(true, cs_config(false));
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    const uint64_t t0 = r.clock.mono_ms();
    REQUIRE(r.start_program(1).err == Err::Ok);
    CHECK_EQ(snap(r).queue.size(), 4u);  // zone 1 cycles 2-3, zone 2 cycles 1-2
    run_to(r, t0, 25);
    CHECK(r.on(1));
    run_to(r, t0, 100);  // zone 1 soaks until 170 s; zone 2 must wait (no interleaving)
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->phase() == Phase::Soak);
    run_to(r, t0, 169.9);
    CHECK_EQ(r.phys(), 0u);
    run_to(r, t0, 170.1);
    CHECK(r.on(1));
    run_to(r, t0, 300);
    CHECK_EQ(r.phys(), 0u);
    run_to(r, t0, 365);
    CHECK(r.on(1));
    run_to(r, t0, 391);  // 390: zone 1 done; 2 s pause before zone 2
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->phase() == Phase::Gap);
    run_to(r, t0, 420);
    CHECK(r.on(2));
    run_to(r, t0, 500);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->phase() == Phase::Soak);
    run_to(r, t0, 600);
    CHECK(r.on(2));
    run_to(r, t0, 640);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->phase() == Phase::Idle);
    CHECK_EQ(r.count_events(EventType::ProgramStarted), 1);
    CHECK_EQ(r.count_events(EventType::ProgramFinished, "completed"), 1);
    CHECK_EQ(r.count_events(EventType::ZoneStarted, "program"), 5);
    CHECK_EQ(r.local.max_simultaneous(), 1u);
    CHECK(r.ctl->mode() == Mode::Manual);
}

TEST("cycle&soak: interleaving waters the other zone while one soaks") {
    gctest::Rig r(true, cs_config(true));
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    const uint64_t t0 = r.clock.mono_ms();
    REQUIRE(r.start_program(1).err == Err::Ok);
    run_to(r, t0, 25);
    CHECK(r.on(1));
    run_to(r, t0, 51);  // 50: zone 1 cycle 1 done; zone 2 next after the pause
    CHECK_EQ(r.phys(), 0u);
    run_to(r, t0, 80);
    CHECK(r.on(2));
    run_to(r, t0, 140);  // 112: zone 2 cycle 1 done; both soak, zone 1 is ready first (170)
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->phase() == Phase::Soak);
    run_to(r, t0, 195);
    CHECK(r.on(1));
    run_to(r, t0, 225);  // 220: zone 1 cycle 2 done; zone 2 soaks until 232
    CHECK_EQ(r.phys(), 0u);
    run_to(r, t0, 260);
    CHECK(r.on(2));
    run_to(r, t0, 300);  // 292: zone 2 done; zone 1 soaks until 340
    CHECK_EQ(r.phys(), 0u);
    run_to(r, t0, 365);
    CHECK(r.on(1));
    run_to(r, t0, 395);  // the whole run took 390 s instead of 632 s
    CHECK_EQ(r.phys(), 0u);
    {
        StatusSnapshot done;
        r.ctl->fill(done, r.clock.mono_ms(), r.clock.wall());
        CHECK(!program_in_progress(done, 1));
    }
    CHECK(r.ctl->phase() == Phase::Idle);
    CHECK_EQ(r.count_events(EventType::ProgramStarted), 1);
    CHECK_EQ(r.count_events(EventType::ProgramFinished, "completed"), 1);
    CHECK_EQ(r.count_events(EventType::ZoneStarted, "program"), 5);
    CHECK_EQ(r.local.max_simultaneous(), 1u);
    // Every cycle is in the history: 3 x 50 s for zone 1, 2 x 60 s for zone 2.
    uint32_t z1 = 0, z2 = 0;
    for (const Event& e : r.log.since(0, 100000)) {
        if (e.type != EventType::ZoneStopped) continue;
        (e.zone_id == 1 ? z1 : z2) += e.value;
    }
    CHECK_EQ(z1, 150u);
    CHECK_EQ(z2, 120u);
}

TEST("cycle&soak: the master valve closes while the run soaks and reopens with its lead") {
    Config c = cs_config(false);
    c.programs[0].steps = {{1, 120}};
    c.master.enabled = true;
    c.master.output = {"local", 8};
    c.master.lead_s = 1;
    c.master.lag_s = 1;
    gctest::Rig r(true, c);
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    const uint64_t t0 = r.clock.mono_ms();
    REQUIRE(r.start_program(1).err == Err::Ok);
    run_to(r, t0, 30);
    CHECK(r.on(1));
    CHECK(r.on(8));
    run_to(r, t0, 61.5);  // zone off at 61, master lag
    CHECK(!r.on(1));
    CHECK(r.on(8));
    run_to(r, t0, 100);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->phase() == Phase::Soak);
    run_to(r, t0, 181.5);  // soak over at 181: master first
    CHECK(r.on(8));
    CHECK(!r.on(1));
    run_to(r, t0, 200);
    CHECK(r.on(1));
    run_to(r, t0, 250);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->mode() == Mode::Manual);  // no supervisor fault (master without zone, cycle limit)
    CHECK(!r.ctl->alarms().blocking());
}

TEST("cycle&soak: runs are not mixed; manual starts are not split") {
    gctest::Rig r(true, cs_config(true));
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    const uint64_t t0 = r.clock.mono_ms();
    REQUIRE(r.start_program(1).err == Err::Ok);
    REQUIRE(r.start_zone(3, 30).err == Err::Ok);  // queued behind the program run
    run_to(r, t0, 140);
    CHECK_EQ(r.phys(), 0u);  // the program soaks; zone 3 still waits for the run to finish
    CHECK(r.ctl->phase() == Phase::Soak);
    run_to(r, t0, 395);
    CHECK(r.on(3));
    run_to(r, t0, 430);
    CHECK_EQ(r.phys(), 0u);
    // A manual start of a zone with cycles waters in one go.
    REQUIRE(r.start_zone(1, 150).err == Err::Ok);
    r.run_ms(140000);
    CHECK(r.on(1));
    r.run_ms(10000);
    CHECK(!r.on(1));
    CHECK_EQ(r.count_events(EventType::ZoneStarted, "manual"), 2);
}

TEST("cycle&soak: a configuration change is refused while the run soaks; STOP clears it") {
    gctest::Rig r(true, cs_config(true));
    REQUIRE(r.arm(Mode::Auto).err == Err::Ok);
    const uint64_t t0 = r.clock.mono_ms();
    REQUIRE(r.start_program(1).err == Err::Ok);
    run_to(r, t0, 140);
    REQUIRE(r.ctl->phase() == Phase::Soak);
    auto next = std::make_shared<Config>(cs_config(true));
    next->revision = r.ctl->config().revision + 1;
    Command c;
    c.type = CmdType::ApplyConfig;
    c.origin = Origin::Web;
    c.config = next;
    c.expected_revision = r.ctl->config().revision;
    CHECK(r.cmd(c).err == Err::Busy);
    // Switching to service mode while a run is pending is refused as well.
    CHECK(r.arm(Mode::Service).err == Err::Busy);
    r.stop_all();
    CHECK(r.ctl->phase() == Phase::Idle);
    CHECK(r.ctl->mode() == Mode::Disarmed);
    CHECK(snap(r).queue.empty());
    run_to(r, t0, 400);
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.cmd(c).err == Err::Ok);
}

TEST("cycle&soak: status shows the soak phase, its remaining time and the cycle of queued items") {
    gctest::Rig r(true, cs_config(true));
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    const uint64_t t0 = r.clock.mono_ms();
    REQUIRE(r.start_program(1).err == Err::Ok);
    run_to(r, t0, 140);
    StatusSnapshot s = snap(r);
    DeviceInfo info;
    Json j = status_json(s, r.clock.mono_ms(), info);
    REQUIRE(j);
    CHECK_EQ(std::string(cJSON_GetObjectItemCaseSensitive(j.get(), "phase")->valuestring), "soak");
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(j.get(), "phase_remaining_s")->valueint, 30);
    CHECK(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(j.get(), "current")));
    const cJSON* q = cJSON_GetObjectItemCaseSensitive(j.get(), "queue");
    REQUIRE(cJSON_GetArraySize(q) == 3);
    const cJSON* first = cJSON_GetArrayItem(q, 0);
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(first, "zone_id")->valueint, 1);
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(first, "cycle")->valueint, 2);
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(first, "cycles")->valueint, 3);
    // The program counts as running while it soaks (REST programs, MQTT program state).
    CHECK(program_in_progress(s, 1));
    Json progs = programs_json(s);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(progs.get(), 0), "running")));
    // Zone started events name the cycle.
    int named = 0;
    for (const Event& e : r.log.since(0, 100000))
        if (e.type == EventType::ZoneStarted && e.detail == "cycle 1/3") ++named;
    CHECK_EQ(named, 1);
}

TEST("cycle&soak: the power-loss record keeps the cycles; older records decode without them") {
    PowerState p;
    p.mode = Mode::Auto;
    RunItem it;
    it.zone_id = 2;
    it.program_id = 1;
    it.program_run = 4;
    it.duration_s = 60;
    it.cycle = 2;
    it.cycles = 3;
    it.soak_s = 600;
    it.interleave = true;
    p.queue.push_back(it);
    PowerState back;
    REQUIRE(decode_power_state(encode_power_state(p), back));
    REQUIRE(back.queue.size() == 1u);
    CHECK_EQ(back.queue[0].cycle, 2);
    CHECK_EQ(back.queue[0].cycles, 3);
    CHECK_EQ(back.queue[0].soak_s, 600u);
    CHECK(back.queue[0].interleave);
    // An item of an interleaved program without cycles keeps its flag too (resume picks the same order).
    PowerState plain;
    RunItem pi;
    pi.zone_id = 3;
    pi.program_id = 1;
    pi.program_run = 4;
    pi.duration_s = 30;
    pi.interleave = true;
    plain.queue.push_back(pi);
    PowerState plain_back;
    REQUIRE(decode_power_state(encode_power_state(plain), plain_back));
    CHECK(plain_back.queue[0].interleave);
    CHECK_EQ(plain_back.queue[0].cycles, 0);
    PowerState old;
    REQUIRE(decode_power_state(
        R"({"v":1,"mode":"auto","rev":1,"utc":0,"resumes":0,"pending":false,"op":0,"q":[{"z":1,"p":1,"r":1,"o":2,"d":60}]})",
        old));
    CHECK_EQ(old.queue[0].cycles, 0);
    CHECK_EQ(old.queue[0].soak_s, 0u);
    PowerState bad;
    CHECK(!decode_power_state(
        R"({"v":1,"mode":"auto","rev":1,"utc":0,"resumes":0,"pending":false,"op":0,"q":[{"z":1,"p":1,"r":1,"o":2,"d":60,"c":3,"n":2}]})",
        bad));
    CHECK(!decode_power_state(
        R"({"v":1,"mode":"auto","rev":1,"utc":0,"resumes":0,"pending":false,"op":0,"q":[{"z":1,"p":1,"r":1,"o":2,"d":60,"s":"x"}]})",
        bad));
}
