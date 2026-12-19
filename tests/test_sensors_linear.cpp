// Configurable 4-20 mA transmitters (ADR-057): profiles and scaling, states at the edges of the loop, validation,
// smoothing and alarms once per sample, protection against older clients, MQTT and Home Assistant.
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>

#include "engine_rig.hpp"
#include "gc/fake_modbus.hpp"
#include "gc/mqtt_bridge.hpp"
#include "gc/sensor_monitor.hpp"
#include "testing.hpp"

using namespace gc;
using gctest::EngineRig;

namespace {

struct Port : IRs485Port {
    FakeAnalog8Slave slave{2};
    bool open(uint32_t, Rs485Parity) override { return true; }
    void close() override {}
    size_t transact(const uint8_t* q, size_t n, uint8_t* r, size_t cap, uint32_t t) override {
        return slave.transact(q, n, r, cap, t);
    }
};

const std::string kProbe =
    "{\"id\":2,\"name\":\"Soil\",\"type\":\"soil_moisture\",\"module\":2,\"channel\":2,\"value_4ma\":0,\"value_20ma\":100}";
const std::string kPressure = "{\"id\":1,\"name\":\"Water\",\"type\":\"pressure\",\"module\":2,\"channel\":1,\"max_mbar\":16000}";

// `base` with the fields of `changed` replaced; a null value removes the field.
std::string with(const std::string& base, const std::string& changed) {
    Json b = Json::parse(base), over = Json::parse("{" + changed + "}");
    const cJSON* f;
    cJSON_ArrayForEach(f, over.get()) {
        cJSON_DeleteItemFromObjectCaseSensitive(b.get(), f->string);
        if (!cJSON_IsNull(f)) cJSON_AddItemToObject(b.get(), f->string, cJSON_Duplicate(f, 1));
    }
    return b.dump();
}
std::string generic(const std::string& changed = "\"x\":null") {
    return with(with(kProbe, "\"type\":\"generic_linear\",\"unit\":\"ppm\""), changed);
}

std::string config_text(const std::string& sensors) {
    return "{\"schema_version\":1,\"zones\":[{\"id\":1,\"name\":\"A\",\"output\":{\"driver\":\"local\",\"channel\":1}},"
           "{\"id\":4,\"name\":\"B\",\"output\":{\"driver\":\"local\",\"channel\":2}}],"
           "\"rs485\":{\"enabled\":true,\"modules\":[{\"address\":2,\"name\":\"M\",\"type\":\"analog8\"}]},\"sensors\":[" + sensors + "]}";
}
Inventory inventory() {
    Inventory inv;
    inv.outputs.push_back({"local", 8, false, false});
    inv.inputs = 8;
    return inv;
}
// "" = valid, otherwise "path code" of the first error.
std::string check(const std::string& sensors, Config* out = nullptr) {
    Config c;
    Errors e;
    if (config_from_text(config_text(sensors), c, e)) validate_config(c, inventory(), e);
    if (out) *out = c;
    return e.empty() ? "" : e[0].path + " " + e[0].code;
}
SensorCfg sensor(const std::string& text) {
    Config c;
    CHECK_EQ(check(text, &c), "");
    return c.sensors.empty() ? SensorCfg() : c.sensors[0];
}
double value_at(const std::string& text, int ua) {
    const SensorCfg s = sensor(text);
    return counts_to_units(s.type, sensor_value(s, static_cast<uint16_t>(ua)));
}
std::string scale(const char* type, double v4, double v20) {
    return with(kProbe, std::string("\"type\":\"") + type + "\",\"value_4ma\":" + std::to_string(v4) + ",\"value_20ma\":" + std::to_string(v20));
}
bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

// Bus, monitor and engine together, all driven by hand.
struct Watch {
    Port port;
    std::unique_ptr<Rs485Manager> bus;
    std::unique_ptr<SensorMonitor> mon;
    std::unique_ptr<EngineRig> r;

    explicit Watch(const std::string& sensors) {
        Config c;
        CHECK_EQ(check(sensors, &c), "");
        c.revision = 0;
        r.reset(new EngineRig(c, true, 512, [this](EngineRig& rig, ApiHooks& h) {
            bus.reset(new Rs485Manager(port, rig.clock));
            mon.reset(new SensorMonitor(*bus, rig.engine.bus()));
            h.rs485 = bus.get();
            h.sensors = mon.get();
            h.config_applied = [this](const Config&, const Config& after) {
                bus->configure(after.rs485);
                mon->configure(after.sensors);
            };
        }));
        bus->configure(c.rs485);
        mon->configure(c.sensors);
    }
    void poll(uint64_t ms = 1000) {
        r->clock.advance_ms(ms);
        bus->run_once();
        for (int i = 0; i < 6; ++i) mon->tick();  // as the worker between two polls: one alarm command at a time
    }
    SensorReading at(int channel, int ua, uint64_t ms = 1000) {
        port.slave.set_value(static_cast<uint8_t>(channel), static_cast<uint16_t>(ua));
        poll(ms);
        return reading(static_cast<uint8_t>(channel));
    }
    SensorReading reading(uint8_t channel) const {
        for (const SensorView& v : mon->read())
            if (v.cfg.channel == channel) return v.reading;
        return SensorReading();
    }
    double value(uint8_t channel) const {
        for (const SensorView& v : mon->read())
            if (v.cfg.channel == channel && v.reading.has_value) return counts_to_units(v.cfg.type, v.reading.value);
        return std::numeric_limits<double>::quiet_NaN();
    }
    size_t events(EventType t) const {
        r->snap();  // the engine thread takes the commands over
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        size_t n = 0;
        for (const Event& e : r->log.since(0, 512)) n += e.type == t && e.code.compare(0, 7, "sensor_") == 0;
        return n;
    }
    std::string alarms() const {  // "code detail" of the active ones
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        std::string s;
        for (const Alarm& a : r->snap()->alarms)
            if (a.active && a.code.compare(0, 7, "sensor_") == 0) s += (s.empty() ? "" : "|") + a.code + " " + a.detail;
        return s;
    }
    HttpResponse put(const std::function<void(cJSON*)>& edit) {
        Json cfg = Json::parse(r->get("/api/v1/config").body);
        cJSON* c = cJSON_GetObjectItemCaseSensitive(cfg.get(), "config");
        edit(c);
        return r->req("PUT", "/api/v1/config",
                      "{\"expected_revision\":" + gctest::jstr(r->get("/api/v1/config").body, "revision") + ",\"config\":" + json_dump(c) + "}");
    }
    HttpResponse put_sensors(const std::string& sensors) {
        return put([&](cJSON* c) { cJSON_ReplaceItemInObjectCaseSensitive(c, "sensors", cJSON_Parse(("[" + sensors + "]").c_str())); });
    }
};

}  // namespace

