// Regression tests for findings of the v0.1.0 audit (docs/AUDIT_REPORT.md). Each test reproduced the defect
// before the fix.
#include "gc/api.hpp"
#include "gc/config_boot.hpp"
#include "gc/json.hpp"
#include "gc/engine.hpp"
#include "gc/fake_modbus.hpp"
#include "gc/modbus_async.hpp"
#include "gc/scheduler.hpp"
#include "gc/tz.hpp"
#include "gc/storage.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;
using gctest::Rig;

namespace {

Command mode_cmd(Mode m) {
    Command c;
    c.type = CmdType::SetMode;
    c.mode = m;
    c.origin = Origin::Web;
    return c;
}

// Output driver whose register ignores OFF writes for one channel (ACK without switching).
struct StickyRegisterDriver : IOutputDriver {
    uint32_t reg = 0;
    uint32_t sticky = 0;
    const char* id() const override { return "local"; }
    uint8_t channel_count() const override { return 8; }
    bool simulated() const override { return false; }
    HalStatus set(uint8_t ch, bool on) override {
        uint32_t bit = 1u << (ch - 1);
        if (on) reg |= bit;
        else if (!(sticky & bit)) reg &= ~bit;
        return HalStatus::Ok;
    }
    HalStatus all_off() override {
        reg &= sticky;
        return HalStatus::Ok;
    }
    HalStatus read_back(uint32_t& m) override {
        m = reg;
        return HalStatus::Ok;
    }
};

}  // namespace

TEST("audit SAFE-1: master valve - second cycle after a pause does not fault") {
    Config c = gctest::base_config();
    c.master.enabled = true;
    c.master.output = {"local", 8};
    c.master.lead_s = 2;
    c.master.lag_s = 3;
    Rig r(true, c);
    REQUIRE(r.arm().err == Err::Ok);
    REQUIRE(r.start_zone(1, 10).err == Err::Ok);
    r.run_ms(2000 + 10000 + 3100);
    REQUIRE(r.phys() == 0u);
    REQUIRE(r.ctl->mode() == Mode::Manual);
    r.run_ms(60000);  // pause between cycles
    REQUIRE(r.start_zone(1, 10).err == Err::Ok);
    CHECK(r.on(8));
    r.run_ms(100);
    CHECK(r.ctl->mode() == Mode::Manual);
    CHECK(!r.ctl->alarms().has("supervisor_master_without_zone"));
    r.run_ms(2000);
    CHECK(r.on(1));
    // The idle supervision itself still works: master on without a zone for too long -> fault.
    r.run_ms(10000 + 3100);
    CHECK_EQ(r.phys(), 0u);
}

TEST("audit SAFE-2: STOP function assigned to an already active input stops and blocks starts") {
    Rig r;
    auto feed = [&](uint32_t mask, uint64_t ms = 10) {
        r.clock.advance_ms(ms);
        r.ctl->update_inputs(mask, true, r.clock.mono_ms(), r.clock.wall());
        r.tick();
    };
    for (int i = 0; i < 10; ++i) feed(1u << 2);  // DI3 active (no function yet)
    REQUIRE(r.arm(Mode::Auto).err == Err::Ok);
    auto next = std::make_shared<Config>(r.ctl->config());
    next->inputs[2].function = InputFunction::Stop;
    next->revision = r.ctl->config().revision + 1;
    Command ac;
    ac.type = CmdType::ApplyConfig;
    ac.config = next;
    ac.expected_revision = r.ctl->config().revision;
    REQUIRE(r.cmd(ac).err == Err::Ok);
    feed(1u << 2);
    CHECK(r.ctl->mode() == Mode::Disarmed);
    CHECK(r.arm().err == Err::StopInputActive);
    feed(1u << 2);
    CHECK_EQ(r.phys(), 0u);
}

