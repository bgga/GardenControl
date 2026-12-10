// Modbus RTU master + Waveshare relay driver (V3 frames from the vendor wiki) + engine integration.
#include <cstring>
#include <vector>

#include "gc/controller.hpp"
#include "gc/fake_modbus.hpp"
#include "gc/modbus.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

std::vector<uint8_t> v(std::initializer_list<int> l) {
    std::vector<uint8_t> o;
    for (int x : l) o.push_back(static_cast<uint8_t>(x));
    return o;
}

uint16_t crc_of(const std::vector<uint8_t>& f) { return modbus_crc16(f.data(), f.size() - 2); }
uint16_t crc_field(const std::vector<uint8_t>& f) {
    return static_cast<uint16_t>(f[f.size() - 2] | (f[f.size() - 1] << 8));
}

// Records requests and forwards them to the fake slave.
struct Recorder : IModbusTransport {
    explicit Recorder(IModbusTransport& inner) : in(inner) {}
    size_t transact(const uint8_t* q, size_t n, uint8_t* r, size_t cap, uint32_t t) override {
        last.assign(q, q + n);
        return in.transact(q, n, r, cap, t);
    }
    IModbusTransport& in;
    std::vector<uint8_t> last;
};

}  // namespace

TEST("modbus: CRC16 matches frames from the Waveshare V3 documentation") {
    for (const auto& f : {v({0x01, 0x05, 0x00, 0x00, 0xFF, 0x00, 0x8C, 0x3A}),
                          v({0x01, 0x05, 0x00, 0xFF, 0x00, 0x00, 0xFD, 0xFA}),
                          v({0x01, 0x01, 0x00, 0x00, 0x00, 0x08, 0x3D, 0xCC}),
                          v({0x01, 0x01, 0x01, 0x01, 0x90, 0x48}),
                          v({0x01, 0x03, 0x80, 0x00, 0x00, 0x01, 0xAD, 0xCA}),
                          v({0x01, 0x05, 0x02, 0x00, 0x00, 0x07, 0x8D, 0xB0})})
        CHECK_EQ(crc_of(f), crc_field(f));
}

TEST("modbus: relay driver emits documented frames and reads status") {
    FakeModbusRelaySlave slave(1);
    Recorder rec(slave);
    ModbusMaster bus(rec);
    ModbusRelayDriver d("mb1", bus, 1);
    CHECK(d.set(1, true) == HalStatus::Ok);
    CHECK(rec.last == v({0x01, 0x05, 0x00, 0x00, 0xFF, 0x00, 0x8C, 0x3A}));
    CHECK(d.set(3, true) == HalStatus::Ok);
    uint32_t mask = 0;
    CHECK(d.read_back(mask) == HalStatus::Ok);
    CHECK(rec.last == v({0x01, 0x01, 0x00, 0x00, 0x00, 0x08, 0x3D, 0xCC}));
    CHECK_EQ(mask, 0x05u);
    CHECK(d.set(1, false) == HalStatus::Ok);
    CHECK(rec.last == v({0x01, 0x05, 0x00, 0x00, 0x00, 0x00, 0xCD, 0xCA}));
    CHECK(d.all_off() == HalStatus::Ok);
    CHECK(rec.last == v({0x01, 0x05, 0x00, 0xFF, 0x00, 0x00, 0xFD, 0xFA}));
    CHECK_EQ(slave.coils(), 0u);
    uint16_t ver = 0;
    CHECK(d.version(ver) == HalStatus::Ok);
    CHECK_EQ(ver, 0x012Cu);
    CHECK(d.set(9, true) == HalStatus::Error);  // out of range, nothing sent
}