TEST("linear: the reference values of the task") {
    CHECK(near(value_at(kProbe, 4000), 0));
    CHECK(near(value_at(kProbe, 12000), 50));
    CHECK(near(value_at(kProbe, 16000), 75));
    CHECK(near(value_at(scale("soil_temperature", -30, 70), 8000), -5));
    CHECK(near(value_at(scale("valve_current", 0, 2), 12000), 1.0));  // measured amperes, not the 12 mA of the loop
    CHECK(near(value_at(generic("\"value_4ma\":100,\"value_20ma\":0,\"offset\":2"), 8000), 77));
}

TEST("linear: negative and fractional values, precision and extremes") {
    CHECK(near(value_at(scale("ph", 0, 14), 11429), 6.500375));
    CHECK(near(value_at(scale("valve_current", 0, 2), 4001), 0.000125));  // 1 uA of the loop is not lost
    CHECK(near(value_at(with(scale("soil_temperature", -30.5, 70.25), "\"offset\":-0.75"), 4000), -31.25));
    CHECK(near(value_at(with(kProbe, "\"offset\":-1.5"), 3600), -4.0));   // below 4 mA the line goes on, not clamped
    const std::string wide = generic("\"value_4ma\":-1000000,\"value_20ma\":1000000,\"offset\":1000000");
    CHECK(near(value_at(wide, 20000), 2000000));
    CHECK(near(value_at(wide, 4000), 0));
    const int64_t cap = static_cast<int64_t>(kMaxSensorValue) * 1000000;
    CHECK(scale_current(-cap, cap, 0, 65535) > 0);  // the largest raw value of the register does not overflow either
    CHECK(scale_current(cap, -cap, 0, 65535) < 0);
    for (int i = 0; i < kSensorTypes; ++i) {
        const SensorProfile& p = sensor_profile(static_cast<SensorType>(i));
        CHECK(sensor_profile(std::string(p.id)) == &p);
        CHECK(std::string(p.id).size() <= 16);
        CHECK(p.example_4ma < p.example_20ma);
        CHECK(!p.unit || std::string(p.unit).size() <= static_cast<size_t>(kMaxUnitLen));
    }
    CHECK(sensor_profile(std::string("flow")) == nullptr);
}

TEST("linear: the edges of the loop in both current ranges of the module") {
    Watch w(kProbe);
    struct Edge { int ua; SensorState state; double value; };
    for (const Edge& e : {Edge{3599, SensorState::Open, 0}, {3600, SensorState::Ok, -2.5}, {3999, SensorState::Ok, -0.00625},
                          {4000, SensorState::Ok, 0}, {19999, SensorState::Ok, 99.99375}, {20000, SensorState::Saturated, 100}}) {
        const SensorReading r = w.at(2, e.ua);
        CHECK(r.state == e.state);
        CHECK_EQ(r.current_ua, static_cast<uint16_t>(e.ua));
        CHECK_EQ(r.has_value, e.state != SensorState::Open);
        if (r.has_value) CHECK(near(w.value(2), e.value));
    }
    const std::string full = w.r->get("/api/v1/status").body;
    CHECK(full.find("\"type\":\"soil_moisture\",\"state\":\"saturated\",\"current_ua\":20000,\"age_ms\":0,\"quality\":\"limit\","
                    "\"value\":100,\"unit\":\"% VWC\",\"decimals\":1}") != std::string::npos);
    CHECK(full.find("mbar") == std::string::npos);
    // 4-20 mA range: the module cannot report less than 4 mA, so the start of the scale may be a broken wire.
    w.port.slave.set_range(2, 3);
    CHECK(w.at(2, 4000, Rs485Manager::kInfoMs).state == SensorState::RangeFloor);
    CHECK(!w.reading(2).has_value);
    CHECK(w.at(2, 0).state == SensorState::RangeFloor);  // what a broken wire looks like there
    CHECK(w.at(2, 4001).state == SensorState::Ok);
    CHECK(w.at(2, 20000).state == SensorState::Saturated);
    w.port.slave.set_range(2, 1);
    CHECK(w.at(2, 4000, Rs485Manager::kInfoMs).state == SensorState::WrongRange);
}

TEST("linear: one read of the module serves all its sensors and all readers") {
    std::string eight;
    for (int i = 1; i <= 8; ++i)
        eight += std::string(i > 1 ? "," : "") + generic("\"id\":" + std::to_string(i) + ",\"channel\":" + std::to_string(i));
    Watch w(eight);
    w.poll();
    const uint32_t before = w.bus->status().stats.requests;
    for (int i = 0; i < 5; ++i) w.r->get("/api/v1/status");
    w.poll();
    CHECK_EQ(w.bus->status().stats.requests, before + 1);
    CHECK_EQ(w.mon->read().size(), 8u);
}

