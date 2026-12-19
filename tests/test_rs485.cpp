// RS485 bus manager (ADR-052): configuration, polling, scan, echo handling and the REST view.
#include <cstring>
#include <set>
#include <vector>

#include "engine_rig.hpp"
#include "gc/fake_modbus.hpp"
#include "gc/rs485.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

// A bus with several slaves; records every function code and the last frame.
struct FakePort : IRs485Port {
    std::vector<IModbusTransport*> slaves;
    std::vector<uint8_t> last;
    std::set<uint8_t> fcs;
    uint32_t frames = 0;
    int opens = 0, closes = 0;
    bool open_ok = true, is_open = false;
    uint32_t baud = 0;
    Rs485Parity parity = Rs485Parity::None;
    uint8_t noise_at = 0;  // this address answers with garbage

    bool open(uint32_t b, Rs485Parity p) override {
        ++opens;
        baud = b;
        parity = p;
        is_open = open_ok;
        return open_ok;
    }
    void close() override {
        ++closes;
        is_open = false;
    }
    size_t transact(const uint8_t* q, size_t n, uint8_t* r, size_t cap, uint32_t t) override {
        if (!is_open) return 0;
        ++frames;
        last.assign(q, q + n);
        fcs.insert(q[1]);
        if (noise_at && q[0] == noise_at) {
            std::memset(r, 0xA5, 7);
            return 7;
        }
        // Every slave hears the frame; two that answer together spoil each other unless the bytes are the same.
        size_t len = 0;
        for (IModbusTransport* s : slaves) {
            uint8_t one[64];
            const size_t got = s->transact(q, n, one, sizeof one, t);
            if (!got || got > cap) continue;
            if (len && (len != got || std::memcmp(r, one, got) != 0)) one[got - 1] ^= 0x55;
            std::memcpy(r, one, got);
            len = got;
        }
        return len;
    }
};

Rs485Cfg bus_cfg(std::initializer_list<int> addresses) {
    Rs485Cfg c;
    c.enabled = true;
    for (int a : addresses) {
        Rs485ModuleCfg m;
        m.address = static_cast<uint8_t>(a);
        m.name = "M" + std::to_string(a);
        c.modules.push_back(m);
    }
    return c;
}

struct BusRig {
    FakeClock clock;
    FakePort port;
    FakeAnalog8Slave analog{1};
    Rs485Manager m{port, clock};
    BusRig() { port.slaves.push_back(&analog); }
    void cycle(uint64_t ms = 1000) {
        clock.advance_ms(ms);
        m.run_once();
    }
};

std::vector<uint8_t> frame(std::initializer_list<int> l) {
    std::vector<uint8_t> o;
    for (int x : l) o.push_back(static_cast<uint8_t>(x));
    return o;
}

bool has_error(const std::string& json, const std::string& path, const std::string& code) {
    Config c;
    Errors e;
    Inventory inv;
    inv.outputs.push_back({"local", 8, false, false});
    inv.inputs = 8;
    if (config_from_text(json, c, e)) validate_config(c, inv, e);
    for (const FieldError& f : e)
        if (f.path == path && f.code == code) return true;
    return false;
}

std::string cfg_text(const std::string& rs485) { return "{\"schema_version\":1,\"rs485\":" + rs485 + "}"; }

}  // namespace

TEST("rs485: register reads send the frames of the vendor documentation") {
    FakePort port;
    FakeAnalog8Slave slave(1);
    port.slaves.push_back(&slave);
    port.open(9600, Rs485Parity::None);
    ModbusMaster bus(port);
    uint16_t v[8] = {};
    CHECK(bus.read_registers(1, 0x04, 0x0000, 8, v) == ModbusReply::Ok);
    CHECK(port.last == frame({0x01, 0x04, 0x00, 0x00, 0x00, 0x08, 0xF1, 0xCC}));
    CHECK(bus.read_registers(1, 0x03, 0x1000, 8, v) == ModbusReply::Ok);
    CHECK(port.last == frame({0x01, 0x03, 0x10, 0x00, 0x00, 0x08, 0x40, 0xCC}));
    CHECK_EQ(v[7], 2u);
    CHECK(bus.read_registers(1, 0x03, 0x2000, 1, v) == ModbusReply::Exception);
    CHECK(bus.read_registers(2, 0x03, 0x1000, 1, v) == ModbusReply::Timeout);
    slave.corrupt_replies(2);  // the first try and its retry
    CHECK(bus.read_registers(1, 0x03, 0x1000, 1, v) == ModbusReply::Garbled);
    const uint32_t sent = port.frames;
    CHECK(bus.read_registers(0, 0x03, 0x4000, 1, v) == ModbusReply::Invalid);  // broadcast
    CHECK(bus.read_registers(1, 0x06, 0x4000, 1, v) == ModbusReply::Invalid);
    CHECK(bus.read_registers(1, 0x03, 0x1000, 17, v) == ModbusReply::Invalid);
    CHECK_EQ(port.frames, sent);
}

