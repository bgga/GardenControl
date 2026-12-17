// Watering-day rules and season (ADR-047).
#include "gc/config.hpp"
#include "gc/scheduler.hpp"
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

int32_t day_of(int y, int m, int d) { return static_cast<int32_t>(days_from_civil(y, m, d)); }

bool has_err(const Errors& e, const std::string& path, const std::string& code) {
    for (const auto& f : e)
        if (f.path == path && f.code == code) return true;
    return false;
}

PosixTz warsaw() {
    PosixTz tz;
    parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0/3", tz);
    return tz;
}

Program daily_at_six() {
    Program p;
    p.id = 1;
    p.enabled = true;
    p.weekdays = 0x7F;
    p.start_minutes = {6 * 60};
    return p;
}

// Local date of the next run after `now`, as YYYYMMDD (0 = none).
int next_date(const Program& p, int64_t now) {
    int64_t t = 0;
    if (!Scheduler::next_run(p, warsaw(), now, t)) return 0;
    CivilTime c = to_local(warsaw(), t);
    return c.year * 10000 + c.month * 100 + c.day;
}

int64_t noon(int y, int m, int d) { return days_from_civil(y, m, d) * 86400 + 11 * 3600; }

// Days with a start in `days` local days from Monday 2026-06-01, as a bit mask (bit 0 = June 1st).
uint32_t fired_days(Config c, int days) {
    c.programs[0].steps = {{1, 30}};
    Rig r(true, c);
    r.arm(Mode::Auto);
    uint32_t mask = 0;
    for (int d = 0; d < days; ++d) {
        const int before = r.count_events(EventType::ProgramQueued);
        r.run_ms(86400000ull, 10000);
        if (r.count_events(EventType::ProgramQueued) > before) mask |= 1u << d;
    }
    return mask;
}

}  // namespace

TEST("day rule: interval counts from its start date, not before it") {
    Config c = gctest::base_config();
    c.programs[0].day_rule = DayRule::Interval;
    c.programs[0].weekdays = 0;  // ignored by this rule
    c.programs[0].interval_days = 3;
    c.programs[0].interval_start = day_of(2026, 6, 2);
    CHECK_EQ(fired_days(c, 9), uint32_t(0b010010010));  // June 2, 5, 8
    c.programs[0].interval_start = day_of(2026, 5, 1);  // 31 days earlier: June 3, 6, 9
    CHECK_EQ(fired_days(c, 9), uint32_t(0b100100100));
}

TEST("day rule: interval keeps its rhythm across months, a leap day and DST changes") {
    Program p = daily_at_six();
    p.day_rule = DayRule::Interval;
    p.interval_days = 2;
    p.interval_start = day_of(2028, 2, 27);
    CHECK_EQ(next_date(p, noon(2028, 2, 27)), 20280229);
    CHECK_EQ(next_date(p, noon(2028, 2, 29)), 20280302);
    CHECK_EQ(next_date(p, noon(2028, 3, 25)), 20280326);  // DST starts that night
    CHECK_EQ(next_date(p, noon(2028, 10, 28)), 20281030);
}

TEST("day rule: odd and even days of the month") {
    Config c = gctest::base_config();
    c.programs[0].day_rule = DayRule::Odd;
    CHECK_EQ(fired_days(c, 6), uint32_t(0b010101));  // June 1, 3, 5
    c.programs[0].day_rule = DayRule::Even;
    CHECK_EQ(fired_days(c, 6), uint32_t(0b101010));
    Program p = daily_at_six();
    p.day_rule = DayRule::Odd;
    CHECK_EQ(next_date(p, noon(2026, 7, 31)), 20260801);  // 31st, then the 1st: two days in a row
    p.day_rule = DayRule::Even;
    CHECK_EQ(next_date(p, noon(2026, 7, 30)), 20260802);
}

TEST("season: both ends included, every year") {
    Program p = daily_at_six();
    p.season_from = 501;
    p.season_to = 930;
    CHECK_EQ(next_date(p, noon(2026, 12, 17)), 20270501);
    CHECK_EQ(next_date(p, noon(2027, 4, 30)), 20270501);
    CHECK_EQ(next_date(p, noon(2027, 9, 29)), 20270930);
    CHECK_EQ(next_date(p, noon(2027, 9, 30)), 20280501);
    p.weekdays = 0x01;  // the first Monday inside the season
    CHECK_EQ(next_date(p, noon(2026, 12, 17)), 20270503);
}

