// Pulse flow meter (ADR-063): the formula, counting without losses, states, the total across restarts, validation and
// older clients, the input it takes over, REST, MQTT and Home Assistant.
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "engine_rig.hpp"
#include "gc/fake_modbus.hpp"
#include "gc/flow.hpp"
#include "gc/mqtt_bridge.hpp"
#include "testing.hpp"

using namespace gc;
using gctest::EngineRig;
using gctest::jstr;

namespace {

bool near(double a, double b, double eps = 1e-6) { return std::fabs(a - b) < eps; }

FlowCfg on_input(uint8_t input) {
    FlowCfg c;
    c.enabled = true;
    c.input = input;
    return c;
}

// The meter alone, driven with a pulse rate; steps like the device, every 500 ms.
struct Bench {
    FakePulseCounter pulses;
    FlowMeter meter{pulses};
    uint64_t now = 100000;
    WallTime wall;
    double part = 0;
    std::vector<std::string> saved;

    explicit Bench(const FlowCfg& c = on_input(2)) {
        wall.valid = true;
        wall.utc = 1000;
        meter.set_persist([this](const std::string& s) { saved.push_back(s); });
        meter.configure(c);
        meter.step(now, wall);  // selects the input and takes the first count
    }
    FlowStatus run(double hz, uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += FlowMeter::kPeriodMs) {
            now += FlowMeter::kPeriodMs;
            part += hz * FlowMeter::kPeriodMs / 1000.0;
            const uint32_t n = static_cast<uint32_t>(part);
            pulses.add(n);
            part -= n;
            meter.step(now, wall);
        }
        return meter.status();
    }
};

struct Broker : IMqttTransport {
    std::map<std::string, std::string> retained;
    std::vector<std::string> subs;
    int flow_states = 0;
    bool publish(const std::string& t, const std::string& p, int, bool retain) override {
        if (retain && p.empty()) retained.erase(t);
        else if (retain) retained[t] = p;
        if (t == "gardencontrol/gc-test01/flow/state" && !p.empty()) ++flow_states;
        return true;
    }
    bool subscribe(const std::string& t, int) override {
        subs.push_back(t);
        return true;
    }
};

const char kState[] = "gardencontrol/gc-test01/flow/state";
const char kRate[] = "homeassistant/sensor/gc-test01_sensor/flow_rate/config";
const char kTotal[] = "homeassistant/sensor/gc-test01_sensor/flow_total/config";

struct ApiBench {
    FakePulseCounter pulses;
    FlowMeter meter{pulses};
    std::unique_ptr<EngineRig> r;

    explicit ApiBench(Config c = gctest::base_config()) {
        r.reset(new EngineRig(c, true, 512, [this](EngineRig&, ApiHooks& h) {
            h.flow = &meter;
            h.config_applied = [this](const Config&, const Config& after) { meter.configure(after.flow); };
        }));
        meter.configure(c.flow);
    }
    // PUT of the running configuration with the text of the section replaced; "" = without the section.
    HttpResponse put_flow(const std::string& flow, const std::string& token = "") {
        const Json cur = Json::parse(r->get("/api/v1/config").body);
        cJSON* cfg = cJSON_GetObjectItemCaseSensitive(cur.get(), "config");
        cJSON_DeleteItemFromObjectCaseSensitive(cfg, "flow");
        if (!flow.empty()) cJSON_AddItemToObject(cfg, "flow", Json::parse(flow).release());
        HttpRequest q;
        q.method = "PUT";
        q.path = "/api/v1/config";
        q.content_type = "application/json";
        q.authorization = "Bearer " + (token.empty() ? r->token : token);
        q.body = "{\"expected_revision\":" + std::to_string(cJSON_GetObjectItemCaseSensitive(cur.get(), "revision")->valueint) +
                 ",\"config\":" + json_dump(cfg) + "}";
        return r->api->handle(q);
    }
    void run(uint32_t per_step, int steps) {
        for (int i = 0; i < steps; ++i) {
            pulses.add(per_step);
            r->clock.advance_ms(FlowMeter::kPeriodMs);
            meter.step(r->clock.mono_ms(), r->clock.wall());
        }
    }
};