TEST("rs485: the echo of the transceiver is learned from reads and dropped") {
    ModbusEchoFilter f;
    const std::vector<uint8_t> rd = frame({0x01, 0x03, 0x40, 0x00, 0x00, 0x01, 0x91, 0xCA});
    const std::vector<uint8_t> wr = frame({0x01, 0x05, 0x00, 0x00, 0xFF, 0x00, 0x8C, 0x3A});
    CHECK_EQ(f.leading_echo(wr.data(), 8, wr.data(), 8), 0u);  // a valid FC05 reply: no echo known yet
    CHECK(!f.seen());
    const std::vector<uint8_t> reply = frame({0x01, 0x03, 0x02, 0x00, 0x01, 0x79, 0x84});
    CHECK_EQ(f.leading_echo(rd.data(), 8, reply.data(), reply.size()), 0u);
    std::vector<uint8_t> both = rd;
    both.insert(both.end(), reply.begin(), reply.end());
    CHECK_EQ(f.leading_echo(rd.data(), 8, both.data(), both.size()), 8u);
    CHECK(f.seen());
    CHECK_EQ(f.leading_echo(wr.data(), 8, wr.data(), 8), 8u);  // now known to be only the echo
    CHECK_EQ(f.leading_echo(rd.data(), 8, rd.data(), 5), 0u);
}

TEST("rs485: disabled bus opens no port and sends nothing") {
    BusRig r;
    CHECK(!r.m.request_scan(1, 247).empty());
    Rs485Cfg c = bus_cfg({1});
    c.enabled = false;
    r.m.configure(c);
    r.cycle();
    r.cycle();
    CHECK_EQ(r.port.opens, 0);
    CHECK_EQ(r.port.frames, 0u);
    CHECK(r.m.status().bus == Rs485BusState::Off);
    CHECK(r.m.request_scan(1, 10) == "rs485_disabled");
}

TEST("rs485: polling publishes readings with their range, and loses and regains a module") {
    BusRig r;
    r.analog.set_value(1, 12000);
    r.analog.set_range(1, 3);
    Rs485Cfg c = bus_cfg({1});
    c.baud = 19200;
    c.parity = Rs485Parity::Even;
    r.m.configure(c);
    CHECK(r.m.status().bus == Rs485BusState::Starting);
    r.cycle();
    CHECK_EQ(r.port.baud, 19200u);
    CHECK(r.port.parity == Rs485Parity::Even);
    Rs485Status s = r.m.status();
    CHECK(s.bus == Rs485BusState::Ok);
    CHECK_EQ(s.modules.size(), 1u);
    CHECK(s.modules[0].online && s.modules[0].ever && s.modules[0].ranges_known);
    CHECK_EQ(s.modules[0].values[0], 12000u);
    CHECK_EQ(s.modules[0].ranges[0], 3u);
    CHECK_EQ(s.modules[0].ranges[1], 2u);
    CHECK_EQ(s.modules[0].version, 100u);

    const uint32_t before = r.port.frames;
    r.cycle(500);  // not due yet
    CHECK_EQ(r.port.frames, before);
    r.cycle(500);
    CHECK_EQ(r.port.frames, before + 1);  // steady state: one request per second

    r.analog.set_offline(true);
    r.cycle();
    r.cycle();
    CHECK(r.m.status().modules[0].online);  // two lost polls are tolerated
    r.cycle();
    s = r.m.status();
    CHECK(!s.modules[0].online);
    CHECK(s.modules[0].ever);
    CHECK_EQ(s.modules[0].failed_polls, 3u);
    CHECK_EQ(s.modules[0].age_ms, 3000u);
    const uint32_t lost = r.port.frames;
    r.cycle(1000);  // a missing module is asked less often
    CHECK_EQ(r.port.frames, lost);

    r.analog.set_range(1, 2);  // replaced meanwhile by a module with other settings
    r.analog.set_offline(false);
    r.cycle(4000);
    s = r.m.status();
    CHECK(s.modules[0].online);
    CHECK_EQ(s.modules[0].ranges[0], 2u);
}