TEST("audit SAFE-2: STOP pressed during an input read error is honoured") {
    Config c = gctest::base_config();
    c.inputs[2].function = InputFunction::Stop;
    Rig r(true, c);
    auto feed = [&](uint32_t mask, bool ok) {
        r.clock.advance_ms(10);
        r.ctl->update_inputs(mask, ok, r.clock.mono_ms(), r.clock.wall());
        r.tick();
    };
    for (int i = 0; i < 10; ++i) feed(0, true);
    REQUIRE(r.arm().err == Err::Ok);
    REQUIRE(r.start_zone(1, 120).err == Err::Ok);
    REQUIRE(r.on(1));
    feed(0, false);  // read error: STOP input unknown -> stop (fail-safe)
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.ctl->mode() == Mode::Disarmed);
    for (int i = 0; i < 20; ++i) feed(1u << 2, true);  // pressed and held
    CHECK(r.start_zone(1, 60).err != Err::Ok);
    CHECK_EQ(r.phys(), 0u);
}

TEST("audit SAFE-6: unreadable rain sensor skips scheduled runs") {
    Config c = gctest::base_config();
    c.inputs[1].function = InputFunction::Rain;
    Rig r(true, c);
    REQUIRE(r.arm(Mode::Auto).err == Err::Ok);
    // Inputs fail from 05:59 to past 06:00 (program start).
    for (int i = 0; i < 3 * 60 * 10; ++i) {
        r.clock.advance_ms(100);
        r.ctl->update_inputs(0, false, r.clock.mono_ms(), r.clock.wall());
        r.tick();
        if (r.clock.wall().utc >= gctest::kMonday0500Local + 3600 + 60) break;
        if (r.clock.wall().utc < gctest::kMonday0500Local + 3600 - 60) r.clock.set_wall(gctest::kMonday0500Local + 3600 - 60);
    }
    CHECK_EQ(r.phys(), 0u);
    CHECK(r.count_events(EventType::ProgramSkipped, "rain_unknown") == 1);
}

TEST("audit SAFE-3: commands queued before STOP are cancelled, alarms still processed") {
    FakeClock clock;
    clock.set_wall(gctest::kMonday0500Local);
    FakeOutputDriver d{"local", 8, false};
    FakeInputDriver di{8};
    SafeOutputs so{{&d}};
    EventLog log;
    Engine e(clock, so, &di, log, 8);
    e.boot(std::make_shared<Config>(gctest::base_config()));
    e.bus().post(mode_cmd(Mode::Manual));
    Command s;
    s.type = CmdType::StartZone;
    s.id = 1;
    s.duration_s = 300;
    e.bus().post(s);
    Command al;
    al.type = CmdType::ReportAlarm;
    al.code = "test_alarm";
    al.severity = Severity::Warning;
    e.bus().post(al);
    e.bus().request_stop(Origin::Web, clock.mono_ms());
    clock.advance_ms(20);
    e.step(0);
    CHECK_EQ(d.physical(), 0u);
    CHECK(e.snapshot()->mode == Mode::Disarmed);
    CHECK(e.controller().alarms().has("test_alarm"));
    // Commands enqueued after the STOP request are executed normally.
    e.bus().post(mode_cmd(Mode::Manual));
    e.bus().post(s);
    clock.advance_ms(20);
    e.step(0);
    CHECK(e.snapshot()->mode == Mode::Manual);
    CHECK_EQ(d.physical(), 1u);
}

TEST("audit ARCH-3: OFF acknowledged but still on in readback stays UNKNOWN, nothing else starts") {
    FakeClock clock;
    clock.set_wall(gctest::kMonday0500Local);
    StickyRegisterDriver d;
    SafeOutputs outs({&d});
    EventLog log(256);
    Controller ctl(outs, log, 8);
    BootInfo bi;
    bi.config_loaded = true;
    ctl.boot(std::make_shared<Config>(gctest::base_config()), bi, clock.mono_ms(), clock.wall());
    auto cmd = [&](Command c) { return ctl.handle(c, clock.mono_ms(), clock.wall()); };
    REQUIRE(cmd(mode_cmd(Mode::Manual)).err == Err::Ok);
    Command z;
    z.type = CmdType::StartZone;
    z.id = 1;
    z.duration_s = 60;
    z.origin = Origin::Web;
    REQUIRE(cmd(z).err == Err::Ok);
    REQUIRE(d.reg == 1u);
    d.sticky = 1;  // zone 1 register no longer switches off
    Command st;
    st.type = CmdType::StopZone;
    st.id = 1;
    st.origin = Origin::Web;
    cmd(st);
    CHECK(outs.state({"local", 1}) == OutState::Unknown);
    CHECK(!outs.all_confirmed_off());
    for (int i = 0; i < 50; ++i) {
        clock.advance_ms(100);
        ctl.tick(clock.mono_ms(), clock.wall());
    }
    StatusSnapshot s;
    ctl.fill(s, clock.mono_ms(), clock.wall());
    CHECK(s.mode == Mode::Fault);
    Command ack;
    ack.type = CmdType::AckAllAlarms;
    ack.origin = Origin::Web;
    cmd(ack);
    for (int i = 0; i < 20; ++i) {
        clock.advance_ms(100);
        ctl.tick(clock.mono_ms(), clock.wall());
    }
    CHECK(cmd(mode_cmd(Mode::Manual)).err != Err::Ok);  // cannot re-arm while the register is on
    z.id = 2;
    CHECK(cmd(z).err != Err::Ok);
    CHECK_EQ(d.reg, 1u);
}

