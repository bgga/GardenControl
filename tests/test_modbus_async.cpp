// Non-blocking Modbus outputs: worker owns the bus, engine never waits on it.
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

#include "gc/controller.hpp"
#include "gc/fake_modbus.hpp"
#include "gc/modbus_async.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

// Records frames and optionally makes "no reply" cost real time (like a UART timeout).
struct Bus : IModbusTransport {
    explicit Bus(FakeModbusRelaySlave& s) : slave(s) {}
    size_t transact(const uint8_t* q, size_t n, uint8_t* r, size_t cap, uint32_t t) override {
        {
            std::lock_guard<std::mutex> lk(mu);
            frames.emplace_back(q, q + n);
        }
        size_t got = slave.transact(q, n, r, cap, t);
        if (!got && real_timeouts) std::this_thread::sleep_for(std::chrono::milliseconds(t));
        return got;
    }
    size_t count() {
        std::lock_guard<std::mutex> lk(mu);
        return frames.size();
    }
    // FC05 writes as (coil, value) pairs since index `from`.
    std::vector<std::pair<int, int>> writes(size_t from = 0) {
        std::lock_guard<std::mutex> lk(mu);
        std::vector<std::pair<int, int>> w;
        for (size_t i = from; i < frames.size(); ++i)
            if (frames[i][1] == 0x05) w.push_back({(frames[i][2] << 8) | frames[i][3], (frames[i][4] << 8) | frames[i][5]});
        return w;
    }
    FakeModbusRelaySlave& slave;
    std::mutex mu;
    std::vector<std::vector<uint8_t>> frames;
    std::atomic<bool> real_timeouts{false};
};

struct AsyncRig {
    FakeClock clock;
    FakeModbusRelaySlave slave{1};
    Bus bus{slave};
    ModbusMaster master{bus, 100, 1};
    ModbusWorker worker;
    AsyncModbusRelayDriver drv;
    explicit AsyncRig(bool locked = false) : worker(master, clock, locked), drv("mb1", worker, clock, 1, 8, true) {
        worker.add(&drv);
    }
    void cycle(uint64_t advance_ms = 10) {
        clock.advance_ms(advance_ms);
        worker.run_once();
    }
};

}  // namespace

TEST("modbus async: first contact, command, in-flight readback, verification") {
    AsyncRig r;
    uint32_t m = 0;
    CHECK(r.drv.read_back(m) == HalStatus::Timeout);  // never confirmed
    CHECK(r.drv.set(1, true) == HalStatus::Timeout);  // offline until first contact: ON discarded
    r.cycle();
    CHECK(r.drv.status().online);
    CHECK_EQ(r.drv.status().version, 0x012Cu);
    CHECK_EQ(r.slave.coils(), 0u);
    CHECK(r.drv.set(1, true) == HalStatus::Ok);
    CHECK(r.drv.read_back(m) == HalStatus::Ok);
    CHECK_EQ(m, 1u);                  // in flight: reports the command
    CHECK_EQ(r.slave.coils(), 0u);    // nothing on the bus yet
    r.cycle();
    CHECK_EQ(r.slave.coils(), 1u);
    CHECK(!r.drv.status().pending);
    CHECK(r.drv.read_back(m) == HalStatus::Ok);
    CHECK_EQ(m, 1u);
    // Switch zone: OFF is written before ON (break-before-make inside the module).
    size_t from = r.bus.count();
    r.drv.set(1, false);
    r.drv.set(2, true);
    r.cycle();
    auto w = r.bus.writes(from);
    REQUIRE(w.size() == 2u);
    CHECK((w[0] == std::pair<int, int>{0, 0x0000}));
    CHECK((w[1] == std::pair<int, int>{1, 0xFF00}));
    CHECK_EQ(r.slave.coils(), 2u);
    // all_off uses the single "all relays" frame.
    from = r.bus.count();
    CHECK(r.drv.all_off() == HalStatus::Ok);
    r.cycle();
    w = r.bus.writes(from);
    REQUIRE(w.size() == 1u);
    CHECK((w[0] == std::pair<int, int>{0x00FF, 0x0000}));
    CHECK_EQ(r.slave.coils(), 0u);
}