TEST("linear: configuration is validated in the firmware") {
    CHECK_EQ(check(kPressure + "," + kProbe + "," + generic("\"id\":3,\"channel\":3")), "");
    const auto bad = [](const std::string& sensor, const char* want) { CHECK_EQ(check(sensor), want); };
    bad(kProbe + "," + with(kProbe, "\"channel\":3"), "sensors[1].id duplicate");
    bad(kProbe + "," + with(kProbe, "\"id\":3"), "sensors[1].channel duplicate");
    bad(with(kProbe, "\"module\":3"), "sensors[0].module unknown_ref");
    bad(with(kProbe, "\"channel\":9"), "sensors[0].channel range");
    bad(with(kProbe, "\"channel\":0"), "sensors[0].channel range");
    bad(with(kProbe, "\"value_20ma\":0"), "sensors[0].value_20ma equal_ends");
    bad(with(kProbe, "\"value_20ma\":0.0000001"), "sensors[0].value_20ma equal_ends");  // equal at the resolution
    bad(with(kProbe, "\"value_20ma\":-1"), "sensors[0].value_20ma descending");
    CHECK_EQ(check(generic("\"value_20ma\":-1")), "");
    bad(with(kProbe, "\"value_20ma\":null"), "sensors[0].value_20ma required");
    bad(with(kProbe, "\"value_4ma\":null"), "sensors[0].value_4ma required");
    bad(with(kProbe, "\"value_20ma\":1000001"), "sensors[0].value_20ma range");
    bad(kProbe.substr(0, kProbe.rfind("100")) + "1e999}", "sensors[0].value_20ma range");  // infinity
    bad(with(kProbe, "\"value_4ma\":\"0\""), "sensors[0].value_4ma type");
    bad(with(kProbe, "\"offset\":-1000001"), "sensors[0].offset range");
    bad(with(kProbe, "\"unit\":\"%\""), "sensors[0].unit unit_mismatch");
    CHECK_EQ(check(with(kProbe, "\"unit\":\"% VWC\"")), "");
    bad(generic("\"unit\":null"), "sensors[0].unit required");
    bad(generic("\"unit\":\"\""), "sensors[0].unit length");
    bad(generic("\"unit\":\"12345678901234567\""), "sensors[0].unit length");
    bad(generic("\"unit\":\"a\\nb\""), "sensors[0].unit format");
    bad(with(kProbe, "\"name\":\"123456789012345678901234567890123\""), "sensors[0].name length");
    bad(with(kProbe, "\"decimals\":5"), "sensors[0].decimals range");
    bad(with(kProbe, "\"filter_s\":601"), "sensors[0].filter_s range");
    bad(with(kProbe, "\"max_age_s\":1"), "sensors[0].max_age_s range");
    bad(with(kProbe, "\"zones\":[2]"), "sensors[0].zones unknown_ref");
    bad(with(kProbe, "\"zones\":[4,4]"), "sensors[0].zones duplicate");
    bad(with(kProbe, "\"zones\":1"), "sensors[0].zones type");
    bad(with(kProbe, "\"zones\":[1.5]"), "sensors[0].zones range");
    // one notation per type
    bad(with(kProbe, "\"max_mbar\":100"), "sensors[0].max_mbar unsupported");
    bad(with(kPressure, "\"value_20ma\":16"), "sensors[0].value_20ma unsupported");
    // alarm limits
    const std::string band = "\"alarm_low\":20,\"alarm_high\":80";
    CHECK_EQ(check(with(kProbe, band + ",\"alarm_hysteresis\":2")), "");
    bad(with(kProbe, band), "sensors[0].alarm_hysteresis range");  // without one every tremble is a new alarm
    bad(with(kProbe, band + ",\"alarm_hysteresis\":0.05"), "sensors[0].alarm_hysteresis range");
    bad(with(kProbe, band + ",\"alarm_hysteresis\":60"), "sensors[0].alarm_hysteresis range");
    bad(with(kProbe, "\"alarm_low\":95,\"alarm_hysteresis\":10"), "sensors[0].alarm_hysteresis range");  // could never end
    bad(with(kProbe, "\"alarm_low\":80,\"alarm_high\":20,\"alarm_hysteresis\":2"), "sensors[0].alarm_high below_low");
    bad(with(kProbe, "\"alarm_high\":100,\"alarm_hysteresis\":2"), "sensors[0].alarm_high outside_scale");
    bad(with(kProbe, "\"alarm_low\":-1,\"alarm_hysteresis\":2"), "sensors[0].alarm_low outside_scale");
    bad(with(kPressure, "\"alarm_high\":20,\"alarm_hysteresis\":1"), "sensors[0].alarm_high outside_scale");
    CHECK_EQ(check(with(kPressure, "\"alarm_high\":6.5,\"alarm_hysteresis\":0.2")), "");
    std::string many;
    for (int i = 0; i <= kMaxSensors; ++i) many += std::string(i ? "," : "") + with(kProbe, "\"id\":" + std::to_string(i + 1));
    bad(many, "sensors too_many");
}

TEST("linear: round trip keeps every setting, defaults are not written") {
    Config c;
    const std::string full = generic("\"name\":\"CO\xe2\x82\x82\",\"enabled\":false,\"value_4ma\":-0.1,\"value_20ma\":1234.567891,\"offset\":0.3,"
                                     "\"unit\":\"\xc2\xb5S\",\"decimals\":3,\"filter_s\":30,\"max_age_s\":60,\"alarm_low\":0.5,"
                                     "\"alarm_high\":900.25,\"alarm_hysteresis\":5,\"zones\":[4,1]");
    CHECK_EQ(check(full, &c), "");
    const std::string once = config_to_json(c).dump();
    Config back;
    Errors e;
    CHECK(config_from_text(once, back, e));
    CHECK_EQ(config_to_json(back).dump(), once);
    CHECK(once.find("\"value_4ma\":-0.1,\"value_20ma\":1234.567891,\"offset\":0.3,\"unit\":\"\xc2\xb5S\",\"decimals\":3,\"filter_s\":30,"
                    "\"max_age_s\":60,\"alarm_low\":0.5,\"alarm_high\":900.25,\"alarm_hysteresis\":5,\"zones\":[4,1]}") != std::string::npos);
    CHECK_EQ(check(kProbe, &c), "");
    CHECK(config_to_json(c).dump().find("\"sensor_schema\":2,\"sensors\":[{\"id\":2,\"name\":\"Soil\",\"enabled\":true,\"type\":\"soil_moisture\","
                                        "\"module\":2,\"channel\":2,\"value_4ma\":0,\"value_20ma\":100,\"offset\":0,\"unit\":\"% VWC\"}]") !=
          std::string::npos);
}