TEST("audit RS485-2: async output OFF must be confirmed before another output switches on") {
    FakeClock clock;
    clock.set_wall(gctest::kMonday0500Local);
    FakeModbusRelaySlave slave(1);
    ModbusMaster master(slave, 50, 1);
    ModbusWorker worker(master, clock, false);
    AsyncModbusRelayDriver mb("mb1", worker, clock, 1, 8, true);
    worker.add(&mb);
    worker.run_once();
    FakeOutputDriver local("local", 8, false);
    SafeOutputs outs({&local, &mb});
    EventLog log(256);
    Controller ctl(outs, log, 8);
    Config cfg = gctest::base_config();
    cfg.zones[0].output = {"mb1", 1};
    cfg.limits.gap_s = 0;
    cfg.master.enabled = true;
    cfg.master.output = {"local", 8};
    cfg.master.lead_s = 0;
    cfg.master.lag_s = 0;
    Errors errs;
    REQUIRE(validate_config(cfg, outs.inventory(8), errs));
    BootInfo bi;
    bi.config_loaded = true;
    ctl.boot(std::make_shared<Config>(cfg), bi, clock.mono_ms(), clock.wall());
    worker.run_once();
    auto cmd = [&](Command c) { return ctl.handle(c, clock.mono_ms(), clock.wall()); };
    REQUIRE(cmd(mode_cmd(Mode::Manual)).err == Err::Ok);
    Command z;
    z.type = CmdType::StartZone;
    z.id = 1;
    z.duration_s = 2;
    z.origin = Origin::Web;
    REQUIRE(cmd(z).err == Err::Ok);
    z.id = 2;
    z.duration_s = 30;
    REQUIRE(cmd(z).err == Err::Ok);  // queued behind zone 1
    worker.run_once();
    REQUIRE(slave.coils() == 1u);
    // Zone 1 ends; the worker is stalled, so its OFF is not confirmed yet.
    for (int i = 0; i < 25; ++i) {
        clock.advance_ms(100);
        ctl.tick(clock.mono_ms(), clock.wall());
    }
    CHECK(outs.pending());
    CHECK_EQ(local.physical() & 2u, 0u);  // zone 2 (local) waits for the confirmation
    CHECK(!outs.all_confirmed_off());
    worker.run_once();                // OFF applied and verified
    CHECK_EQ(slave.coils(), 0u);
    clock.advance_ms(100);
    ctl.tick(clock.mono_ms(), clock.wall());
    CHECK_EQ(local.physical() & 2u, 2u);  // now zone 2 starts
    CHECK(ctl.mode() == Mode::Manual);
}