std::string first_error(const Config& c) {
    Inventory inv;
    inv.outputs.push_back({"local", 8, false, false});
    inv.inputs = 8;
    Errors e;
    validate_config(c, inv, e);
    return e.empty() ? "" : e[0].path + " " + e[0].code;
}

}  // namespace

TEST("flow: the manufacturer's formula of the YF-B10 is the default") {
    const FlowCfg c;
    CHECK(!c.enabled);
    for (double q : {2.0, 10.0, 25.0, 50.0}) CHECK(near(flow_lpm(c, 8 * q - 4), q));
    CHECK(near(flow_lpm(c, 0), 0));  // still water, not the 0.5 l/min of the formula
    // A minute at 10 l/min: 76 Hz, ten litres.
    CHECK(near(flow_litres(c, 76 * 60, 60000), 10));
    CHECK(near(flow_litres(c, 0, 60000), 0));
    FlowCfg plain;
    plain.offset_hz = 0;
    plain.pulses_per_litre = 450;
    CHECK(near(flow_lpm(plain, 7.5), 1));
    CHECK(near(flow_litres(plain, 900, 1), 2));
    plain.offset_hz = 5;  // an offset above the rate never makes the flow negative
    CHECK(near(flow_lpm(plain, 3), 0));
    CHECK(near(flow_litres(plain, 3, 60000), 0));
}

TEST("flow: rate, volume and states of a run") {
    Bench b;
    CHECK_EQ(b.pulses.channel(), 2);
    CHECK(b.meter.status().state == FlowState::Starting);
    CHECK(!b.meter.status().has_rate);
    FlowStatus s = b.run(0, 2000);
    CHECK(s.state == FlowState::NoPulses);  // not "no flow": a disconnected sensor looks the same
    CHECK(s.has_rate && near(s.lpm, 0));
    s = b.run(76, 60000);
    CHECK(s.state == FlowState::Flowing);
    CHECK(near(s.hz, 76, 0.01) && near(s.lpm, 10, 0.01));
    CHECK_EQ(s.pulses, 76u * 60);
    CHECK_EQ(s.flow_ms, 60000u);
    CHECK(near(s.total_l, 10, 0.001) && near(s.litres, 10, 0.001));
    s = b.run(0, 1500);
    CHECK(s.state == FlowState::Flowing);  // part of the window still has pulses
    s = b.run(0, 60000);
    CHECK(s.state == FlowState::NoPulses);
    CHECK(near(s.lpm, 0));
    CHECK_EQ(s.flow_ms, 60000u);  // the time without flow adds no volume through the offset
    CHECK(near(s.total_l, 10, 0.001));
    CHECK_EQ(s.elapsed_ms, 123500u);
}

TEST("flow: slow pulses are one flow, not many") {
    Bench b;
    const FlowStatus s = b.run(1, 20000);  // one pulse per second: every other sample is empty
    CHECK(s.state == FlowState::Flowing);
    CHECK(near(s.hz, 1, 0.3));
    CHECK_EQ(s.pulses, 20u);
    CHECK(s.flow_ms >= 19000 && s.flow_ms <= 20000);
}

TEST("flow: a late sample loses nothing and the counter may wrap") {
    struct Wrap : IPulseCounter {
        uint32_t n = 0xFFFFFFFFu - 100;
        bool select(uint8_t) override { return true; }
        bool read(uint32_t& p) override {
            p = n;
            return true;
        }
    } c;
    FlowMeter m(c);
    m.configure(on_input(1));
    WallTime w;
    m.step(1000, w);
    c.n += 760;  // ten seconds at 76 Hz in one step
    m.step(11000, w);
    const FlowStatus s = m.status();
    CHECK_EQ(s.pulses, 760u);
    CHECK(near(s.hz, 76) && near(s.lpm, 10));
    CHECK(near(s.total_l, 10.0 / 6));
}