TEST("linear: the example of the documentation is valid") {
    std::ifstream in(std::string(GC_EXAMPLES_DIR) + "/sensors.json");
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(text.find('{') != std::string::npos);
    text.insert(text.find('{') + 1, "\"schema_version\":1,\"zones\":[{\"id\":3,\"name\":\"Z\",\"output\":{\"driver\":\"local\",\"channel\":1}}],");
    Config c;
    Errors e;
    CHECK(config_from_text(text, c, e));
    CHECK(validate_config(c, inventory(), e));
    for (const FieldError& f : e) std::fprintf(stderr, "    %s %s\n", f.path.c_str(), f.code.c_str());
    CHECK_EQ(c.sensors.size(), 5u);
}

TEST("linear: the filter moves once per sample, whoever reads, and never across a fault") {
    Watch w(with(kProbe, "\"filter_s\":9"));
    w.at(2, 4000);
    CHECK(near(w.value(2), 0));  // starts at the first sample
    w.at(2, 20000 - 1600);       // 90 %, 1 s later: a step of 1/(9+1)
    CHECK(near(w.value(2), 9));
    const auto shown = [&w] {
        const std::string b = w.r->get("/api/v1/status").body;
        return b.substr(b.find("\"sensors\":"));
    };
    const std::string one = shown();
    for (int i = 0; i < 20; ++i) {
        w.r->get("/api/v1/status");
        w.r->get("/api/v1/rs485");
        w.mon->read();
        w.mon->tick();
    }
    CHECK(near(w.value(2), 9));
    CHECK_EQ(shown(), one);
    w.poll();
    CHECK(near(w.value(2), 17.1));
    CHECK_EQ(w.reading(2).current_ua, 18400u);  // the raw signal is not smoothed
    for (int i = 0; i < 200; ++i) w.poll();
    CHECK(std::fabs(w.value(2) - 90) < 1e-5);  // reaches the value, no rounding trap
    w.at(2, 0);
    CHECK(w.reading(2).state == SensorState::Open);
    CHECK(std::isnan(w.value(2)));
    w.at(2, 8000);
    CHECK(near(w.value(2), 25));  // starts again, nothing left of the 90 %
    // A new scale or input starts it again, a new name does not.
    w.at(2, 12000);
    CHECK(near(w.value(2), 27.5));
    CHECK_EQ(w.put_sensors(with(kProbe, "\"filter_s\":9,\"name\":\"Renamed\"")).status, 200);
    CHECK(near(w.value(2), 27.5));
    CHECK_EQ(w.put_sensors(with(kProbe, "\"filter_s\":9,\"value_20ma\":50")).status, 200);
    w.mon->tick();
    CHECK(near(w.value(2), 25));
    w.port.slave.set_value(3, 16000);
    CHECK_EQ(w.put_sensors(with(kProbe, "\"filter_s\":9,\"channel\":3")).status, 200);
    w.poll();
    CHECK(near(w.value(3), 75));
}

TEST("linear: an alarm is raised once, ends by its hysteresis and survives silence") {
    Watch w(with(kProbe, "\"alarm_low\":20,\"alarm_high\":80,\"alarm_hysteresis\":5"));
    const auto pct = [&w](double v) { return w.at(2, 4000 + static_cast<int>(std::lround(v * 160))); };
    pct(50);
    CHECK_EQ(w.alarms(), "");
    pct(20);  // the limit itself is still fine
    CHECK_EQ(w.alarms(), "");
    CHECK(pct(19).alarm == SensorAlarm::Low);
    CHECK_EQ(w.alarms(), "sensor_low #2 Soil");
    for (int i = 0; i < 5; ++i) {
        pct(18 + i);  // noise below the end of the hysteresis
        w.r->get("/api/v1/status");
    }
    CHECK_EQ(w.events(EventType::AlarmRaised), 1u);
    CHECK(w.r->get("/api/v1/status").body.find("\"alarm\":\"low\"") != std::string::npos);
    // The module is gone and comes back: neither a return to normal nor a new alarm.
    w.port.slave.set_offline(true);
    for (int i = 0; i < 5; ++i) w.poll();
    CHECK(w.reading(2).state == SensorState::Offline);
    CHECK_EQ(w.alarms(), "sensor_low #2 Soil");
    w.port.slave.set_offline(false);
    w.at(2, 0, 5000);  // and then the wire breaks
    CHECK(w.reading(2).state == SensorState::Open);
    CHECK_EQ(w.alarms(), "sensor_low #2 Soil");
    pct(19);
    CHECK_EQ(w.events(EventType::AlarmRaised), 1u);
    CHECK_EQ(w.events(EventType::AlarmCleared), 0u);
    pct(25);
    CHECK_EQ(w.alarms(), "");
    CHECK_EQ(w.events(EventType::AlarmCleared), 1u);
    // Straight from one side to the other, then to the end of the range.
    pct(10);
    pct(90);
    CHECK_EQ(w.alarms(), "sensor_high #2 Soil");
    w.at(2, 20000);
    CHECK_EQ(w.alarms(), "sensor_high #2 Soil");
    CHECK_EQ(w.events(EventType::AlarmRaised), 3u);
    // A renamed sensor keeps its alarm, a removed one takes it along.
    CHECK_EQ(w.put_sensors(with(kProbe, "\"name\":\"Bed\",\"alarm_low\":20,\"alarm_high\":80,\"alarm_hysteresis\":5")).status, 200);
    w.poll();
    CHECK_EQ(w.alarms(), "sensor_high #2 Soil");
    CHECK_EQ(w.events(EventType::AlarmRaised), 3u);
    CHECK_EQ(w.put_sensors("").status, 200);
    w.poll();
    CHECK_EQ(w.alarms(), "");
}