TEST("audit RST-1: config saved after a fallback to defaults survives the next reboot") {
    MemKv kv;
    ConfigStore store(kv);
    Inventory inv;
    OutputDriverInfo odi;
    odi.id = "local";
    odi.channels = 8;
    inv.outputs.push_back(odi);
    inv.inputs = 8;
    Config bad = gctest::base_config();
    bad.zones[0].output = {"ext", 1};  // valid elsewhere, invalid with this inventory
    REQUIRE(store.save(config_to_json(bad).dump(), 7));
    Config older = gctest::base_config();
    REQUIRE(store.save(config_to_json(older).dump(), 6));
    BootInfo bi;
    ConfigBootResult r = load_boot_config(store, inv, bi);
    CHECK(bi.config_corrupt);
    CHECK(!bi.config_loaded);
    CHECK(!r.error.empty());
    CHECK_EQ(r.cfg->revision, 7u);  // defaults continue after the highest stored revision
    // The operator saves a new configuration (revision + 1); it must win on the next boot.
    Config fixed = gctest::base_config();
    fixed.zones[0].name = "fixed";
    REQUIRE(store.save(config_to_json(fixed).dump(), r.cfg->revision + 1));
    BootInfo bi2;
    ConfigBootResult r2 = load_boot_config(store, inv, bi2);
    CHECK(bi2.config_loaded);
    CHECK_EQ(r2.cfg->revision, 8u);
    CHECK(r2.cfg->zones[0].name == "fixed");
}

TEST("audit API-1/API-7: deep nesting and NUL escapes are rejected before parsing") {
    CHECK(!Json::parse(std::string(1001, '[')));
    CHECK(!Json::parse("{\"a\":" + std::string(20, '[') + std::string(20, ']') + "}"));
    CHECK(static_cast<bool>(Json::parse("{\"a\":[[[[1]]]],\"b\":\"[[[[[[[[[[[[[[[[[[[[\"}")));
    CHECK(!Json::parse("{\"password\":\"CorrectHorse1\\u0000junk\"}"));
    CHECK(static_cast<bool>(Json::parse("{\"p\":\"a\\\\u0000\"}")));  // escaped backslash, not a NUL escape
}

TEST("audit API-3: host, origin and content-type policy") {
    CHECK(ApiRouter::host_allowed("192.168.1.20"));
    CHECK(ApiRouter::host_allowed("192.168.1.20:8080"));
    CHECK(ApiRouter::host_allowed("[fe80::1]:80"));
    CHECK(ApiRouter::host_allowed("localhost:18080"));
    CHECK(ApiRouter::host_allowed("gardencontrol"));
    CHECK(ApiRouter::host_allowed("gc-a1b2c3.local"));
    CHECK(ApiRouter::host_allowed("ogrod.home.arpa"));
    CHECK(!ApiRouter::host_allowed("evil.example"));
    CHECK(!ApiRouter::host_allowed("127.0.0.1.evil.example"));
    CHECK(!ApiRouter::host_allowed(""));
}

TEST("audit MQTT-1: a reused request_id never swallows a stop and only dedupes the same command") {
    Rig r;
    REQUIRE(r.arm().err == Err::Ok);
    REQUIRE(r.start_zone(1, 60, "same1").err == Err::Ok);
    REQUIRE(r.on(1));
    Command st;
    st.type = CmdType::StopZone;
    st.id = 1;
    st.origin = Origin::Mqtt;
    st.request_id = "same1";
    CommandResult res = r.cmd(st);
    CHECK(!res.duplicate);
    CHECK_EQ(r.phys(), 0u);
    CommandResult again = r.start_zone(2, 60, "same1");  // different target: not a duplicate
    CHECK(!again.duplicate);
    CHECK(r.start_zone(2, 60, "same1").duplicate);       // same command again: duplicate
}

TEST("audit SCHED-1: a program that validates is not skipped as cycle_limit; adjust_pct is budgeted") {
    Inventory inv;
    inv.outputs.push_back({"local", 8, false});
    inv.inputs = 8;
    {
        Config c = gctest::base_config();
        c.limits.zone_max_s = 300;
        c.limits.cycle_max_s = 600;
        c.programs[0].steps = {{1, 299}, {2, 299}};  // 299 + 2 + 299 = 600
        Errors errs;
        REQUIRE(validate_config(c, inv, errs));
        Rig r(true, c);
        REQUIRE(r.arm(Mode::Auto).err == Err::Ok);
        r.run_ms(3700000, 1000);
        CHECK_EQ(r.count_events(EventType::ProgramQueued), 1);
        CHECK_EQ(r.count_events(EventType::ProgramSkipped, "cycle_limit"), 0);
    }
    {
        Config c = gctest::base_config();
        c.limits.cycle_max_s = 1800;
        c.limits.zone_max_s = 1800;
        c.zones[0].max_s = 1000;
        c.zones[1].max_s = 1000;
        c.programs[0].steps = {{1, 899}, {2, 899}};
        Errors errs;
        CHECK(validate_config(c, inv, errs));
        c.adjust_pct = 200;  // 1000 + 2 + 1000 > 1800: rejected up front instead of skipped at 06:00
        errs.clear();
        CHECK(!validate_config(c, inv, errs));
    }
    {
        Config c = gctest::base_config();
        c.master.enabled = true;
        c.master.output = {"local", 8};
        c.master.lead_s = 5;
        c.master.lag_s = 5;
        c.limits.zone_max_s = 300;
        c.limits.cycle_max_s = 300;
        c.programs[0].steps = {{1, 295}};
        Errors errs;
        CHECK(!validate_config(c, inv, errs));  // 295 + lead + lag > 300
    }
}