TEST("rs485: reconfiguration keeps readings of unchanged modules and reopens the port only when needed") {
    BusRig r;
    r.m.configure(bus_cfg({1, 2}));
    r.cycle();
    CHECK_EQ(r.port.opens, 1);
    Rs485Cfg c = bus_cfg({1});
    c.modules[0].name = "Renamed";
    r.m.configure(c);
    r.cycle(10);
    Rs485Status s = r.m.status();
    CHECK_EQ(s.modules.size(), 1u);
    CHECK_EQ(s.modules[0].cfg.name, "Renamed");
    CHECK(s.modules[0].online);
    CHECK_EQ(r.port.opens, 1);
    c.baud = 4800;
    r.m.configure(c);
    r.cycle();
    CHECK_EQ(r.port.opens, 2);
    CHECK_EQ(r.port.closes, 1);
    c.modules[0].enabled = false;
    r.m.configure(c);
    r.cycle();
    const uint32_t frames = r.port.frames;
    r.cycle();
    CHECK_EQ(r.port.frames, frames);  // a disabled module is not polled
    CHECK(!r.m.status().modules[0].ever);
    c.enabled = false;
    r.m.configure(c);
    r.cycle();
    CHECK_EQ(r.port.closes, 2);
    CHECK(r.m.status().bus == Rs485BusState::Off);
    r.port.open_ok = false;
    c.enabled = true;
    r.m.configure(c);
    r.cycle();
    CHECK(r.m.status().bus == Rs485BusState::PortError);
    CHECK(r.m.request_scan(1, 2) == "rs485_disabled");
}

TEST("rs485: scan finds and identifies devices, keeps polling and never writes") {
    BusRig r;
    FakeAnalog8Slave second(7);
    FakeModbusRelaySlave relay(5);
    r.port.slaves.push_back(&second);
    r.port.slaves.push_back(&relay);
    r.port.noise_at = 9;
    r.m.configure(bus_cfg({1}));
    r.cycle();
    CHECK(r.m.request_scan(0, 10) == "bad_request");
    CHECK(r.m.request_scan(5, 4) == "bad_request");
    CHECK(r.m.request_scan(1, 248) == "bad_request");
    CHECK_EQ(r.m.request_scan(1, 10), "");
    CHECK_EQ(r.m.request_scan(1, 10), "rs485_busy");
    const ModbusStats before = r.m.status().stats;
    for (int i = 0; i < 4; ++i) r.cycle(100);
    CHECK(r.m.status().scan.state == Rs485ScanState::Running);
    CHECK_EQ(r.m.status().scan.next, 5u);
    for (int i = 0; i < 6; ++i) r.cycle(100);
    const Rs485Status s = r.m.status();
    CHECK(s.scan.state == Rs485ScanState::Done);
    CHECK_EQ(s.scan.found.size(), 3u);
    CHECK_EQ(s.scan.found[0].address, 1u);
    CHECK(s.scan.found[0].analog8);
    CHECK_EQ(s.scan.found[1].address, 5u);
    CHECK(!s.scan.found[1].analog8);  // a relay module: present, not supported
    CHECK_EQ(s.scan.found[1].version, 300u);
    CHECK_EQ(s.scan.found[2].address, 7u);
    CHECK_EQ(s.scan.garbled, 1u);
    CHECK_EQ(s.stats.timeouts, before.timeouts);  // free addresses do not spoil the bus statistics
    CHECK(s.stats.ok > before.ok);                // the configured module was polled meanwhile
    CHECK(r.port.fcs == (std::set<uint8_t>{0x03, 0x04}));
    CHECK_EQ(r.analog.writes() + second.writes(), 0u);
    CHECK_EQ(r.m.request_scan(247, 247), "");  // a new scan replaces the results
    r.cycle();
    CHECK(r.m.status().scan.state == Rs485ScanState::Done);
    CHECK(r.m.status().scan.found.empty());
}