TEST("linear: a saturated input raises an alarm but does not end one") {
    Watch w(generic("\"value_4ma\":100,\"value_20ma\":0,\"alarm_low\":20,\"alarm_high\":80,\"alarm_hysteresis\":5") + "," +
            with(kPressure, "\"alarm_low\":1,\"alarm_high\":6,\"alarm_hysteresis\":0.5"));
    w.port.slave.set_value(1, 4000);  // 0 bar
    w.at(2, 4000);                    // descending scale: 100
    CHECK(w.reading(2).alarm == SensorAlarm::High);
    CHECK(w.reading(1).alarm == SensorAlarm::Low);
    w.port.slave.set_value(1, 20000);
    w.at(2, 20000);  // at most 0, so too low; the pressure is at least 16 bar and has no value
    CHECK(w.reading(2).alarm == SensorAlarm::Low);
    CHECK(w.reading(1).state == SensorState::Over);
    CHECK(!w.reading(1).has_value);
    CHECK(w.reading(1).alarm == SensorAlarm::High);
    CHECK_EQ(w.alarms(), "sensor_low #2 Soil|sensor_high #1 Water");

    Watch rh(with(kProbe, "\"alarm_low\":20,\"alarm_hysteresis\":5"));
    rh.at(2, 5000);
    CHECK_EQ(rh.alarms(), "sensor_low #2 Soil");
    rh.at(2, 20000);  // possibly a short circuit
    CHECK_EQ(rh.alarms(), "sensor_low #2 Soil");
    rh.at(2, 19000);
    CHECK_EQ(rh.alarms(), "");
}

TEST("linear: switching the sensor or its limits off ends the alarm") {
    const std::string armed = with(kProbe, "\"alarm_low\":20,\"alarm_hysteresis\":5");
    Watch w(armed);
    w.at(2, 5000);
    CHECK_EQ(w.alarms(), "sensor_low #2 Soil");
    CHECK_EQ(w.put_sensors(kProbe).status, 200);
    w.poll();
    CHECK_EQ(w.alarms(), "");
    CHECK_EQ(w.put_sensors(armed).status, 200);
    w.poll();
    CHECK_EQ(w.alarms(), "sensor_low #2 Soil");
    CHECK_EQ(w.put_sensors(with(armed, "\"enabled\":false")).status, 200);
    w.poll();
    CHECK_EQ(w.alarms(), "");
    CHECK(w.r->get("/api/v1/status").body.find("\"sensors\":[]") != std::string::npos);
}

TEST("linear: offline, stale and back, without a false zero") {
    Watch w(with(kProbe, "\"max_age_s\":2"));
    CHECK(w.reading(2).state == SensorState::Waiting);
    w.at(2, 12000);
    CHECK(near(w.value(2), 50));
    w.r->clock.advance_ms(2001);  // the bus worker is stuck: the module still counts as online
    CHECK(w.reading(2).state == SensorState::Stale);
    const std::string stale = w.r->get("/api/v1/status").body;
    CHECK(stale.find("\"state\":\"stale\",\"current_ua\":12000,\"age_ms\":2001,\"quality\":\"none\",\"unit\"") != std::string::npos);
    CHECK(stale.find("\"value\":") == std::string::npos);
    w.port.slave.set_offline(true);
    for (int i = 0; i < 3; ++i) w.poll();
    CHECK(w.reading(2).state == SensorState::Offline);
    CHECK(std::isnan(w.value(2)));
    CHECK(w.reading(2).has_current);  // the last signal with its age, for diagnosis
    w.port.slave.set_offline(false);
    w.poll(5000);
    CHECK(w.reading(2).state == SensorState::Ok);
    CHECK(near(w.value(2), 50));
}

TEST("linear: a bad request leaves the running configuration alone") {
    Watch w(kPressure + "," + kProbe);
    w.port.slave.set_value(1, 8000);
    w.at(2, 12000);
    for (const std::string& bad : {kPressure + "," + with(kProbe, "\"channel\":1"), with(kProbe, "\"value_20ma\":0")}) {
        const HttpResponse r = w.put_sensors(bad);
        CHECK_EQ(r.status, 422);
        CHECK(r.body.find("\"fields\":[{\"path\":\"sensors[") != std::string::npos);
    }
    std::string many;
    for (int i = 0; i <= kMaxSensors; ++i) many += std::string(i ? "," : "") + with(kProbe, "\"id\":" + std::to_string(i + 1));
    CHECK(w.put_sensors(many).body.find("\"path\":\"sensors\",\"code\":\"too_many\"") != std::string::npos);
    w.poll();
    CHECK(near(w.value(2), 50));
    CHECK(near(w.value(1), 4));
    CHECK_EQ(gctest::jstr(w.r->get("/api/v1/config").body, "revision"), "0");
}

