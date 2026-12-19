// Analog sensors on RS485 modules (ADR-054): conversion, states, configuration and the REST view.
#include "engine_rig.hpp"
#include "gc/fake_modbus.hpp"
#include "gc/rs485.hpp"
#include "gc/sensors.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

struct OneModulePort : IRs485Port {
    FakeAnalog8Slave slave{1};
    bool open_ok = true;
    bool open(uint32_t, Rs485Parity) override { return open_ok; }
    void close() override {}
    size_t transact(const uint8_t* q, size_t n, uint8_t* r, size_t cap, uint32_t t) override {
        return slave.transact(q, n, r, cap, t);
    }
};

// The owner's sensor: 0-16 bar on input 1 of the module at address 1.
SensorCfg sensor_16bar() {
    SensorCfg s;
    s.id = 1;
    s.name = "Water";
    s.module = 1;
    s.channel = 1;
    return s;
}

struct SensorRig {
    FakeClock clock;
    OneModulePort port;
    Rs485Manager m{port, clock};
    SensorCfg s = sensor_16bar();
    Rs485Cfg bus;
    SensorRig() {
        bus.enabled = true;
        Rs485ModuleCfg mod;
        mod.address = 1;
        mod.name = "M";
        bus.modules.push_back(mod);
        m.configure(bus);
    }
    SensorReading poll(uint64_t ms = 1000) {
        clock.advance_ms(ms);
        m.run_once();
        return read_sensor(s, m.status());
    }
    SensorReading at(uint16_t ua) {
        port.slave.set_value(1, ua);
        return poll();
    }
};

std::string cfg_text(const std::string& sensors) {
    return "{\"schema_version\":1,\"rs485\":{\"enabled\":true,\"modules\":[{\"address\":1,\"name\":\"M\",\"type\":\"analog8\"}]},"
           "\"sensors\":" + sensors + "}";
}

std::string one(const std::string& changed) {  // a valid sensor; `changed` overrides the fields it names
    Json base = Json::parse("{\"id\":1,\"name\":\"P\",\"type\":\"pressure\",\"module\":1,\"channel\":1,\"max_mbar\":16000}");
    Json over = Json::parse("{" + changed + "}");
    const cJSON* f;
    cJSON_ArrayForEach(f, over.get()) {
        cJSON_DeleteItemFromObjectCaseSensitive(base.get(), f->string);
        cJSON_AddItemToObject(base.get(), f->string, cJSON_Duplicate(f, 1));
    }
    return json_dump(base.get());
}

bool has_error(const std::string& sensors, const std::string& path, const std::string& code) {
    Config c;
    Errors e;
    Inventory inv;
    inv.outputs.push_back({"local", 8, false, false});
    inv.inputs = 8;
    if (config_from_text(cfg_text(sensors), c, e)) validate_config(c, inv, e);
    for (const FieldError& f : e)
        if (f.path == path && f.code == code) return true;
    return false;
}

}  // namespace

TEST("sensors: loop current becomes pressure, with the zero correction") {
    SensorCfg s = sensor_16bar();
    CHECK_EQ(sensor_value(s, 4000), 0);
    CHECK_EQ(sensor_value(s, 8000), 4000);
    CHECK_EQ(sensor_value(s, 12000), 8000);
    CHECK_EQ(sensor_value(s, 19999), 15999);
    CHECK_EQ(sensor_value(s, 3980), 0);  // an empty pipe does not show a negative pressure
    s.offset = 20;                        // a sensor resting at 3.98 mA
    CHECK_EQ(sensor_value(s, 3980), 0);
    CHECK_EQ(sensor_value(s, 7980), 4000);
    s.offset = -50;
    CHECK_EQ(sensor_value(s, 8000), 3950);
    s = sensor_16bar();
    s.v20 = 10000;
    CHECK_EQ(sensor_value(s, 4001), 1);  // 0.625 mbar, rounded
    s.v4 = -1000;                        // compound sensor, -1..9 bar
    s.v20 = 9000;
    CHECK_EQ(sensor_value(s, 4000), -1000);
    CHECK_EQ(sensor_value(s, 5600), 0);
    s.v4 = kMinPressureMbar;
    s.v20 = kMaxPressureMbar;
    CHECK_EQ(sensor_value(s, 20000), kMaxPressureMbar);
}