TEST("flow: another input starts over, the total stays") {
    Bench b;
    b.run(76, 6000);
    b.meter.configure(on_input(5));
    CHECK(b.meter.status().state == FlowState::Starting);  // before the next step takes it over
    CHECK(!b.meter.status().has_rate);
    b.run(0, 500);
    CHECK_EQ(b.pulses.channel(), 5);
    CHECK_EQ(b.meter.status().pulses, 0u);
    CHECK(near(b.meter.status().total_l, 1, 0.001));
    // A new calibration counts for the measurement at once and for the total from now on.
    b.run(76, 6000);
    FlowCfg c = on_input(5);
    c.pulses_per_litre = 960;
    b.meter.configure(c);
    CHECK(near(b.meter.status().litres, 0.5, 0.01));
    CHECK(near(b.meter.status().total_l, 2, 0.01));
    CHECK_EQ(b.pulses.selects(), 2u);
    c.enabled = false;
    b.meter.configure(c);
    CHECK(b.meter.status().state == FlowState::Off);
    b.run(76, 1000);
    CHECK_EQ(b.pulses.channel(), 0);  // the input is free again
    CHECK(near(b.meter.status().total_l, 2, 0.01));
}

TEST("flow: a counter that fails is reported and tried again") {
    Bench b;
    b.run(76, 6000);
    b.pulses.fail(true);
    FlowStatus s = b.run(76, 1000);
    CHECK(s.state == FlowState::Error);
    CHECK(!s.has_rate);
    b.pulses.fail(false);
    s = b.run(0, 1000);
    CHECK(s.state == FlowState::Error);  // not before kRetryMs
    s = b.run(76, FlowMeter::kRetryMs + 3000);
    CHECK(s.state == FlowState::Flowing);
    CHECK(near(s.lpm, 10, 0.1));
}

TEST("flow: the total is saved at most once a minute and survives a restart") {
    Bench b;
    b.saved.clear();
    b.run(76, 180000);
    CHECK_EQ(b.saved.size(), 3u);
    b.run(0, 180000);
    CHECK(b.saved.size() <= 4u);  // still water: nothing to save after the last pulses
    const double total = b.meter.status().total_l;
    CHECK(near(total, 30, 0.01));

    Bench next;
    CHECK(next.meter.import_total(b.saved.back()));
    CHECK(near(next.meter.status().total_l, total, 0.001));
    CHECK_EQ(next.meter.status().total_since_utc, 1000);
    CHECK_EQ(next.meter.status().pulses, 0u);
    for (const char* bad : {"", "{}", "x", "{\"ml\":-1}", "{\"ml\":\"1\"}", "{\"ml\":1e300}"}) CHECK(!next.meter.import_total(bad));
    CHECK(near(next.meter.status().total_l, total, 0.001));  // a damaged record changes nothing

    next.saved.clear();
    next.meter.reset_total();
    next.wall.utc = 2000;
    next.run(0, 500);  // saved at once: a reset must not come back after a power loss
    CHECK_EQ(next.saved.size(), 1u);
    CHECK_EQ(next.saved[0], "{\"ml\":0,\"since\":2000}");
}

TEST("flow: configuration defaults, limits and the input it needs") {
    Config c;
    Errors e;
    CHECK(config_from_text("{\"schema_version\":1}", c, e));
    CHECK(!c.flow.enabled);
    CHECK(near(c.flow.pulses_per_litre, 480) && near(c.flow.offset_hz, -4));

    c = gctest::base_config();
    CHECK_EQ(first_error(c), "");
    c.flow = on_input(0);
    CHECK_EQ(first_error(c), "flow.input unknown_ref");
    c.flow.input = 9;
    CHECK_EQ(first_error(c), "flow.input unknown_ref");
    c.flow.input = 8;
    CHECK_EQ(first_error(c), "");
    c.inputs[7].function = InputFunction::Stop;
    CHECK_EQ(first_error(c), "flow.input input_in_use");
    c.inputs[7].enabled = false;  // its function comes back with one click
    CHECK_EQ(first_error(c), "flow.input input_in_use");
    c.flow.enabled = false;
    CHECK_EQ(first_error(c), "");

    for (const char* bad : {"\"pulses_per_litre\":0", "\"pulses_per_litre\":100001", "\"offset_hz\":-101", "\"input\":-1", "\"enabled\":1"}) {
        Config x;
        Errors xe;
        CHECK(!config_from_text(std::string("{\"schema_version\":1,\"flow\":{") + bad + "}}", x, xe));
        CHECK(!xe.empty() && xe[0].path.compare(0, 5, "flow.") == 0);
    }
    // Round trip with a calibrated sensor.
    Config y;
    c.flow = on_input(3);
    c.flow.pulses_per_litre = 476.123;
    c.flow.offset_hz = -3.5;
    CHECK(config_from_json(config_to_json(c).get(), y, e));
    CHECK(y.flow.enabled && y.flow.input == 3);
    CHECK(near(y.flow.pulses_per_litre, 476.123) && near(y.flow.offset_hz, -3.5));
}