TEST("linear: an older client cannot silently remove or strip sensors") {
    const std::string probe = with(kProbe, "\"zones\":[4],\"alarm_low\":20,\"alarm_hysteresis\":5");
    const std::string water = with(kPressure, "\"filter_s\":5,\"alarm_high\":6,\"alarm_hysteresis\":0.5,\"zones\":[1]");
    Watch w(water + "," + probe);
    const auto stored = [&w] { return json_dump(cJSON_GetObjectItemCaseSensitive(
        cJSON_GetObjectItemCaseSensitive(Json::parse(w.r->get("/api/v1/config").body).get(), "config"), "sensors")); };
    const std::string all = stored();
    const auto drop = [](cJSON* c, const char* key) { cJSON_DeleteItemFromObjectCaseSensitive(c, key); };
    const auto rename = [](cJSON* c) { cJSON_ReplaceItemInObjectCaseSensitive(c, "device_name", cJSON_CreateString("X")); };
    // 1. A client that knows neither section.
    CHECK_EQ(w.put([&](cJSON* c) { rename(c); drop(c, "sensors"); drop(c, "sensor_schema"); drop(c, "rs485"); }).status, 200);
    CHECK_EQ(stored(), all);
    CHECK_EQ(w.r->engine.snapshot()->config->rs485.modules.size(), 1u);
    // 2. A typed client of rc.4: only pressure sensors, only the fields it knows.
    const auto old = [&](const std::string& list) {
        return w.put([&](cJSON* c) {
            drop(c, "sensor_schema");
            cJSON_ReplaceItemInObjectCaseSensitive(c, "sensors", cJSON_Parse(list.c_str()));
        });
    };
    const HttpResponse refused = old("[" + kPressure + "]");
    CHECK_EQ(refused.status, 422);
    CHECK(refused.body.find("{\"path\":\"sensors\",\"code\":\"old_client\"}") != std::string::npos);
    CHECK_EQ(old("[]").status, 422);
    CHECK_EQ(old("[" + kPressure + "," + with(kPressure, "\"id\":2,\"channel\":2") + "]").status, 422);  // replaced by its own kind
    CHECK_EQ(stored(), all);
    CHECK_EQ(old("[" + with(kPressure, "\"name\":\"New\",\"offset_mbar\":30") + "," + kProbe + "]").status, 200);
    const std::string after = stored();
    CHECK(after.find("\"name\":\"New\"") != std::string::npos);
    CHECK(after.find("\"offset_mbar\":30,\"filter_s\":5,\"alarm_high\":6,\"alarm_hysteresis\":0.5,\"zones\":[1]") != std::string::npos);
    CHECK(after.find("\"alarm_low\":20,\"alarm_hysteresis\":5,\"zones\":[4]") != std::string::npos);
    // 3. A client that returns the marker means what it sends.
    CHECK_EQ(w.put_sensors(kPressure).status, 200);
    CHECK(stored().find("filter_s") == std::string::npos);
    CHECK_EQ(w.r->engine.snapshot()->config->sensors.size(), 1u);
}

TEST("linear: alarms and bus faults change nothing in watering, STOP or the schedule") {
    Watch w(with(kProbe, "\"alarm_low\":20,\"alarm_hysteresis\":5,\"zones\":[1]"));
    EngineRig& r = *w.r;
    w.at(2, 12000);
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 200);
    CHECK_EQ(r.post("/api/v1/zones/1/start", "{\"request_id\":\"a1\",\"duration_s\":60}").status, 200);
    r.advance(2500);
    CHECK(r.snap()->phase == Phase::Watering);
    const uint32_t physical = r.local.physical();
    CHECK(physical != 0);
    w.at(2, 4100);  // the soil of the watered zone reads "too dry"
    CHECK_EQ(w.alarms(), "sensor_low #2 Soil");
    w.port.slave.set_offline(true);
    for (int i = 0; i < 4; ++i) w.poll();
    r.advance(10);
    CHECK(r.snap()->phase == Phase::Watering);
    CHECK(r.snap()->mode == Mode::Manual);
    CHECK_EQ(r.local.physical(), physical);
    const HttpResponse stop = r.post("/api/v1/stop");
    CHECK_EQ(stop.status, 200);
    CHECK_EQ(r.local.physical(), 0u);
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"auto\"}").status, 200);  // a warning does not block arming
    CHECK_EQ(w.alarms(), "sensor_low #2 Soil");
}

TEST("linear: a full configuration of the board fits the storage") {
    // Everything this board can hold: 8 local outputs, 16 programs over all zones, 8 modules, every sensor with every
    // setting and the longest names.
    Config c = gctest::base_config();
    c.zones.clear();
    c.programs.clear();
    const std::string name(kMaxNameLen, 'x');
    for (uint16_t i = 1; i <= 8; ++i) {
        Zone z;
        z.id = static_cast<uint16_t>(990 + i);
        z.name = name;
        z.description = std::string(kMaxDescLen, 'd');
        z.output = {"local", static_cast<uint8_t>(i)};
        z.default_s = z.max_s = 1000;
        z.cycle_s = z.soak_s = 600;
        c.zones.push_back(z);
    }
    for (uint16_t i = 1; i <= kMaxPrograms; ++i) {
        Program p;
        p.id = static_cast<uint16_t>(900 + i);
        p.name = name;
        for (const Zone& z : c.zones) p.steps.push_back({z.id, 100});
        p.weekdays = 0x7F;
        p.day_rule = DayRule::Interval;
        p.interval_start = 20000;
        p.season_from = 401;
        p.season_to = 1030;
        for (int k = 0; k < kMaxStartTimes; ++k) p.start_minutes.push_back(static_cast<uint16_t>(600 + k));
        c.programs.push_back(p);
    }
    c.rs485.enabled = true;
    for (uint8_t i = 0; i < kMaxRs485Modules; ++i) c.rs485.modules.push_back({static_cast<uint8_t>(240 + i), name, Rs485ModuleType::Analog8, true});
    const size_t without = config_to_json(c).dump().size();
    for (uint16_t i = 0; i < kMaxSensors; ++i) {
        SensorCfg s;
        s.id = static_cast<uint16_t>(900 + i);
        s.name = name;
        s.type = SensorType::GenericLinear;
        s.unit = std::string(kMaxUnitLen, 'u');
        s.module = static_cast<uint8_t>(240 + i / 8);
        s.channel = static_cast<uint8_t>(i % 8 + 1);
        s.v4 = -123456789012;
        s.v20 = 123456789012;
        s.offset = -1234567890;
        s.decimals = 3;
        s.filter_s = 600;
        s.max_age_s = 3600;
        s.has_low = s.has_high = true;
        s.alarm_low = -100000123456;
        s.alarm_high = 100000123456;
        s.hysteresis = 1000123456;
        for (const Zone& z : c.zones) s.zones.push_back(z.id);
        c.sensors.push_back(s);
    }
    Errors e;
    CHECK(validate_config(c, inventory(), e));
    for (const FieldError& f : e) std::fprintf(stderr, "    %s %s\n", f.path.c_str(), f.code.c_str());
    const std::string text = config_to_json(c).dump();
    std::printf("       full configuration: %zu B without sensors, %zu B with %d, limit %d B\n", without, text.size(), kMaxSensors, kMaxConfigJson);
    CHECK(text.size() <= static_cast<size_t>(kMaxConfigJson));
    Config back;
    CHECK(config_from_text(text, back, e));
    CHECK_EQ(config_to_json(back).dump(), text);
}