TEST("modbus: bounded retries on timeout and CRC errors, no retry on exception") {
    FakeModbusRelaySlave slave(1);
    ModbusMaster bus(slave, 50, 1);
    ModbusRelayDriver d("mb1", bus, 1);
    slave.set_offline(true);
    CHECK(d.set(2, true) == HalStatus::Timeout);
    ModbusStats s = bus.stats();
    CHECK_EQ(s.requests, 2u);
    CHECK_EQ(s.timeouts, 2u);
    slave.set_offline(false);
    slave.corrupt_replies(1);
    CHECK(d.set(2, true) == HalStatus::Ok);  // second attempt succeeds
    CHECK_EQ(bus.stats().crc_errors, 1u);
    slave.exception_next(0x04);
    uint32_t before = bus.stats().requests;
    CHECK(d.set(2, false) == HalStatus::Error);
    CHECK_EQ(bus.stats().requests, before + 1);
    CHECK_EQ(bus.stats().last_exception, 4u);
    ModbusRelayDriver other("mb2", bus, 2);  // nobody answers at address 2
    CHECK(other.set(1, true) == HalStatus::Timeout);
    ModbusRelayDriver bcast("mb0", bus, 0);  // broadcast is never used
    CHECK(bcast.set(1, true) == HalStatus::Error);
    ModbusMaster clamp(slave, 100000, 9);  // timeouts/retries are clamped
    slave.set_offline(true);
    ModbusRelayDriver d3("mb3", clamp, 1);
    CHECK(d3.set(1, true) == HalStatus::Timeout);
    CHECK_EQ(clamp.stats().requests, 1u + ModbusMaster::kMaxRetries);
}

TEST("modbus: bus loss while a zone runs -> UNKNOWN, FAULT, latched relay may stay on") {
    FakeModbusRelaySlave slave(1);
    ModbusMaster bus(slave, 50, 1);
    ModbusRelayDriver mb("mb1", bus, 1, 8, true);
    FakeClock clock;
    clock.set_wall(gctest::kMonday0500Local);
    FakeOutputDriver local("local", 8, false);
    SafeOutputs outs({&local, &mb});
    EventLog log(256);
    Controller ctl(outs, log, 8);
    Config cfg = gctest::base_config();
    cfg.zones[1].output = {"mb1", 1};
    cfg.master.enabled = true;
    cfg.master.output = {"local", 8};
    cfg.master.lead_s = 0;
    cfg.master.lag_s = 0;
    Errors errs;
    CHECK(validate_config(cfg, outs.inventory(8), errs));
    BootInfo bi;
    bi.config_loaded = true;
    ctl.boot(std::make_shared<Config>(cfg), bi, clock.mono_ms(), clock.wall());
    auto cmd = [&](CmdType t, uint16_t id = 0, uint32_t dur = 0) {
        Command c;
        c.type = t;
        c.id = id;
        c.duration_s = dur;
        c.mode = Mode::Manual;
        c.origin = Origin::Web;
        return ctl.handle(c, clock.mono_ms(), clock.wall());
    };
    auto run = [&](uint64_t ms) {
        for (uint64_t t = 0; t < ms; t += 50) {
            clock.advance_ms(50);
            ctl.tick(clock.mono_ms(), clock.wall());
        }
    };
    REQUIRE(cmd(CmdType::SetMode).err == Err::Ok);
    REQUIRE(cmd(CmdType::StartZone, 2, 60).err == Err::Ok);
    run(500);
    CHECK_EQ(slave.coils(), 1u);  // zone 2 -> mb1:1 is on
    slave.set_offline(true);      // cable cut / module power loss
    cmd(CmdType::StopZone, 2);
    run(500);
    StatusSnapshot s;
    ctl.fill(s, clock.mono_ms(), clock.wall());
    CHECK(s.mode == Mode::Fault);
    bool unknown = false;
    for (const auto& o : s.outputs)
        if (o.ref.driver == "mb1" && o.ref.channel == 1) unknown = o.state == OutState::Unknown;
    CHECK(unknown);
    // The latching relay keeps its state: this is exactly why a Modbus relay must never be the only
    // shut-off for water (docs/SAFETY.md, ADR-022).
    CHECK_EQ(slave.coils(), 1u);
    CHECK(cmd(CmdType::StartZone, 1, 30).err != Err::Ok);
    CHECK_EQ(local.physical(), 0u);
    // An unreachable module costs one bulk attempt (with bounded retries), not one per channel.
    uint32_t frames = slave.frames();
    outs.all_off(clock.mono_ms());
    CHECK_EQ(slave.frames() - frames, 2u);
    // Bus restored: recovery switches the relay off; the fault stays latched until acknowledged.
    slave.set_offline(false);
    run(1500);
    CHECK_EQ(slave.coils(), 0u);
    ctl.fill(s, clock.mono_ms(), clock.wall());
    CHECK(s.mode == Mode::Fault);
}
