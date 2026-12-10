#include "gc/config.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

static Inventory inv8() {
    Inventory inv;
    inv.outputs.push_back({"local", 8, false});
    inv.inputs = 8;
    return inv;
}

static bool has_err(const Errors& e, const std::string& path, const std::string& code) {
    for (const auto& x : e)
        if (x.path == path && x.code == code) return true;
    return false;
}

TEST("config: defaults are valid and inert") {
    Config c = default_config(inv8());
    Errors e;
    CHECK(validate_config(c, inv8(), e));
    CHECK(c.zones.empty());
    CHECK(c.programs.empty());
    CHECK_EQ(c.inputs.size(), size_t(8));
    CHECK_EQ(c.limits.zone_max_s, 1800u);
    CHECK_EQ(c.limits.cycle_max_s, 7200u);
    CHECK_EQ(c.limits.gap_s, 2u);
    CHECK(!c.mqtt.enabled);
    CHECK(!c.mqtt.allow_arm);
}

TEST("config: JSON round trip") {
    Config c = gctest::base_config();
    c.master.enabled = true;
    c.master.output = {"local", 8};
    c.adjust_pct = 80;
    std::string text = config_to_json(c).dump();
    Config back;
    Errors e;
    REQUIRE(config_from_text(text, back, e));
    CHECK(validate_config(back, inv8(), e));
    CHECK_EQ(config_to_json(back).dump(), text);
    CHECK_EQ(back.programs[0].start_minutes[0], uint16_t(360));
    CHECK_EQ(back.programs[0].weekdays, uint8_t(0x7F));
    CHECK(back.master.output == (OutputRef{"local", 8}));
}

TEST("config: duplicate output and master conflict rejected") {
    Config c = gctest::base_config();
    c.zones[1].output = c.zones[0].output;
    Errors e;
    CHECK(!validate_config(c, inv8(), e));
    CHECK(has_err(e, "zones[1].output", "duplicate"));

    Config m = gctest::base_config();
    m.master.enabled = true;
    m.master.output = {"local", 1};
    e.clear();
    CHECK(!validate_config(m, inv8(), e));
    CHECK(has_err(e, "zones[0].output", "duplicate"));
}

TEST("config: unknown output, out of range limits, schema") {
    Config c = gctest::base_config();
    c.zones[0].output = {"local", 9};
    c.zones[1].output = {"modbus1", 1};
    c.zones[2].max_s = 4000;  // above limits.zone_max_s
    Errors e;
    CHECK(!validate_config(c, inv8(), e));
    CHECK(has_err(e, "zones[0].output", "unknown_ref"));
    CHECK(has_err(e, "zones[1].output", "unknown_ref"));
    CHECK(has_err(e, "zones[2].max_s", "range"));

    Config bad;
    e.clear();
    CHECK(!config_from_text("{\"schema_version\": 99}", bad, e));
    CHECK(has_err(e, "schema_version", "unsupported"));
    e.clear();
    CHECK(!config_from_text("{\"schema_version\": 1, \"limits\": {\"zone_max_s\": 999999}}", bad, e));
    CHECK(has_err(e, "limits.zone_max_s", "range"));
    e.clear();
    CHECK(!config_from_text("{not json", bad, e));
    CHECK(has_err(e, "", "json"));
    e.clear();
    CHECK(!config_from_text(std::string(kMaxConfigJson + 1, ' '), bad, e));
    CHECK(has_err(e, "", "too_large"));
}

TEST("config: program validation") {
    Config c = gctest::base_config();
    c.programs[0].steps.push_back({1, 10});  // zone repeated
    c.programs[0].steps.push_back({9, 10});  // unknown zone
    Errors e;
    CHECK(!validate_config(c, inv8(), e));
    CHECK(has_err(e, "programs[0].steps[2].zone_id", "duplicate"));
    CHECK(has_err(e, "programs[0].steps[3].zone_id", "unknown_ref"));

    Config t = gctest::base_config();
    t.limits.cycle_max_s = 300;
    t.zones[0].max_s = 300;
    t.zones[1].max_s = 300;
    t.programs[0].steps = {{1, 200}, {2, 200}};
    e.clear();
    CHECK(!validate_config(t, inv8(), e));
    CHECK(has_err(e, "programs[0].steps", "exceeds_cycle_limit"));

    Config p;
    e.clear();
    CHECK(!config_from_text(
        R"({"schema_version":1,"zones":[{"id":1,"name":"a","output":{"driver":"local","channel":1}}],)"
        R"("programs":[{"id":1,"name":"p","steps":[{"zone_id":1,"duration_s":10}],"start_times":["25:00"]}]})",
        p, e));
    CHECK(has_err(e, "programs[0].start_times", "format"));
    e.clear();
    CHECK(!config_from_text(
        R"({"schema_version":1,"programs":[{"id":1,"name":"p","steps":[{"zone_id":1,"duration_s":0}],"weekdays":[8]}]})",
        p, e));
    CHECK(has_err(e, "programs[0].steps[0].duration_s", "range"));
    CHECK(has_err(e, "programs[0].weekdays", "range"));
}

TEST("config: strings validated (length, control chars, UTF-8)") {
    Config p;
    Errors e;
    std::string longname(40, 'x');
    CHECK(!config_from_text(R"({"schema_version":1,"zones":[{"id":1,"name":")" + longname +
                                R"(","output":{"driver":"local","channel":1}}]})",
                            p, e));
    CHECK(has_err(e, "zones[0].name", "length"));
    e.clear();
    CHECK(!config_from_text(R"({"schema_version":1,"device_name":"a\u0001b"})", p, e));
    CHECK(has_err(e, "device_name", "format"));
    e.clear();
    CHECK(config_from_text(R"({"schema_version":1,"device_name":"Ogród <b>zażółć</b>"})", p, e));
    CHECK_EQ(p.device_name, std::string("Ogród <b>zażółć</b>"));
    CHECK(!utf8_valid(std::string("\xC3\x28")));
    CHECK(!utf8_valid(std::string("\xED\xA0\x80")));  // surrogate
}

TEST("config: network and mqtt validation") {
    Config c = gctest::base_config();
    c.network.dhcp = false;
    c.network.ip = "192.168.1.300";
    c.network.netmask = "255.255.255.0";
    c.network.hostname = "Bad_Host";
    c.mqtt.enabled = true;
    c.mqtt.host = "";
    c.mqtt.base_topic = "garden/#";
    Errors e;
    CHECK(!validate_config(c, inv8(), e));
    CHECK(has_err(e, "network.ip", "format"));
    CHECK(has_err(e, "network.hostname", "format"));
    CHECK(has_err(e, "mqtt.host", "format"));
    CHECK(has_err(e, "mqtt.base_topic", "format"));
}