namespace {
// Runs the worker until the assignment ends; returns the number of 100 ms cycles.
int run_assign(BusRig& r) {
    int n = 0;
    while (r.m.status().assign.state == Rs485AssignState::Running && n < 100) {
        r.cycle(100);
        ++n;
    }
    return n;
}
}  // namespace

TEST("rs485: a new module leaves the factory address for the lowest free one") {
    BusRig r;
    FakeAnalog8Slave second(2), unlisted(3);
    r.port.slaves.push_back(&second);
    r.port.slaves.push_back(&unlisted);
    CHECK_EQ(r.m.request_assign(1), "rs485_disabled");
    r.m.configure(bus_cfg({2, 4}));  // 4 is listed but switched off at the moment
    r.cycle();
    CHECK_EQ(r.m.request_scan(1, 8), "");
    CHECK_EQ(r.m.request_assign(1), "rs485_busy");
    for (int i = 0; i < 9; ++i) r.cycle(100);
    CHECK_EQ(r.m.status().scan.found.size(), 3u);
    CHECK_EQ(r.m.request_assign(0), "bad_request");
    CHECK_EQ(r.m.request_assign(248), "bad_request");
    CHECK_EQ(r.m.request_assign(1), "");
    CHECK_EQ(r.m.request_assign(1), "rs485_busy");
    CHECK_EQ(r.m.request_scan(1, 8), "rs485_busy");
    CHECK(run_assign(r) < 10);
    const Rs485Status s = r.m.status();
    CHECK(s.assign.state == Rs485AssignState::Done);
    CHECK_EQ(s.assign.from, 1u);
    CHECK_EQ(s.assign.to, 5u);  // 2 listed, 3 answers, 4 listed
    CHECK_EQ(r.analog.address(), 5u);
    CHECK_EQ(r.analog.writes(), 1u);
    CHECK_EQ(second.writes() + unlisted.writes(), 0u);
    CHECK_EQ(s.scan.found[0].address, 2u);  // the search result follows the module
    CHECK_EQ(s.scan.found[2].address, 5u);
    CHECK(r.port.fcs == (std::set<uint8_t>{0x03, 0x04, 0x06}));

    FakeAnalog8Slave third(1);  // the next new module finds the factory address free
    r.port.slaves.push_back(&third);
    CHECK_EQ(r.m.request_assign(1), "");
    run_assign(r);
    CHECK_EQ(third.address(), 6u);
}

TEST("rs485: an address is changed only for one clearly identified analog module") {
    BusRig r;
    FakeModbusRelaySlave relay(5);
    r.port.slaves.push_back(&relay);
    r.m.configure(bus_cfg({}));
    r.cycle();
    const auto failure = [&](uint8_t address) {
        CHECK_EQ(r.m.request_assign(address), "");
        run_assign(r);
        CHECK(r.m.status().assign.state == Rs485AssignState::Failed);
        return std::string(r.m.status().assign.error);
    };
    CHECK_EQ(failure(9), "no_module");
    CHECK_EQ(failure(5), "unsupported");  // a relay module, whose address register is the same
    r.port.noise_at = 2;                  // something disturbs address 2: not free
    FakeAnalog8Slave twin(1);
    twin.set_value(3, 17);
    r.port.slaves.push_back(&twin);
    CHECK_EQ(failure(1), "address_conflict");
    CHECK(r.port.fcs.count(0x06) == 0);
    CHECK_EQ(r.analog.writes() + twin.writes(), 0u);
    twin.set_offline(true);
    CHECK_EQ(r.m.request_assign(1), "");
    run_assign(r);
    CHECK_EQ(r.m.status().assign.to, 3u);
}

TEST("rs485: an address change that cannot be confirmed is reported") {
    BusRig r;
    r.m.configure(bus_cfg({}));
    r.cycle();
    r.analog.ignore_writes(true);  // acknowledges, keeps its address
    CHECK_EQ(r.m.request_assign(1), "");
    CHECK(run_assign(r) >= 30);
    CHECK(r.m.status().assign.state == Rs485AssignState::Failed);
    CHECK_EQ(std::string(r.m.status().assign.error), "not_changed");
    CHECK_EQ(r.analog.writes(), 1u);  // never repeated
    r.analog.ignore_writes(false);

    CHECK_EQ(r.m.request_assign(1), "");
    r.cycle(100);  // written; the module loses power before it is seen again
    CHECK(r.m.status().assign.state == Rs485AssignState::Running);
    r.analog.set_offline(true);
    run_assign(r);
    CHECK_EQ(std::string(r.m.status().assign.error), "module_lost");
    r.analog.set_offline(false);

    CHECK_EQ(r.m.request_assign(2), "");
    Rs485Cfg off;
    r.m.configure(off);  // bus switched off meanwhile
    r.cycle();
    CHECK_EQ(std::string(r.m.status().assign.error), "bus_changed");
    CHECK_EQ(r.analog.writes(), 2u);
}