TEST("linear: a configuration too large to be stored is refused before it is applied") {
    Watch w(kProbe);
    // 24 KB as a request in the shortest form; the stored form spells out every default and is longer.
    const HttpResponse r = w.put([](cJSON* c) {
        cJSON* progs = cJSON_CreateArray();
        for (int i = 1; i <= 16; ++i) {
            cJSON* p = cJSON_CreateObject();
            jadd_int(p, "id", i);
            jadd_str(p, "name", "\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\\");
            cJSON* st = cJSON_AddArrayToObject(p, "steps");
            for (int z = 1; z <= 32; ++z) {
                cJSON* s = cJSON_CreateObject();
                jadd_int(s, "zone_id", z);
                jadd_int(s, "duration_s", 1000);
                cJSON_AddItemToArray(st, s);
            }
            cJSON_AddItemToArray(progs, p);
        }
        cJSON_ReplaceItemInObjectCaseSensitive(c, "programs", progs);
        cJSON* zones = cJSON_CreateArray();
        for (int z = 1; z <= 32; ++z) {
            cJSON* o = cJSON_CreateObject();
            jadd_int(o, "id", z);
            jadd_str(o, "name", "z");
            cJSON* out = cJSON_AddObjectToObject(o, "output");
            jadd_str(out, "driver", "local");
            jadd_int(out, "channel", z);
            cJSON_AddItemToArray(zones, o);
        }
        cJSON_ReplaceItemInObjectCaseSensitive(c, "zones", zones);
    });
    CHECK(r.status == 413 || r.status == 422);
    CHECK_EQ(gctest::jstr(w.r->get("/api/v1/config").body, "revision"), "0");
}

// ---- MQTT and Home Assistant --------------------------------------------------------------------------------------
namespace {

struct Broker : IMqttTransport {  // keeps retained messages like a broker
    std::vector<std::pair<std::string, std::string>> sent;
    std::map<std::string, std::string> retained;
    std::vector<std::string> subs;
    bool publish(const std::string& t, const std::string& p, int, bool retain) override {
        sent.emplace_back(t, p);
        if (retain && p.empty()) retained.erase(t);
        else if (retain) retained[t] = p;
        return true;
    }
    bool subscribe(const std::string& t, int) override {
        subs.push_back(t);
        return true;
    }
    size_t count(const std::string& topic) const {
        size_t n = 0;
        for (const auto& m : sent) n += m.first == topic;
        return n;
    }
};

struct Link {
    Watch& w;
    Broker& t;
    MqttBridge b;
    Link(Watch& watch, Broker& broker) : w(watch), t(broker), b(w.r->engine, w.r->info, t, &w.r->log, w.mon.get()) {
        MqttCfg c;
        c.enabled = true;
        b.configure(c);
    }
    void connect() {
        b.on_connected(now());
        const auto had = t.retained;  // the broker answers the subscription with what it keeps
        for (const auto& m : had)
            if (m.first.find("/gc-test01_sensor/") != std::string::npos) b.on_message(m.first, m.second, true, false, now());
        run();
    }
    void run() {
        for (int i = 0; i < 100; ++i) b.poll(now());
    }
    uint64_t now() const { return w.r->clock.mono_ms(); }
    std::string state(int id) const {
        const auto it = t.retained.find("gardencontrol/gc-test01/sensor/" + std::to_string(id) + "/state");
        return it == t.retained.end() ? "<none>" : it->second;
    }
    std::string entity(int id) const {
        const auto it = t.retained.find("homeassistant/sensor/gc-test01_sensor/" + std::to_string(id) + "/config");
        return it == t.retained.end() ? "<none>" : it->second;
    }
};

}  // namespace