TEST("modbus async: unconfirmed command reports last known physical state after settle time") {
    AsyncRig r;
    r.cycle();
    r.drv.set(3, true);
    r.cycle();
    REQUIRE(r.slave.coils() == 4u);
    r.slave.ignore_writes(true);  // module ACKs but does not switch
    r.drv.set(3, false);
    r.cycle();
    uint32_t m = 99;
    CHECK(r.drv.read_back(m) == HalStatus::Ok);
    CHECK_EQ(m, 0u);  // still within settle time
    r.clock.advance_ms(AsyncModbusRelayDriver::kSettleMs + 10);
    CHECK(r.drv.read_back(m) == HalStatus::Ok);
    CHECK_EQ(m, 4u);  // relay still on => SafeOutputs sees a mismatch
}

TEST("modbus async: bus loss -> offline, ON discarded, OFF kept and applied on return; stale readback") {
    AsyncRig r;
    r.cycle();
    r.drv.set(1, true);
    r.cycle();
    REQUIRE(r.slave.coils() == 1u);
    r.slave.set_offline(true);
    r.cycle(600);
    r.cycle(600);
    CHECK(!r.drv.status().online);
    uint32_t m = 0;
    CHECK(r.drv.read_back(m) == HalStatus::Timeout);  // settled but stale
    CHECK(r.drv.set(3, true) == HalStatus::Timeout);
    CHECK(r.drv.set(1, false) == HalStatus::Timeout);  // not confirmed, but remembered
    r.clock.advance_ms(AsyncModbusRelayDriver::kSettleMs + 10);
    CHECK(r.drv.read_back(m) == HalStatus::Ok);
    CHECK_EQ(m, 1u);  // last known: relay 1 still on
    r.slave.set_offline(false);
    r.cycle();
    CHECK_EQ(r.slave.coils(), 0u);  // pending OFF applied; relay 3 never switched on
    CHECK(r.drv.status().online);
    CHECK(r.drv.read_back(m) == HalStatus::Ok);
    CHECK_EQ(m, 0u);
}

TEST("modbus async: never re-applies ON without a new command; unsolicited ON is switched off") {
    AsyncRig r;
    r.cycle();
    r.drv.set(2, true);
    r.cycle();
    REQUIRE(r.slave.coils() == 2u);
    size_t from = r.bus.count();
    r.slave.force_coils(0);  // module power cycle / manual reset dropped the relay
    r.cycle(600);
    r.cycle(600);
    for (auto& w : r.bus.writes(from)) CHECK(w.second != 0xFF00);
    CHECK_EQ(r.slave.coils(), 0u);
    uint32_t m = 99;
    CHECK(r.drv.read_back(m) == HalStatus::Ok);
    CHECK_EQ(m, 0u);  // engine commanded ON, module is OFF => mismatch => FAULT upstream
    r.drv.all_off();
    r.cycle();
    r.slave.force_coils(0x10);  // someone switched relay 5 on
    r.cycle(600);
    CHECK_EQ(r.slave.coils(), 0u);
    CHECK_EQ(r.drv.status().unsolicited_off, 1u);
}

TEST("modbus async: locked outputs never write to the bus (read-only monitoring)") {
    AsyncRig r(true);
    r.slave.force_coils(0x81);
    for (int i = 0; i < 5; ++i) r.cycle(600);
    CHECK(r.bus.writes().empty());
    CHECK(r.drv.set(1, true) == HalStatus::NotAvailable);
    CHECK(r.drv.all_off() == HalStatus::NotAvailable);
    uint32_t m = 0;
    CHECK(r.drv.read_back(m) == HalStatus::NotAvailable);
    CHECK_EQ(r.drv.status().confirmed, 0x81u);  // monitored state
    CHECK(r.drv.status().locked);
    CHECK(r.bus.writes().empty());
    CHECK_EQ(r.slave.coils(), 0x81u);
}