TEST("audit SCHED-5: adjust_pct dropping a step is logged") {
    Config c = gctest::base_config();
    c.adjust_pct = 1;
    c.programs[0].steps = {{1, 49}, {2, 150}};
    Rig r(true, c);
    REQUIRE(r.arm(Mode::Auto).err == Err::Ok);
    r.run_ms(3700000, 1000);
    CHECK_EQ(r.count_events(EventType::Info, "step_skipped_adjust"), 1);
}

TEST("audit SCHED-2: dedupe ring keeps its eviction order across export/import") {
    PosixTz tz;
    REQUIRE(parse_posix_tz("UTC0", tz));
    Config cfg;
    Program a;
    a.id = 1;
    a.name = "A";
    a.enabled = true;
    a.steps = {{1, 30}};
    a.weekdays = 0x7F;
    for (int h = 0; h < 24; h += 3) a.start_minutes.push_back(static_cast<uint16_t>(h * 60));
    Program b = a;
    b.id = 2;
    b.start_minutes = {60};
    cfg.programs = {a};
    const int64_t day0 = days_from_civil(2026, 6, 1) * 86400;
    auto run_until = [&](Scheduler& s, int64_t& t, int64_t until, std::vector<DueOccurrence>& all) {
        std::vector<DueOccurrence> due;
        std::vector<ScheduleNote> notes;
        while (t < until) {
            t += 30;
            due.clear();
            s.evaluate(cfg, tz, {true, t}, due, notes);
            all.insert(all.end(), due.begin(), due.end());
        }
    };
    Scheduler s1;
    std::vector<DueOccurrence> all, d;
    std::vector<ScheduleNote> n;
    int64_t t = day0 - 60;
    s1.evaluate(cfg, tz, {true, t}, d, n);
    run_until(s1, t, day0 + 16 * 86400 + 60, all);
    REQUIRE(all.size() == 129u);  // ring (128) wrapped once
    std::string persisted = s1.export_fired();
    cfg.programs = {a, b};
    Scheduler rebooted;
    rebooted.import_fired(persisted);
    std::vector<DueOccurrence> fired;
    int64_t tt = day0 + 16 * 86400 + 60;
    rebooted.evaluate(cfg, tz, {true, tt}, d, n);
    run_until(rebooted, tt, day0 + 16 * 86400 + 3600 + 30, fired);  // B fires at 01:00
    tt = day0 + 16 * 86400 - 60;                                     // clock steps back to 23:59
    rebooted.evaluate(cfg, tz, {true, tt}, d, n);
    run_until(rebooted, tt, day0 + 16 * 86400 + 120, fired);
    int repeats = 0;
    for (const auto& f : fired)
        if (f.program_id == 1 && f.minute == 0) ++repeats;
    CHECK_EQ(repeats, 0);
}