TEST("linear mqtt: entities with the right class, unit and their own availability") {
    Watch w(kPressure + "," + kProbe + "," + with(scale("ph", 0, 14), "\"id\":3,\"channel\":3") + "," + generic("\"id\":4,\"channel\":4"));
    w.port.slave.set_value(1, 8000);
    w.port.slave.set_value(3, 12000);
    w.at(2, 12000);
    Broker t;
    Link m(w, t);
    m.connect();
    const std::string probe = m.entity(2);
    for (const char* part : {"\"unique_id\":\"gc-test01_sensor2\"", "\"name\":\"Soil\"", "\"device_class\":\"moisture\"", "\"unit_of_measurement\":\"%\"",
                             "\"state_class\":\"measurement\"", "\"suggested_display_precision\":1", "\"availability_mode\":\"all\"",
                             "\"topic\":\"gardencontrol/gc-test01/availability\"", "\"topic\":\"gardencontrol/gc-test01/sensor/2/state\""})
        CHECK(probe.find(part) != std::string::npos);
    CHECK(probe.find("\"availability_topic\"") == std::string::npos);  // HA refuses both forms together
    CHECK(m.entity(1).find("\"device_class\":\"pressure\"") != std::string::npos);
    CHECK(m.entity(1).find("\"unit_of_measurement\":\"bar\"") != std::string::npos);
    CHECK(m.entity(3).find("\"device_class\":\"ph\"") != std::string::npos);
    CHECK(m.entity(3).find("unit_of_measurement") == std::string::npos);
    CHECK(m.entity(4).find("device_class") == std::string::npos);
    CHECK(m.entity(4).find("\"unit_of_measurement\":\"ppm\"") != std::string::npos);
    // The MQTT buffer of the device (2048 B) also has to take the topic, and a longer message is dropped on the way back.
    Watch big(with(kProbe, "\"name\":\"" + std::string(kMaxNameLen, 'n') + "\""));
    Broker big_t;
    Link big_m(big, big_t);
    big_m.connect();
    CHECK(big_m.entity(2).size() > 500 && big_m.entity(2).size() < 1500);
    CHECK_EQ(m.state(2), "{\"type\":\"soil_moisture\",\"state\":\"ok\",\"quality\":\"good\",\"value\":50,\"unit\":\"% VWC\",\"current_ua\":12000,\"alarm\":\"none\"}");
    CHECK(m.state(1).find("\"value\":4,\"unit\":\"bar\"") != std::string::npos);
    CHECK(m.state(4).find("\"state\":\"open\",\"quality\":\"none\",\"value\":null") != std::string::npos);  // nothing connected
}

TEST("linear mqtt: a fault is never a value; changes are sent at once, noise every 10 s") {
    Watch w(kProbe);
    w.at(2, 12000);
    Broker t;
    Link m(w, t);
    m.connect();
    const std::string topic = "gardencontrol/gc-test01/sensor/2/state";
    CHECK_EQ(t.count(topic), 1u);
    for (int i = 0; i < 9; ++i) {
        w.at(2, 12010 + i);
        m.run();
    }
    CHECK_EQ(t.count(topic), 1u);
    w.at(2, 12100);
    m.run();
    CHECK_EQ(t.count(topic), 2u);
    w.at(2, 0);
    m.run();
    CHECK_EQ(t.count(topic), 3u);
    CHECK(m.state(2).find("\"state\":\"open\",\"quality\":\"none\",\"value\":null,\"unit\":\"% VWC\",\"current_ua\":null") != std::string::npos);
    w.port.slave.set_offline(true);
    for (int i = 0; i < 3; ++i) w.poll();
    m.run();
    CHECK(m.state(2).find("\"state\":\"offline\"") != std::string::npos);
    w.port.slave.set_offline(false);
    w.at(2, 20000, 5000);
    m.run();
    CHECK(m.state(2).find("\"state\":\"saturated\",\"quality\":\"limit\",\"value\":100") != std::string::npos);
}

TEST("linear mqtt: renaming keeps the entity, disabling and removing do what they say") {
    Watch w(kPressure + "," + kProbe);
    w.at(2, 12000);
    Broker t;
    Link m(w, t);
    m.connect();
    const size_t entities = t.retained.size();
    CHECK_EQ(w.put_sensors(kPressure + "," + with(kProbe, "\"name\":\"Greenhouse\"")).status, 200);
    m.run();
    CHECK_EQ(t.retained.size(), entities);
    CHECK(m.entity(2).find("\"name\":\"Greenhouse\"") != std::string::npos);
    CHECK(m.entity(2).find("\"unique_id\":\"gc-test01_sensor2\"") != std::string::npos);
    CHECK_EQ(w.put_sensors(kPressure + "," + with(kProbe, "\"enabled\":false")).status, 200);
    m.run();
    CHECK(m.entity(2) != "<none>");
    CHECK(m.state(2).find("\"state\":\"off\",\"quality\":\"none\",\"value\":null") != std::string::npos);
    CHECK_EQ(w.put_sensors(kPressure).status, 200);
    m.run();
    CHECK_EQ(m.entity(2), "<none>");
    CHECK_EQ(m.state(2), "<none>");
    CHECK(m.entity(1) != "<none>");
}

TEST("linear mqtt: an entity removed while MQTT was down is cleared after the restart") {
    Broker t;
    {
        Watch w(kPressure + "," + kProbe);
        w.at(2, 12000);
        Link m(w, t);
        m.connect();
        CHECK(m.entity(2) != "<none>");
    }
    Watch w(kPressure);  // restarted without the probe; the broker still has it
    w.poll();
    Link m(w, t);
    m.connect();
    CHECK(std::find(t.subs.begin(), t.subs.end(), "homeassistant/sensor/gc-test01_sensor/+/config") != t.subs.end());
    CHECK_EQ(m.entity(2), "<none>");
    CHECK_EQ(m.state(2), "<none>");
    CHECK(m.entity(1) != "<none>");
    // Our own echo and foreign topics do nothing.
    const size_t sent = t.sent.size();
    m.b.on_message("homeassistant/sensor/gc-test01_sensor/1/config", m.entity(1), false, false, m.now());
    m.b.on_message("homeassistant/sensor/gc-test01_sensor/x/config", "{}", true, false, m.now());
    m.b.on_message("homeassistant/sensor/gc-test01_sensor//config", "{}", true, false, m.now());
    m.b.on_message("homeassistant/sensor/gc-test01_sensor/config", "{}", true, false, m.now());
    m.b.on_message("homeassistant/sensor/gc-test01_sensor/7/config", "", true, false, m.now());
    m.b.poll(m.now());
    CHECK_EQ(t.sent.size(), sent);
}