TEST("flow: its pulses are no input changes") {
    Config c = gctest::base_config();
    c.flow = on_input(2);
    gctest::Rig r(true, c);
    const auto slow_pulses = [&r] {
        for (int i = 0; i < 40; ++i) {
            r.clock.advance_ms(100);
            r.ctl->update_inputs(i % 4 < 2 ? 0x06u : 0u, true, r.clock.mono_ms(), r.clock.wall());  // DI2 and DI3
        }
    };
    slow_pulses();
    CHECK_EQ(r.count_events(EventType::InputChanged, "di2"), 0);
    CHECK(r.count_events(EventType::InputChanged, "di3") >= 10);  // what an ordinary input does with them

    // Taken over while the controller runs, and given back.
    c.flow.input = 3;
    c.revision = r.cfg.revision + 1;
    Command k;
    k.type = CmdType::ApplyConfig;
    k.config = std::make_shared<Config>(c);
    k.expected_revision = r.cfg.revision;
    CHECK(r.cmd(k).err == Err::Ok);
    const int di2 = r.count_events(EventType::InputChanged, "di2"), di3 = r.count_events(EventType::InputChanged, "di3");
    slow_pulses();
    CHECK(r.count_events(EventType::InputChanged, "di2") > di2);
    CHECK_EQ(r.count_events(EventType::InputChanged, "di3"), di3);
}

TEST("flow: REST status, measurement and total") {
    ApiBench b;
    CHECK(b.r->get("/api/v1/status").body.find("\"flow\":{\"input\"") == std::string::npos);
    CHECK_EQ(jstr(b.r->post("/api/v1/flow/measure").body, "error"), "flow_disabled");
    CHECK_EQ(b.put_flow("{\"enabled\":true,\"input\":2}").status, 200);
    b.meter.step(b.r->clock.mono_ms(), b.r->clock.wall());
    b.run(38, 120);  // 76 Hz for a minute
    const std::string body = b.r->get("/api/v1/status").body;
    CHECK(body.find("\"function\":\"flow\"") != std::string::npos);  // the input list names what the input does
    CHECK(body.find("\"flow\":{\"input\":2,\"state\":\"flowing\",\"hz\":76,\"lpm\":10,\"total_l\":10,") != std::string::npos);
    CHECK(body.find("\"measurement\":{\"pulses\":4560,\"flow_s\":60,\"elapsed_s\":60,\"litres\":10}") != std::string::npos);
    CHECK_EQ(b.r->post("/api/v1/flow/measure", "{}", false).status, 401);
    CHECK_EQ(b.r->post("/api/v1/flow/measure").status, 200);
    CHECK_EQ(b.meter.status().pulses, 0u);
    CHECK(near(b.meter.status().total_l, 10));
    CHECK_EQ(b.r->post("/api/v1/flow/reset").status, 200);
    CHECK(near(b.meter.status().total_l, 0));
    CHECK_EQ(b.r->post("/api/v1/flow/other").status, 404);

    EngineRig without;
    CHECK_EQ(without.post("/api/v1/flow/measure").status, 501);
}