TEST("rs485: other line settings drop the scan, another module list keeps it") {
    BusRig r;
    Rs485Cfg c = bus_cfg({});
    r.m.configure(c);
    CHECK_EQ(r.m.request_scan(1, 2), "");
    r.cycle();
    r.cycle();
    CHECK_EQ(r.m.status().scan.found.size(), 1u);
    r.m.configure(bus_cfg({1}));
    r.cycle();
    CHECK_EQ(r.m.status().scan.found.size(), 1u);
    c.parity = Rs485Parity::Odd;
    r.m.configure(c);
    r.cycle();
    CHECK(r.m.status().scan.state == Rs485ScanState::Idle);
}

TEST("rs485: configuration defaults, round trip and validation") {
    Config c;
    Errors e;
    CHECK(config_from_text("{\"schema_version\":1}", c, e));  // configuration of an older firmware
    CHECK(!c.rs485.enabled);
    CHECK_EQ(c.rs485.baud, 9600u);
    CHECK(c.rs485.modules.empty());
    const std::string ok =
        cfg_text("{\"enabled\":true,\"baud\":19200,\"parity\":\"even\",\"modules\":[{\"address\":3,\"name\":\"Pump room\","
                 "\"type\":\"analog8\",\"enabled\":false}]}");
    CHECK(config_from_text(ok, c, e));
    Config back;
    CHECK(config_from_json(config_to_json(c).get(), back, e));
    CHECK(back.rs485.enabled);
    CHECK_EQ(back.rs485.baud, 19200u);
    CHECK(back.rs485.parity == Rs485Parity::Even);
    CHECK_EQ(back.rs485.modules.size(), 1u);
    CHECK_EQ(back.rs485.modules[0].address, 3u);
    CHECK_EQ(back.rs485.modules[0].name, "Pump room");
    CHECK(!back.rs485.modules[0].enabled);
    CHECK(has_error(cfg_text("{\"baud\":9601}"), "rs485.baud", "unsupported"));
    CHECK(has_error(cfg_text("{\"parity\":\"mark\"}"), "rs485.parity", "unsupported"));
    const std::string a = "{\"address\":1,\"name\":\"A\",\"type\":\"analog8\"}";
    CHECK(has_error(cfg_text("{\"modules\":[" + a + "," + a + "]}"), "rs485.modules[1].address", "duplicate"));
    CHECK(has_error(cfg_text("{\"modules\":[{\"address\":248,\"name\":\"A\",\"type\":\"analog8\"}]}"),
                    "rs485.modules[0].address", "range"));
    CHECK(has_error(cfg_text("{\"modules\":[{\"address\":1,\"name\":\"A\",\"type\":\"relay8\"}]}"),
                    "rs485.modules[0].type", "unsupported"));
    std::string nine;
    for (int i = 0; i < 9; ++i) nine += std::string(i ? "," : "") + a;
    CHECK(has_error(cfg_text("{\"modules\":[" + nine + "]}"), "rs485.modules", "too_many"));
}