TEST("sensors: a broken wire and the end of the range are not pressures") {
    SensorRig r;
    SensorReading v = r.at(3980);
    CHECK(v.state == SensorState::Ok);
    CHECK_EQ(v.value, 0);
    CHECK_EQ(v.current_ua, 3980u);
    v = r.at(3600);
    CHECK(v.state == SensorState::Ok);
    v = r.at(3599);
    CHECK(v.state == SensorState::Open);
    CHECK(v.has_current);
    v = r.at(0);
    CHECK(v.state == SensorState::Open);
    v = r.at(19999);
    CHECK(v.state == SensorState::Ok);
    v = r.at(20000);
    CHECK(v.state == SensorState::Over);
    v = r.at(8000);
    CHECK(v.state == SensorState::Ok);
    CHECK_EQ(v.value, 4000);
}

TEST("sensors: the range of the module input decides whether the value is a current") {
    SensorRig r;
    r.port.slave.set_range(1, 3);  // 4-20 mA
    CHECK(r.at(8000).state == SensorState::Ok);
    r.port.slave.set_range(1, 0);  // 0-5 V: 4500 would be millivolts
    r.port.slave.set_value(1, 4500);
    const SensorReading v = r.poll(Rs485Manager::kInfoMs);
    CHECK(v.state == SensorState::WrongRange);
    CHECK(!v.has_current);
    r.s.channel = 2;  // the other inputs kept their range
    r.port.slave.set_value(2, 12000);
    CHECK_EQ(r.poll().value, 8000);
}

TEST("sensors: a lost module keeps the last current with its age but no pressure") {
    SensorRig r;
    CHECK(read_sensor(r.s, r.m.status()).state == SensorState::Waiting);  // the worker has not run yet
    CHECK(r.at(8000).state == SensorState::Ok);
    r.port.slave.set_offline(true);
    CHECK(r.poll().state == SensorState::Ok);  // two lost polls are tolerated
    SensorReading v = r.poll();
    CHECK(v.state == SensorState::Ok);
    CHECK_EQ(v.age_ms, 2000u);
    v = r.poll();
    CHECK(v.state == SensorState::Offline);
    CHECK(v.has_current);
    CHECK_EQ(v.current_ua, 8000u);
    CHECK_EQ(v.age_ms, 3000u);
    r.port.slave.set_offline(false);
    CHECK(r.poll(5000).state == SensorState::Ok);

    SensorRig absent;  // a module that never answered
    absent.port.slave.set_offline(true);
    CHECK(absent.poll().state == SensorState::Waiting);
    absent.poll();
    v = absent.poll();
    CHECK(v.state == SensorState::Offline);
    CHECK(!v.has_current);
}

TEST("sensors: switched-off reading and a failed port are told apart") {
    SensorRig r;
    r.at(8000);
    r.bus.modules[0].enabled = false;
    r.m.configure(r.bus);
    CHECK(r.poll().state == SensorState::Off);
    r.bus.enabled = false;
    r.m.configure(r.bus);
    CHECK(r.poll().state == SensorState::Off);
    r.port.open_ok = false;
    r.bus.enabled = r.bus.modules[0].enabled = true;
    r.m.configure(r.bus);
    CHECK(r.poll().state == SensorState::Offline);
}

TEST("sensors: configuration defaults, round trip and validation") {
    Config c;
    Errors e;
    CHECK(config_from_text("{\"schema_version\":1}", c, e));  // configuration of an older firmware
    CHECK(c.sensors.empty());
    CHECK(config_from_text(cfg_text("[" + one("") + "]"), c, e));
    CHECK_EQ(c.sensors.size(), 1u);
    CHECK(c.sensors[0].enabled);
    CHECK_EQ(c.sensors[0].v4, 0);
    CHECK_EQ(c.sensors[0].offset, 0);
    CHECK(config_from_text(
        cfg_text("[" + one("\"id\":7,\"enabled\":false,\"channel\":8,\"min_mbar\":-1000,\"max_mbar\":9000,\"offset_mbar\":-15") + "]"), c, e));
    Config back;
    CHECK(config_from_json(config_to_json(c).get(), back, e));
    CHECK_EQ(back.sensors.size(), 1u);
    const SensorCfg& s = back.sensors[0];
    CHECK_EQ(s.id, 7u);
    CHECK_EQ(s.name, "P");
    CHECK(!s.enabled);
    CHECK_EQ(s.module, 1u);
    CHECK_EQ(s.channel, 8u);
    CHECK_EQ(s.v4, -1000);
    CHECK_EQ(s.v20, 9000);
    CHECK_EQ(s.offset, -15);

    const auto list = [](const std::string& x) { return "[" + x + "]"; };
    CHECK(!has_error(list(one("")), "sensors[0].module", "unknown_ref"));
    CHECK(has_error(list(one("\"module\":2")), "sensors[0].module", "unknown_ref"));
    CHECK(has_error(list(one("\"channel\":9")), "sensors[0].channel", "range"));
    CHECK(has_error(list(one("\"type\":\"flow\"")), "sensors[0].type", "unsupported"));
    CHECK(has_error(list(one("\"max_mbar\":50")), "sensors[0].max_mbar", "range"));
    CHECK(has_error(list(one("\"max_mbar\":100001")), "sensors[0].max_mbar", "range"));
    CHECK(has_error(list(one("\"offset_mbar\":1001")), "sensors[0].offset_mbar", "range"));
    CHECK(has_error(list(one("") + "," + one("\"channel\":2")), "sensors[1].id", "duplicate"));
    CHECK(has_error(list(one("") + "," + one("\"id\":2")), "sensors[1].channel", "duplicate"));
    CHECK(has_error("{}", "sensors", "type"));
    std::string nine;
    for (int i = 0; i <= kMaxSensors; ++i) nine += std::string(i ? "," : "") + one("");
    CHECK(has_error(list(nine), "sensors", "too_many"));
}