TEST("flow: an API token neither changes the section nor resets the total") {
    ApiBench b;
    CHECK_EQ(b.put_flow("{\"enabled\":true,\"input\":2}").status, 200);
    const std::string token = jstr(b.r->post("/api/v1/auth/tokens", "{\"name\":\"server\"}").body, "token");
    CHECK(!token.empty());
    const HttpResponse r = b.put_flow("{\"enabled\":true,\"input\":2,\"pulses_per_litre\":100}", token);
    CHECK_EQ(r.status, 403);
    CHECK_EQ(jstr(r.body, "error"), "session_required");
    CHECK(near(b.r->engine.snapshot()->config->flow.pulses_per_litre, 480));
    b.r->token.swap(const_cast<std::string&>(token));
    CHECK_EQ(jstr(b.r->post("/api/v1/flow/reset").body, "error"), "session_required");
    CHECK_EQ(b.r->post("/api/v1/flow/measure").status, 200);
}

TEST("flow: a client that does not know the section keeps it") {
    ApiBench b;
    CHECK_EQ(b.put_flow("{\"enabled\":true,\"input\":2,\"pulses_per_litre\":476}").status, 200);
    CHECK_EQ(b.put_flow("").status, 200);
    const auto s = b.r->snap();
    CHECK(s->config->flow.enabled);
    CHECK(near(s->config->flow.pulses_per_litre, 476));
    const HttpResponse r = b.put_flow("{\"enabled\":true,\"input\":12}");
    CHECK_EQ(r.status, 422);
    CHECK(r.body.find("\"path\":\"flow.input\",\"code\":\"unknown_ref\"") != std::string::npos);
}

TEST("flow: MQTT state and Home Assistant entities") {
    Config c = gctest::base_config();
    c.flow = on_input(2);
    ApiBench b(c);
    Broker t;
    MqttBridge m(b.r->engine, b.r->info, t, nullptr, nullptr, &b.meter);
    MqttCfg mc;
    m.configure(mc);
    m.on_connected(b.r->clock.mono_ms());
    CHECK(std::find(t.subs.begin(), t.subs.end(), "homeassistant/sensor/gc-test01_sensor/+/config") != t.subs.end());
    const auto poll = [&] { for (int i = 0; i < 20; ++i) m.poll(b.r->clock.mono_ms()); };
    b.meter.step(b.r->clock.mono_ms(), b.r->clock.wall());
    poll();
    CHECK_EQ(t.retained[kState], "{\"state\":\"starting\",\"lpm\":null,\"hz\":null,\"total_l\":0}");
    CHECK_EQ(jstr(t.retained[kRate], "device_class"), "volume_flow_rate");
    CHECK_EQ(jstr(t.retained[kRate], "unit_of_measurement"), "L/min");
    CHECK_EQ(jstr(t.retained[kRate], "availability_mode"), "all");
    CHECK_EQ(jstr(t.retained[kTotal], "device_class"), "water");
    CHECK_EQ(jstr(t.retained[kTotal], "state_class"), "total_increasing");
    CHECK_EQ(jstr(t.retained[kTotal], "unique_id"), "gc-test01_flow_total");
    CHECK_EQ(jstr(t.retained[kTotal], "availability_topic"), "gardencontrol/gc-test01/availability");
    b.run(38, 120);
    t.flow_states = 0;
    poll();
    CHECK_EQ(t.retained[kState], "{\"state\":\"flowing\",\"lpm\":10,\"hz\":76,\"total_l\":10}");
    // A running flow sends one value per ten seconds, however often the bridge is asked.
    for (int i = 0; i < 40; ++i) {
        b.run(38, 1);
        m.poll(b.r->clock.mono_ms());
    }
    CHECK(t.flow_states >= 2 && t.flow_states <= 4);
    // Our own retained entity seen again while it is configured: it stays.
    m.on_message(kRate, t.retained[kRate], true, false, b.r->clock.mono_ms());
    poll();
    CHECK(t.retained.count(kRate) == 1);
    // Switched off: the entities and the state go.
    CHECK_EQ(b.put_flow("{\"enabled\":false}").status, 200);
    b.r->snap();
    poll();
    CHECK(t.retained.count(kRate) == 0 && t.retained.count(kTotal) == 0 && t.retained.count(kState) == 0);
}