TEST("rs485: REST status, scan and session-only configuration") {
    FakeClock clock;
    FakePort port;
    FakeAnalog8Slave slave(1);
    slave.set_value(2, 4321);
    port.slaves.push_back(&slave);
    Rs485Manager mgr(port, clock);
    gctest::EngineRig r(gctest::base_config(), true, 512, [&](gctest::EngineRig&, ApiHooks& h) {
        h.rs485 = &mgr;
        h.config_applied = [&](const Config&, const Config& after) { mgr.configure(after.rs485); };
    });
    CHECK_EQ(r.get("/api/v1/rs485", false).status, 401);
    CHECK_EQ(gctest::jstr(r.get("/api/v1/rs485").body, "bus"), "off");
    CHECK_EQ(r.post("/api/v1/rs485/scan").status, 409);
    CHECK_EQ(gctest::jstr(r.post("/api/v1/rs485/scan").body, "error"), "rs485_disabled");

    // Enable the bus through the configuration, as the panel does.
    auto put = [&](const std::string& authorization) {
        Json cfg = Json::parse(r.get("/api/v1/config").body);
        cJSON* c = cJSON_GetObjectItemCaseSensitive(cfg.get(), "config");
        cJSON* rs = cJSON_GetObjectItemCaseSensitive(c, "rs485");
        cJSON_ReplaceItemInObjectCaseSensitive(rs, "enabled", cJSON_CreateBool(1));
        cJSON_AddItemToArray(cJSON_GetObjectItemCaseSensitive(rs, "modules"),
                             cJSON_Parse("{\"address\":1,\"name\":\"A\",\"type\":\"analog8\",\"enabled\":true}"));
        HttpRequest q;
        q.method = "PUT";
        q.path = "/api/v1/config";
        q.content_type = "application/json";
        q.authorization = "Bearer " + authorization;
        q.body = "{\"expected_revision\":" + gctest::jstr(r.get("/api/v1/config").body, "revision") +
                 ",\"config\":" + json_dump(c) + "}";
        return r.api->handle(q);
    };
    const std::string api_token = gctest::jstr(r.post("/api/v1/auth/tokens", "{\"name\":\"server\"}").body, "token");
    CHECK(!api_token.empty());
    CHECK_EQ(put(api_token).status, 403);
    CHECK_EQ(put(r.token).status, 200);
    clock.advance_ms(1000);
    mgr.run_once();
    const std::string body = r.get("/api/v1/rs485").body;
    CHECK(body.find("\"bus\":\"ok\"") != std::string::npos);
    CHECK(body.find("{\"value\":4321,\"range\":2,\"unit\":\"uA\"}") != std::string::npos);
    CHECK(r.get("/api/v1/diagnostics").body.find("\"rs485\":{") != std::string::npos);

    CHECK_EQ(r.post("/api/v1/rs485/scan", "{\"first\":0}").status, 400);
    CHECK_EQ(r.post("/api/v1/rs485/scan", "{\"first\":1,\"last\":1}").status, 200);
    mgr.run_once();
    CHECK(r.get("/api/v1/rs485").body.find("\"found\":[{\"address\":1,\"type\":\"analog8\",\"version\":100}]") !=
          std::string::npos);

    // Address assignment: admin session only, refused while watering, progress in GET rs485.
    CHECK(r.get("/api/v1/rs485").body.find("\"assign\":{\"state\":\"idle\"}") != std::string::npos);
    HttpRequest q;
    q.method = "POST";
    q.path = "/api/v1/rs485/assign";
    q.content_type = "application/json";
    q.authorization = "Bearer " + api_token;
    q.body = "{\"address\":1}";
    CHECK_EQ(r.api->handle(q).status, 403);
    CHECK_EQ(r.post("/api/v1/rs485/assign", "{}").status, 422);
    CHECK_EQ(r.post("/api/v1/rs485/assign", "{\"address\":1}").status, 200);
    CHECK_EQ(r.post("/api/v1/rs485/assign", "{\"address\":1}").status, 409);
    for (int i = 0; i < 4; ++i) {
        clock.advance_ms(200);
        mgr.run_once();
    }
    CHECK(r.get("/api/v1/rs485").body.find("\"assign\":{\"state\":\"done\",\"from\":1,\"to\":2}") != std::string::npos);
    CHECK_EQ(slave.address(), 2u);
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 200);
    CHECK_EQ(r.post("/api/v1/zones/1/start", "{\"request_id\":\"a1\",\"duration_s\":60}").status, 200);
    const HttpResponse busy = r.post("/api/v1/rs485/assign", "{\"address\":2}");
    CHECK_EQ(busy.status, 409);
    CHECK_EQ(gctest::jstr(busy.body, "error"), "busy");

    gctest::EngineRig bare;
    CHECK_EQ(bare.post("/api/v1/rs485/assign", "{\"address\":1}").status, 501);
    CHECK_EQ(bare.get("/api/v1/rs485").status, 501);
    CHECK_EQ(bare.post("/api/v1/rs485/scan").status, 501);
}
