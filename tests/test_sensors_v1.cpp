// Regression of the pressure sensor contract of 0.6.0-rc.3/rc.4 (ADR-054), seen only from the outside: stored
// configuration text, configuration JSON and the REST view. Written and run against rc.4 before the sensors became
// configurable (ADR-057), so a change of the internals cannot change what an existing installation or client sees.
#include "engine_rig.hpp"
#include "gc/config_boot.hpp"
#include "gc/fake_modbus.hpp"
#include "gc/rs485.hpp"
#include "gc/sensors.hpp"
#include "gc/storage.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

struct Port : IRs485Port {
    FakeAnalog8Slave slave{2};
    bool open(uint32_t, Rs485Parity) override { return true; }
    void close() override {}
    size_t transact(const uint8_t* q, size_t n, uint8_t* r, size_t cap, uint32_t t) override {
        return slave.transact(q, n, r, cap, t);
    }
};

// The sections as rc.4 stores them for the owner's installation (module moved to address 2, 0-16 bar).
const char* const kRs485 =
    "\"rs485\":{\"enabled\":true,\"baud\":9600,\"parity\":\"none\",\"modules\":[{\"address\":2,\"name\":\"Modul 2\","
    "\"type\":\"analog8\",\"enabled\":true}]}";
std::string sensor(int min_mbar, int max_mbar, int offset_mbar) {
    return "{\"id\":1,\"name\":\"Ci\xc5\x9bnienie wody\",\"enabled\":true,\"type\":\"pressure\",\"module\":2,\"channel\":1,\"min_mbar\":" +
           std::to_string(min_mbar) + ",\"max_mbar\":" + std::to_string(max_mbar) + ",\"offset_mbar\":" + std::to_string(offset_mbar) + "}";
}
std::string stored(const std::string& one_sensor) {
    return std::string("{\"schema_version\":1,\"revision\":7,") + kRs485 + ",\"sensors\":[" + one_sensor + "]}";
}

// The documented formula of rc.4: linear, rounded half away from zero, plus the correction, never below min_mbar.
long v1_mbar(int min_mbar, int max_mbar, int offset_mbar, int ua) {
    const long long scaled = static_cast<long long>(ua - 4000) * (max_mbar - min_mbar);
    const long long rounded = (scaled + (scaled < 0 ? -8000 : 8000)) / 16000;
    const long long v = min_mbar + rounded + offset_mbar;
    return static_cast<long>(v < min_mbar ? min_mbar : v);
}

struct Rig {
    FakeClock clock;
    Port port;
    Rs485Manager m{port, clock};
    Config c;
    explicit Rig(const std::string& one_sensor) {
        Errors e;
        CHECK(config_from_text(stored(one_sensor), c, e));
        m.configure(c.rs485);
    }
    std::string at(int ua) {
        port.slave.set_value(1, static_cast<uint16_t>(ua));
        clock.advance_ms(1000);
        m.run_once();
        return sensors_json(c, m.status()).dump();
    }
};

}  // namespace

TEST("pressure v1: a stored configuration survives load, save and restart unchanged") {
    const std::string text = sensor(0, 16000, 20);
    Inventory inv;
    inv.outputs.push_back({"local", 8, false, false});
    inv.inputs = 8;
    MemKv kv;
    {
        ConfigStore store(kv);
        CHECK(store.save(stored(text), 7));
    }
    for (int restart = 0; restart < 2; ++restart) {
        ConfigStore store(kv);
        BootInfo bi;
        const ConfigBootResult r = load_boot_config(store, inv, bi);
        CHECK(bi.config_loaded);
        CHECK_EQ(r.error, "");
        CHECK_EQ(r.cfg->sensors.size(), 1u);
        const std::string out = config_to_json(*r.cfg).dump();
        CHECK(out.find("\"sensors\":[" + text + "]") != std::string::npos);  // byte for byte
        CHECK(out.find(kRs485) != std::string::npos);
        CHECK(store.save(out, r.cfg->revision + 1));
    }
}

TEST("pressure v1: value, rounding, zero correction and lower limit over the whole loop current") {
    struct Scale { int min, max, off; };
    for (const Scale& s : {Scale{0, 16000, 0}, Scale{0, 16000, 20}, Scale{0, 10000, -50}, Scale{-1000, 9000, 0}, Scale{-1000, 100000, 1000},
                           Scale{0, 100, 7}}) {
        Rig r(sensor(s.min, s.max, s.off));
        for (int ua = 3600; ua < 20000; ua += ua % 100 == 99 ? 1 : 33) {
            const std::string want = "\"state\":\"ok\",\"mbar\":" + std::to_string(v1_mbar(s.min, s.max, s.off, ua)) +
                                     ",\"current_ua\":" + std::to_string(ua) + ",\"age_ms\":0";
            CHECK(r.at(ua).find(want) != std::string::npos);
        }
    }
}

TEST("pressure v1: limits 3599, 3600, 3999, 4000, 19999 and 20000 uA") {
    Rig r(sensor(0, 16000, 0));
    const std::string head = "[{\"id\":1,\"name\":\"Ci\xc5\x9bnienie wody\",\"type\":\"pressure\",\"state\":\"";
    const auto starts = [&](int ua, const std::string& rest) { return r.at(ua).compare(0, head.size() + rest.size(), head + rest) == 0; };
    CHECK(starts(3599, "open\",\"current_ua\":3599,\"age_ms\":0"));
    CHECK(starts(3600, "ok\",\"mbar\":0,\"current_ua\":3600,\"age_ms\":0"));
    CHECK(starts(3999, "ok\",\"mbar\":0,\"current_ua\":3999,\"age_ms\":0"));
    CHECK(starts(4000, "ok\",\"mbar\":0,\"current_ua\":4000,\"age_ms\":0"));
    CHECK(starts(19999, "ok\",\"mbar\":15999,\"current_ua\":19999,\"age_ms\":0"));
    CHECK(starts(20000, "over\",\"current_ua\":20000,\"age_ms\":0"));
    CHECK(r.at(20000).find("\"mbar\"") == std::string::npos);
}