TEST("flow: entities left on the broker from before a restart are cleared") {
    ApiBench b;  // the flow meter is off
    Broker t;
    t.retained[kRate] = t.retained[kTotal] = t.retained[kState] = "{\"old\":1}";
    MqttBridge m(b.r->engine, b.r->info, t, nullptr, nullptr, &b.meter);
    m.configure(MqttCfg());
    m.on_connected(b.r->clock.mono_ms());
    m.on_message(kRate, "{\"old\":1}", true, false, b.r->clock.mono_ms());
    m.on_message(kTotal, "{\"old\":1}", true, false, b.r->clock.mono_ms());
    for (int i = 0; i < 20; ++i) m.poll(b.r->clock.mono_ms());
    CHECK(t.retained.count(kRate) == 0 && t.retained.count(kTotal) == 0 && t.retained.count(kState) == 0);
}

// Found by the sensor end-to-end test under load: the connection dropped between the removal of an entity and that of its
// state. The entity is what a later connection finds the leftovers by, so it has to go last.
TEST("mqtt: a removal cut off by a lost connection is finished by the next one") {
    ApiBench b;  // base_config(): zones 1-3, program 1, no rain input, no sensors, flow meter off
    struct : IRs485Port {
        bool open(uint32_t, Rs485Parity) override { return true; }
        void close() override {}
        size_t transact(const uint8_t*, size_t, uint8_t*, size_t, uint32_t) override { return 0; }
    } port;
    Rs485Manager bus(port, b.r->clock);
    SensorMonitor sensors(bus, b.r->engine.bus());
    const std::string gc = "gardencontrol/gc-test01/", ha = "homeassistant/";
    const std::set<std::string> leftovers = {
        ha + "binary_sensor/gc-test01/zone88_running/config", ha + "button/gc-test01/zone88_start/config",
        ha + "button/gc-test01/zone88_stop/config", ha + "sensor/gc-test01/zone88_remaining/config",
        ha + "number/gc-test01/zone88_duration/config", gc + "zone/88/state",
        ha + "binary_sensor/gc-test01/program77_running/config", ha + "button/gc-test01/program77_start/config",
        ha + "button/gc-test01/program77_stop/config", ha + "sensor/gc-test01/program77_next_run/config", gc + "program/77/state",
        ha + "sensor/gc-test01_sensor/5/config", gc + "sensor/5/state", kRate, kTotal, kState};
    for (int cut = 0; cut <= 40; ++cut) {
        struct Lossy : Broker {
            int left = 0;
            bool publish(const std::string& topic, const std::string& p, int q, bool r) override {
                if (!p.empty() || !r) return true;  // only removals matter here
                return left-- > 0 ? Broker::publish(topic, p, q, r) : true;  // accepted, but lost with the connection
            }
        } t;
        for (const std::string& topic : leftovers) t.retained[topic] = "{\"old\":1}";
        MqttBridge m(b.r->engine, b.r->info, t, nullptr, &sensors, &b.meter);
        m.configure(MqttCfg());
        for (int connection = 0; connection < 2; ++connection) {
            t.left = connection ? 1000 : cut;
            m.on_connected(b.r->clock.mono_ms());
            for (const auto& x : std::map<std::string, std::string>(t.retained)) {
                const bool asked = x.first.find("/binary_sensor/") != std::string::npos || x.first.find("_sensor/") != std::string::npos;
                if (asked) m.on_message(x.first, x.second, true, false, b.r->clock.mono_ms());
            }
            for (int i = 0; i < 30; ++i) m.poll(b.r->clock.mono_ms());
            m.on_disconnected();
        }
        std::string rest;
        for (const auto& x : t.retained) rest += x.first + " ";
        if (!rest.empty()) CHECK_EQ("cut after " + std::to_string(cut) + ": " + rest, "");
    }
}