TEST("sensors: REST status; a token edits sensors but not the bus") {
    FakeClock clock;
    OneModulePort port;
    port.slave.set_value(1, 8000);
    Rs485Manager mgr(port, clock);
    gctest::EngineRig r(gctest::base_config(), true, 512, [&](gctest::EngineRig&, ApiHooks& h) {
        h.rs485 = &mgr;
        h.config_applied = [&](const Config&, const Config& after) { mgr.configure(after.rs485); };
    });
    CHECK(r.get("/api/v1/status").body.find("\"sensors\"") == std::string::npos);  // none configured
    CHECK(r.get("/api/v1/rs485").body.find("\"sensors\":[]") != std::string::npos);

    auto put = [&](const std::string& authorization, const std::string& modules, const std::string& sensors) {
        Json cfg = Json::parse(r.get("/api/v1/config").body);
        cJSON* c = cJSON_GetObjectItemCaseSensitive(cfg.get(), "config");
        cJSON* rs = cJSON_GetObjectItemCaseSensitive(c, "rs485");
        cJSON_ReplaceItemInObjectCaseSensitive(rs, "enabled", cJSON_CreateBool(1));
        cJSON_ReplaceItemInObjectCaseSensitive(rs, "modules", cJSON_Parse(modules.c_str()));
        cJSON_ReplaceItemInObjectCaseSensitive(c, "sensors", cJSON_Parse(sensors.c_str()));
        HttpRequest q;
        q.method = "PUT";
        q.path = "/api/v1/config";
        q.content_type = "application/json";
        q.authorization = "Bearer " + authorization;
        q.body = "{\"expected_revision\":" + gctest::jstr(r.get("/api/v1/config").body, "revision") +
                 ",\"config\":" + json_dump(c) + "}";
        return r.api->handle(q);
    };
    const std::string module = "[{\"address\":1,\"name\":\"M\",\"type\":\"analog8\",\"enabled\":true}]";
    CHECK_EQ(put(r.token, module, "[]").status, 200);
    const std::string api_token = gctest::jstr(r.post("/api/v1/auth/tokens", "{\"name\":\"server\"}").body, "token");
    // The server may edit the sensors (ADR-057), but not the bus and the modules they are connected to.
    const HttpResponse refused = put(api_token, "[]", "[]");
    CHECK_EQ(refused.status, 403);
    CHECK(refused.body.find("rs485") != std::string::npos);
    CHECK_EQ(put(api_token, module, "[" + one("") + "," + one("\"id\":2,\"channel\":2,\"enabled\":false") + "]").status, 200);
    clock.advance_ms(1000);
    mgr.run_once();
    const std::string want =
        "\"sensors\":[{\"id\":1,\"name\":\"P\",\"type\":\"pressure\",\"state\":\"ok\",\"mbar\":4000,\"current_ua\":8000,\"age_ms\":0,"
        "\"quality\":\"good\",\"value\":4,\"unit\":\"bar\",\"decimals\":2}]";
    CHECK(r.get("/api/v1/status").body.find(want) != std::string::npos);
    CHECK(r.get("/api/v1/rs485").body.find(want) != std::string::npos);
    port.slave.set_value(1, 0);
    clock.advance_ms(1000);
    mgr.run_once();
    const std::string open = r.get("/api/v1/status").body;
    CHECK(open.find("\"state\":\"open\"") != std::string::npos);
    CHECK(open.find("\"mbar\"") == std::string::npos);
}