TEST("audit SCHED-6: DST state at New Year for rules whose transitions cross the year boundary") {
    PosixTz tz;
    REQUIRE(parse_posix_tz("<AAA>-5<BBB>,M10.1.4/22,M12.5.4/26", tz));
    // DST ends 2010-01-01 02:00 local DST (= 2009-12-31T20:00Z): before that the offset is +06:00.
    CHECK_EQ(utc_offset_at(tz, 1262286137), 6 * 3600);  // 2009-12-31T19:02:17Z
    CHECK_EQ(utc_offset_at(tz, 1262296800), 5 * 3600);  // 2009-12-31T22:00Z
    PosixTz waw;
    REQUIRE(parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0/3", waw));
    CHECK_EQ(utc_offset_at(waw, 1782864000), 7200);  // 2026-07-01
    CHECK_EQ(utc_offset_at(waw, 1767225600), 3600);  // 2026-01-01
}

TEST("audit RS485-3: zones on remote (Modbus) outputs require a local master valve") {
    Inventory inv;
    inv.outputs.push_back({"local", 8, false, false});
    inv.outputs.push_back({"mb1", 8, true, true});
    inv.inputs = 8;
    Config c = gctest::base_config();
    c.zones[1].output = {"mb1", 1};
    Errors errs;
    CHECK(!validate_config(c, inv, errs));
    c.master.enabled = true;
    c.master.output = {"mb1", 2};  // master on the bus is not enough
    errs.clear();
    CHECK(!validate_config(c, inv, errs));
    c.master.output = {"local", 8};
    errs.clear();
    CHECK(validate_config(c, inv, errs));
}

TEST("audit RACE-1: a command whose caller timed out before it started is never executed") {
    CommandBus bus(4);
    Command c = mode_cmd(Mode::Manual);
    CommandResult r = bus.call(c, 20);  // nobody serves the queue
    CHECK(r.err == Err::Timeout);
    Command got;
    std::shared_ptr<CommandBus::Pending> slot;
    uint32_t gen = 0;
    REQUIRE(bus.pop(got, slot, gen));
    CHECK(!bus.begin(slot));  // the engine must skip it
    // Fire-and-forget commands have no caller to time out.
    bus.post(c);
    REQUIRE(bus.pop(got, slot, gen));
    CHECK(bus.begin(slot));
}

TEST("audit MEM-2: request parse trees are bounded (node count) and the config store saves from RAM metadata") {
    std::string flat = "[";
    for (int i = 0; i < 5000; ++i) flat += "1,";
    flat += "1]";
    CHECK(!Json::parse(flat));  // 24 KB of tiny values would need ~200 KB of cJSON nodes on the device
    CHECK(static_cast<bool>(Json::parse(config_to_json(gctest::base_config()).dump())));
    MemKv kv;
    ConfigStore store(kv);
    REQUIRE(store.save("{\"a\":1}", 1));
    REQUIRE(store.save("{\"a\":2}", 2));
    REQUIRE(store.save("{\"a\":3}", 3));  // overwrites revision 1, keeps 2
    std::string p;
    uint32_t rev = 0;
    CHECK(store.load(p, rev) == ConfigStore::Load::Ok);
    CHECK_EQ(rev, 3u);
    CHECK(p == "{\"a\":3}");
    CHECK_EQ(store.max_revision(), 3u);
}

TEST("audit HW-6: an output expander reset raises an alarm; a zone believed ON faults") {
    Rig r(true);
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    r.local.power_on_reset();  // idle: warning only
    r.run_ms(2000);
    CHECK(r.ctl->alarms().has("output_driver_reset"));
    CHECK(r.ctl->mode() != Mode::Fault);
    REQUIRE(r.start_zone(1, 120).err == Err::Ok);
    r.run_ms(3000);
    REQUIRE(r.phys() != 0u);
    r.local.power_on_reset();  // while watering: the zone went OFF behind our back
    r.run_ms(2000);
    CHECK(r.ctl->mode() == Mode::Fault);
    CHECK_EQ(r.phys(), 0u);
}

TEST("audit FSIM-1: zones on a driver failing its readback are refused or skipped before the master opens") {
    Config c = gctest::base_config();
    c.master.enabled = true;
    c.master.output = {"local", 8};
    c.master.lead_s = 1;
    c.master.lag_s = 1;
    Rig r(true, c);
    REQUIRE(r.arm(Mode::Manual).err == Err::Ok);
    r.local.fail_reads(true);
    r.run_ms(2000);
    CHECK(r.start_zone(1, 60).err == Err::OutputUnavailable);
    CHECK_EQ(r.phys(), 0u);
    r.local.fail_reads(false);
    r.run_ms(2000);
    CHECK(r.start_zone(1, 60).err == Err::Ok);
    r.run_ms(3000);
    CHECK(r.phys() != 0u);
    CHECK(r.ctl->mode() == Mode::Manual);
}