TEST("season: may span the new year; a single day works") {
    Program p = daily_at_six();
    p.season_from = 1101;
    p.season_to = 228;
    CHECK_EQ(next_date(p, noon(2026, 12, 31)), 20270101);
    CHECK_EQ(next_date(p, noon(2027, 2, 28)), 20271101);
    CHECK_EQ(next_date(p, noon(2028, 2, 28)), 20281101);  // leap year: the 29th is outside
    p.season_from = p.season_to = 1224;
    CHECK_EQ(next_date(p, noon(2026, 12, 23)), 20261224);
    CHECK_EQ(next_date(p, noon(2026, 12, 24)), 20271224);
}

TEST("season: out of season nothing starts by schedule, a manual start still works") {
    Config c = gctest::base_config();  // the rig starts on June 1st
    c.programs[0].season_from = 701;
    c.programs[0].season_to = 831;
    CHECK_EQ(fired_days(c, 3), 0u);
    Rig r(true, c);
    r.arm(Mode::Auto);
    CHECK(r.start_program(1).err == Err::Ok);
    CHECK(r.on(1));
    c.programs[0].season_from = 602;
    CHECK_EQ(fired_days(c, 3), uint32_t(0b110));
}

TEST("next run: none when the rule never matches") {
    Program p = daily_at_six();
    p.weekdays = 0;
    CHECK_EQ(next_date(p, noon(2026, 6, 1)), 0);
    p.day_rule = DayRule::Interval;
    p.interval_days = 2;
    p.interval_start = day_of(2028, 6, 1);  // more than a year ahead
    CHECK_EQ(next_date(p, noon(2026, 6, 1)), 0);
}

TEST("config: day rule and season round trip, defaults for older configurations") {
    Config c = gctest::base_config();
    c.programs[0].day_rule = DayRule::Interval;
    c.programs[0].interval_days = 3;
    c.programs[0].interval_start = day_of(2026, 12, 17);
    c.programs[0].season_from = 501;
    c.programs[0].season_to = 930;
    const std::string text = config_to_json(c).dump();
    CHECK(text.find("\"interval_start\":\"2026-12-17\"") != std::string::npos);
    CHECK(text.find("\"season_from\":\"05-01\"") != std::string::npos);
    Config back;
    Errors e;
    REQUIRE(config_from_text(text, back, e));
    CHECK(validate_config(back, inv8(), e));
    CHECK_EQ(config_to_json(back).dump(), text);

    Config old;
    REQUIRE(config_from_text(R"({"schema_version":1,"programs":[{"id":1,"name":"p","steps":[],"weekdays":[1]}]})", old, e));
    CHECK(old.programs[0].day_rule == DayRule::Weekdays);
    CHECK_EQ(old.programs[0].season_from, uint16_t(0));
}

TEST("config: day rule and season validation") {
    const auto parse = [](const std::string& fields, Errors& e) {
        Config c;
        return config_from_text(R"({"schema_version":1,"programs":[{"id":1,"name":"p","steps":[],)" + fields + "}]}", c, e);
    };
    Errors e;
    CHECK(!parse(R"("day_rule":"weekly")", e));
    CHECK(has_err(e, "programs[0].day_rule", "unsupported"));
    for (const char* bad : {"2027-02-29", "2026-13-01", "2026-1-1", "1999-01-01", "2026-04-31", "2026/01/01"}) {
        e.clear();
        CHECK(!parse(std::string(R"("interval_start":")") + bad + "\"", e));
        CHECK(!e.empty() && e[0].path == "programs[0].interval_start");
    }
    for (const char* bad : {"5-1", "13-01", "04-31", "00-10", "05-00", "05_01"}) {
        e.clear();
        CHECK(!parse(std::string(R"("season_from":")") + bad + "\"", e));
        CHECK(has_err(e, "programs[0].season_from", "format"));
    }
    e.clear();
    CHECK(!parse(R"("interval_days":1)", e));
    CHECK(has_err(e, "programs[0].interval_days", "range"));

    Config c = gctest::base_config();
    c.programs[0].day_rule = DayRule::Interval;  // no start date
    c.programs[0].season_from = 501;             // no end
    e.clear();
    CHECK(!validate_config(c, inv8(), e));
    CHECK(has_err(e, "programs[0].interval_start", "required"));
    CHECK(has_err(e, "programs[0].season_to", "required"));
}
