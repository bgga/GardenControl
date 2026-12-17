// Watering time adjustment: global x calendar month x zone (ADR-048).
#include "gc/config.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;
using gctest::Rig;

namespace {

Inventory inv8() {
    Inventory i;
    i.outputs.push_back({"local", 8, false});
    i.inputs = 8;
    return i;
}

bool has_err(const Errors& e, const std::string& path, const std::string& code) {
    for (const auto& f : e)
        if (f.path == path && f.code == code) return true;
    return false;
}

// Seconds zone 1 waters in one manual run of the program (base config: step 1 = 60 s).
int watered_s(Rig& r) {
    if (r.start_program(1).err != Err::Ok) return -1;
    int s = 0;
    while (r.on(1) && s < 1000) {
        r.run_ms(1000, 1000);
        ++s;
    }
    return s;
}

}  // namespace

TEST("adjust: global, month and zone are multiplied") {
    Config c = gctest::base_config();
    c.adjust_monthly.enabled = true;
    c.adjust_monthly.pct[5] = 150;  // June
    c.zones[0].adjust_pct = 50;
    CHECK_EQ(adjust_ppm(c, c.zones[0], 6), 750000u);
    CHECK_EQ(adjusted_step_seconds(c, c.zones[0], 60, 6), 45u);
    CHECK_EQ(adjusted_step_seconds(c, c.zones[0], 60, 7), 30u);  // July: 100 %
    CHECK_EQ(adjusted_step_seconds(c, c.zones[1], 60, 6), 90u);
    c.adjust_pct = 200;
    CHECK_EQ(adjusted_step_seconds(c, c.zones[0], 60, 6), 90u);
    CHECK_EQ(adjusted_step_seconds(c, c.zones[1], 120, 6), 300u);  // 360 s: the zone maximum still holds
    c.adjust_monthly.enabled = false;
    CHECK_EQ(adjusted_step_seconds(c, c.zones[0], 60, 6), 60u);
}

TEST("adjust: a program run uses the local month of its start") {
    Config c = gctest::base_config();
    c.programs[0].steps = {{1, 60}};
    c.adjust_monthly.enabled = true;
    c.adjust_monthly.pct[4] = 50;   // May
    c.adjust_monthly.pct[5] = 150;  // June
    Rig june(true, c);
    june.arm();
    CHECK_EQ(watered_s(june), 90);
    Rig r(true, c);
    r.clock.set_wall(gctest::kMonday0500Local - 5 * 3600 - 60);  // May 31st, 23:59 local
    r.boot();
    r.arm();
    CHECK_EQ(watered_s(r), 30);
    Rig night(true, c);
    night.clock.set_wall(gctest::kMonday0500Local - 5 * 3600 + 60);  // June 1st, 00:01 local (May 31st in UTC)
    night.boot();
    night.arm();
    CHECK_EQ(watered_s(night), 90);
}

TEST("adjust: without a clock the month counts as 100 % and the history says so") {
    Config c = gctest::base_config();
    c.programs[0].steps = {{1, 60}};
    c.adjust_monthly.enabled = true;
    c.adjust_monthly.pct.fill(10);
    c.zones[0].adjust_pct = 50;
    Rig r(false, c);
    r.arm();
    CHECK_EQ(watered_s(r), 30);
    CHECK_EQ(r.count_events(EventType::Info, "adjust_month_unknown"), 1);
}

TEST("adjust: 0 % skips the step, manual zone starts are not adjusted") {
    Config c = gctest::base_config();
    c.zones[0].adjust_pct = 0;
    Rig r(true, c);
    r.arm();
    REQUIRE(r.start_program(1).err == Err::Ok);
    CHECK(!r.on(1));
    CHECK(r.on(2));
    CHECK_EQ(r.count_events(EventType::Info, "step_skipped_adjust"), 1);
    r.stop_all();
    r.arm();
    r.run_ms(5000);
    REQUIRE(r.start_zone(1, 40).err == Err::Ok);
    r.run_ms(39000);
    CHECK(r.on(1));
}

TEST("adjust: the cycle limit must hold in the highest month") {
    Config c = gctest::base_config();
    c.limits.zone_max_s = 300;
    c.limits.cycle_max_s = 400;
    c.programs[0].steps = {{1, 150}, {2, 150}};  // 302 s
    c.adjust_monthly.enabled = true;
    Errors e;
    CHECK(validate_config(c, inv8(), e));
    c.adjust_monthly.pct[6] = 140;  // July: 210 + 2 + 210 > 400
    CHECK(!validate_config(c, inv8(), e));
    CHECK(has_err(e, "programs[0].steps", "exceeds_cycle_limit"));
    c.adjust_monthly.enabled = false;
    e.clear();
    CHECK(validate_config(c, inv8(), e));
}

TEST("adjust: the queue limit counts the cycles of the highest month") {
    Config c = gctest::base_config();
    c.limits.zone_max_s = 3600;
    c.limits.cycle_max_s = 14400;
    c.zones[0].max_s = 3600;
    c.zones[0].cycle_s = 60;
    c.zones[0].soak_s = 60;
    c.programs[0].steps = {{1, 1800}};  // 30 cycles
    c.adjust_monthly.enabled = true;
    Errors e;
    CHECK(validate_config(c, inv8(), e));
    c.adjust_monthly.pct[6] = 120;  // 36 cycles
    CHECK(!validate_config(c, inv8(), e));
    CHECK(has_err(e, "programs[0].steps", "too_many_cycles"));
}

TEST("adjust: configuration round trip, defaults and validation") {
    Config c = gctest::base_config();
    c.adjust_monthly.enabled = true;
    c.adjust_monthly.pct[0] = 0;
    c.adjust_monthly.pct[6] = 130;
    c.zones[1].adjust_pct = 80;
    const std::string text = config_to_json(c).dump();
    Config back;
    Errors e;
    REQUIRE(config_from_text(text, back, e));
    CHECK_EQ(config_to_json(back).dump(), text);

    Config old;
    REQUIRE(config_from_text(
        R"({"schema_version":1,"zones":[{"id":1,"name":"a","output":{"driver":"local","channel":1}}]})", old, e));
    CHECK(!old.adjust_monthly.enabled);
    CHECK_EQ(old.adjust_monthly.pct[11], uint8_t(100));
    CHECK_EQ(old.zones[0].adjust_pct, 100);

    Config bad;
    CHECK(!config_from_text(R"({"schema_version":1,"adjust_monthly":{"enabled":true,"pct":[100,100]}})", bad, e));
    CHECK(has_err(e, "adjust_monthly.pct", "length"));
    e.clear();
    CHECK(!config_from_text(
        R"({"schema_version":1,"adjust_monthly":{"pct":[100,201,100,100,100,100,100,100,100,100,100,-1]}})", bad, e));
    CHECK(has_err(e, "adjust_monthly.pct[1]", "range"));
    CHECK(has_err(e, "adjust_monthly.pct[11]", "range"));
}