TEST("modbus async: engine never waits on a dead bus (worker thread with real timeouts)") {
    AsyncRig r;
    r.cycle();
    r.drv.set(1, true);
    r.cycle();
    r.bus.real_timeouts = true;
    r.slave.set_offline(true);
    std::atomic<bool> run{true};
    std::thread th([&] {
        while (run) {
            r.worker.wait(50);
            r.worker.run_once();  // each cycle blocks ~2 x 100 ms on the dead bus
        }
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    uint64_t worst_us = 0;
    for (int i = 0; i < 50; ++i) {
        auto t0 = std::chrono::steady_clock::now();
        r.drv.all_off();
        r.drv.set(2, true);
        uint32_t m;
        r.drv.read_back(m);
        auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
        if (static_cast<uint64_t>(us) > worst_us) worst_us = static_cast<uint64_t>(us);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    run = false;
    r.worker.stop();
    th.join();
    CHECK(worst_us < 20000);  // engine-side calls stay far below one bus timeout (100 ms)
    printf("    worst engine-side call with dead bus: %llu us\n", static_cast<unsigned long long>(worst_us));
}

TEST("modbus async: controller integration - STOP issues no bus I/O, dead module -> UNKNOWN + FAULT") {
    AsyncRig r;
    r.clock.set_wall(gctest::kMonday0500Local);
    r.cycle();
    FakeOutputDriver local("local", 8, false);
    SafeOutputs outs({&local, &r.drv});
    EventLog log(256);
    Controller ctl(outs, log, 8);
    Config cfg = gctest::base_config();
    cfg.zones[1].output = {"mb1", 1};
    cfg.master.enabled = true;
    cfg.master.output = {"local", 8};
    cfg.master.lead_s = 0;
    cfg.master.lag_s = 0;
    Errors errs;
    REQUIRE(validate_config(cfg, outs.inventory(8), errs));
    BootInfo bi;
    bi.config_loaded = true;
    ctl.boot(std::make_shared<Config>(cfg), bi, r.clock.mono_ms(), r.clock.wall());
    r.cycle();
    auto cmd = [&](CmdType t, uint16_t id = 0, uint32_t dur = 0) {
        Command c;
        c.type = t;
        c.id = id;
        c.duration_s = dur;
        c.mode = Mode::Manual;
        c.origin = Origin::Web;
        return ctl.handle(c, r.clock.mono_ms(), r.clock.wall());
    };
    auto run = [&](uint64_t ms) {
        for (uint64_t t = 0; t < ms; t += 50) {
            r.clock.advance_ms(50);
            ctl.tick(r.clock.mono_ms(), r.clock.wall());
            r.worker.run_once();
        }
    };
    REQUIRE(cmd(CmdType::SetMode).err == Err::Ok);
    REQUIRE(cmd(CmdType::StartZone, 2, 60).err == Err::Ok);
    run(500);
    CHECK_EQ(r.slave.coils(), 1u);
    // The engine only touches memory: no bus frame is produced by STOP itself.
    size_t frames = r.bus.count();
    ctl.stop_all(Origin::Web, "test", r.clock.mono_ms(), r.clock.wall());
    CHECK_EQ(r.bus.count(), frames);
    r.worker.run_once();
    CHECK_EQ(r.slave.coils(), 0u);  // applied by the worker
    // Dead module while watering -> fault, unknown, nothing else starts.
    REQUIRE(cmd(CmdType::SetMode).err == Err::Ok);
    REQUIRE(cmd(CmdType::StartZone, 2, 60).err == Err::Ok);
    run(500);
    REQUIRE(r.slave.coils() == 1u);
    r.slave.set_offline(true);
    run(8000);  // 2 failed polls -> offline -> readback_failed for > 3 s while on -> FAULT
    StatusSnapshot s;
    ctl.fill(s, r.clock.mono_ms(), r.clock.wall());
    CHECK(s.mode == Mode::Fault);
    bool unknown = false;
    for (const auto& o : s.outputs)
        if (o.ref.driver == "mb1" && o.ref.channel == 1) unknown = o.state == OutState::Unknown;
    CHECK(unknown);
    CHECK(cmd(CmdType::StartZone, 1, 30).err != Err::Ok);
    CHECK_EQ(local.physical(), 0u);
    // Bus back: the pending OFF is applied, the fault stays latched.
    r.slave.set_offline(false);
    run(3000);
    CHECK_EQ(r.slave.coils(), 0u);
    ctl.fill(s, r.clock.mono_ms(), r.clock.wall());
    CHECK(s.mode == Mode::Fault);
}
