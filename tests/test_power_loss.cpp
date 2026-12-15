// Power-loss policy (ADR-040): re-arming and finishing an interrupted run after a power-on or brownout reset.
#include <functional>
#include <memory>
#include <string>

#include "gc/engine.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

constexpr int64_t kT0 = gctest::kMonday0500Local;  // program 1 starts at 06:00 local = kT0 + 3600

Config pl_config(bool rearm = true, bool resume = true) {
    Config c = gctest::base_config();
    c.revision = 5;
    c.power_loss.rearm = rearm;
    c.power_loss.resume = resume;
    return c;
}

// One power cycle of the device: fresh drivers, clock and engine. Only `nvs` (the saved record) survives.
struct Device {
    FakeClock clock;
    FakeOutputDriver local{"local", 8, false};
    FakeInputDriver di{8};
    SafeOutputs outs{{&local}};
    EventLog log{4096};
    Engine e{clock, outs, &di, log, 8};
    std::string& nvs;

    // wall_utc 0 = no valid time at start (no RTC battery, SNTP not yet synced).
    Device(std::string& store, const Config& cfg, const char* reason, int64_t wall_utc,
           const std::function<void(Device&)>& before_boot = nullptr)
        : nvs(store) {
        if (wall_utc) clock.set_wall(wall_utc);
        if (before_boot) before_boot(*this);
        if (!nvs.empty()) CHECK(e.controller().import_power_state(nvs));
        e.set_power_persist([this](const std::string& s) { nvs = s; });
        BootInfo bi;
        bi.reset_reason = reason;
        bi.config_loaded = true;
        e.boot(std::make_shared<Config>(cfg), bi);
    }
    void run_s(uint32_t s) {
        for (uint32_t i = 0; i < s * 10; ++i) {
            clock.advance_ms(100);
            e.step(0);
        }
    }
    CommandResult handle(Command c) {
        c.origin = Origin::Web;
        CommandResult r = e.controller().handle(c, clock.mono_ms(), clock.wall());
        e.step(0);
        return r;
    }
    CommandResult arm(Mode m) {
        Command c;
        c.type = CmdType::SetMode;
        c.mode = m;
        return handle(c);
    }
    CommandResult start_zone(uint16_t id, uint32_t dur) {
        Command c;
        c.type = CmdType::StartZone;
        c.id = id;
        c.duration_s = dur;
        return handle(c);
    }
    CommandResult start_program(uint16_t id) {
        Command c;
        c.type = CmdType::StartProgram;
        c.id = id;
        return handle(c);
    }
    std::shared_ptr<const StatusSnapshot> snap() const { return e.snapshot(); }
    int count(EventType t, const std::string& code, const char* detail = nullptr, uint32_t* value = nullptr) const {
        int n = 0;
        for (const Event& ev : log.since(0, 4096)) {
            if (ev.type != t || ev.code != code || (detail && ev.detail != detail)) continue;
            if (value) *value = ev.value;
            ++n;
        }
        return n;
    }
    bool has(EventType t, const std::string& code, const char* detail = nullptr, uint32_t* value = nullptr) const {
        return count(t, code, detail, value) > 0;
    }
};

}  // namespace

TEST("power loss: by default the controller starts disarmed and the history closes the interrupted zone") {
    std::string nvs;
    const Config cfg = pl_config(false, false);
    {
        Device d(nvs, cfg, "poweron", kT0);
        CHECK(d.arm(Mode::Auto).err == Err::Ok);
        CHECK(d.start_zone(1, 120).err == Err::Ok);
        d.run_s(45);
        CHECK(d.local.physical() & 1u);
    }
    Device d(nvs, cfg, "poweron", kT0 + 60);
    d.run_s(15);
    CHECK(d.snap()->mode == Mode::Disarmed);
    CHECK_EQ(d.local.physical(), 0u);
    uint32_t ran = 0;
    CHECK(d.has(EventType::ZoneStopped, "interrupted", "poweron", &ran));
    CHECK_EQ(ran, 30u);  // the last checkpoint (every 30 s), not the full 45 s
    CHECK(!d.has(EventType::Info, "power_rearmed"));
    CHECK(!d.has(EventType::Info, "power_rearm_skipped"));
}

TEST("power loss: re-arms the previous mode only after a poweron or brownout reset") {
    struct Case {
        const char* reason;
        bool rearm;
    };
    for (const Case& k : {Case{"poweron", true}, Case{"brownout", true}, Case{"sw", false}, Case{"panic", false},
                          Case{"task_wdt", false}, Case{"int_wdt", false}, Case{"usb", false}, Case{"ext", false}}) {
        for (Mode m : {Mode::Auto, Mode::Manual}) {
            std::string nvs;
            const Config cfg = pl_config(true, false);
            {
                Device d(nvs, cfg, "poweron", kT0);
                CHECK(d.arm(m).err == Err::Ok);
                d.run_s(1);
            }
            Device d(nvs, cfg, k.reason, kT0 + 10);
            d.run_s(1);
            CHECK(d.snap()->mode == (k.rearm ? m : Mode::Disarmed));
            CHECK(d.has(EventType::Info, "power_rearmed", to_string(m)) == k.rearm);
            CHECK_EQ(d.local.physical(), 0u);
        }
    }
}

TEST("power loss: no re-arm after a disarm, from service mode or FAULT, with another configuration or when off") {
    const Config cfg = pl_config(true, false);
    auto armed_then = [&](const std::function<void(Device&)>& before_loss, std::string& nvs) {
        Device d(nvs, cfg, "poweron", kT0);
        CHECK(d.arm(Mode::Auto).err == Err::Ok);
        before_loss(d);
        d.run_s(1);
    };
    {
        std::string nvs;
        armed_then([](Device& d) { CHECK(d.arm(Mode::Disarmed).err == Err::Ok); }, nvs);
        Device d(nvs, cfg, "poweron", kT0 + 10);
        d.run_s(1);
        CHECK(d.snap()->mode == Mode::Disarmed);
        CHECK(!d.has(EventType::Info, "power_rearm_skipped"));
    }
    {
        std::string nvs;
        armed_then([](Device& d) { CHECK(d.arm(Mode::Service).err == Err::Ok); }, nvs);
        Device d(nvs, cfg, "poweron", kT0 + 10);
        d.run_s(1);
        CHECK(d.snap()->mode == Mode::Disarmed);
    }
    {
        std::string nvs;
        armed_then([](Device&) {}, nvs);
        Config other = cfg;
        other.revision = 6;  // saved again (or an older copy recovered) since the record was written
        Device d(nvs, other, "poweron", kT0 + 10);
        d.run_s(1);
        CHECK(d.snap()->mode == Mode::Disarmed);
        CHECK(d.has(EventType::Info, "power_rearm_skipped", "config_changed"));
    }
    {
        std::string nvs;
        armed_then([](Device&) {}, nvs);
        Device d(nvs, cfg, "poweron", kT0 + 10, [](Device& x) { x.local.fail_writes(true); });
        d.run_s(1);
        CHECK(d.snap()->mode == Mode::Fault);
        CHECK(d.has(EventType::Info, "power_rearm_skipped", "fault"));
    }
    {
        std::string nvs;
        armed_then([](Device&) {}, nvs);
        Device d(nvs, pl_config(false, false), "poweron", kT0 + 10);
        d.run_s(1);
        CHECK(d.snap()->mode == Mode::Disarmed);
        CHECK(!d.has(EventType::Info, "power_rearm_skipped"));
    }
}

TEST("power loss: re-arming waits for debounced inputs; a pressed or unreadable STOP input prevents it") {
    Config cfg = pl_config(true, false);
    cfg.inputs[2].function = InputFunction::Stop;
    cfg.inputs[2].debounce_ms = 500;
    auto armed = [&](std::string& nvs) {
        Device d(nvs, cfg, "poweron", kT0);
        d.run_s(1);
        CHECK(d.arm(Mode::Auto).err == Err::Ok);
        d.run_s(1);
    };
    {
        std::string nvs;
        armed(nvs);
        Device d(nvs, cfg, "poweron", kT0 + 10);
        d.run_s(2);
        CHECK(d.snap()->mode == Mode::Auto);  // not undone by the STOP input reading unknown right after start
        CHECK(!d.has(EventType::StopAll, "input_stop"));
    }
    {
        std::string nvs;
        armed(nvs);
        Device d(nvs, cfg, "poweron", kT0 + 10, [](Device& x) { x.di.set(3, true); });
        d.run_s(15);
        CHECK(d.snap()->mode == Mode::Disarmed);
        CHECK(d.has(EventType::Info, "power_rearm_skipped"));
    }
    {
        std::string nvs;
        armed(nvs);
        Device d(nvs, cfg, "poweron", kT0 + 10, [](Device& x) { x.di.fail(true); });
        d.run_s(5);
        CHECK(d.snap()->rearm_pending);
        d.run_s(10);
        CHECK(d.snap()->mode == Mode::Disarmed);
        CHECK(!d.snap()->rearm_pending);
        CHECK(d.has(EventType::Info, "power_rearm_skipped", "stop_input_active"));
    }
}

TEST("power loss: resume finishes the interrupted zone with its remaining time, then the rest of the program") {
    std::string nvs;
    const Config cfg = pl_config();
    {
        Device d(nvs, cfg, "poweron", kT0);
        CHECK(d.arm(Mode::Auto).err == Err::Ok);
        CHECK(d.start_program(1).err == Err::Ok);  // zone 1 for 60 s, zone 2 for 120 s
        d.run_s(45);
        CHECK(d.local.physical() == 1u);
    }
    Device d(nvs, cfg, "poweron", kT0 + 45 + 300);  // five-minute outage
    d.run_s(1);
    auto s = d.snap();
    CHECK(s->mode == Mode::Auto);
    REQUIRE(s->has_current);
    CHECK_EQ(s->current.zone_id, 1);
    CHECK_EQ(s->current.duration_s, 30u);  // 60 s step, 30 s of it saved as watered
    REQUIRE(s->queue.size() == 1u);
    CHECK_EQ(s->queue[0].zone_id, 2);
    CHECK_EQ(s->queue[0].duration_s, 120u);
    CHECK(s->current.program_run == s->queue[0].program_run);
    CHECK_EQ(d.local.physical(), 1u);
    uint32_t late = 0;
    CHECK(d.has(EventType::Info, "power_resumed", "2 steps", &late));
    CHECK(late >= 300u && late <= 330u);
    CHECK(d.has(EventType::ZoneStopped, "interrupted", "poweron"));
    CHECK(d.has(EventType::ProgramFinished, "interrupted", "poweron"));
    d.run_s(33);  // 30 s of zone 1, 2 s gap
    CHECK_EQ(d.local.physical(), 2u);
    d.run_s(125);
    CHECK_EQ(d.local.physical(), 0u);
    CHECK(d.snap()->phase == Phase::Idle);
    CHECK(d.snap()->mode == Mode::Auto);
    CHECK(d.has(EventType::ProgramFinished, "completed"));
    CHECK_EQ(d.count(EventType::ProgramStarted, "started"), 1);  // the resumed run; the first one is in its own log
}

TEST("power loss: without a clock the resume waits for SNTP, keeps its deadline and gives up after the window") {
    const Config cfg = pl_config();
    auto interrupted = [&](std::string& nvs) {  // checkpoint at kT0 + 30, power lost at kT0 + 45
        Device d(nvs, cfg, "poweron", kT0);
        CHECK(d.arm(Mode::Manual).err == Err::Ok);
        CHECK(d.start_zone(2, 240).err == Err::Ok);
        d.run_s(45);
    };
    {
        std::string nvs;
        interrupted(nvs);
        Device d(nvs, cfg, "poweron", 0);
        d.run_s(120);
        auto s = d.snap();
        CHECK(s->mode == Mode::Manual);  // re-arming does not need the clock
        CHECK(s->resume_pending);
        CHECK(s->resume_until_utc >= kT0 + 30 + 3600 && s->resume_until_utc <= kT0 + 31 + 3600);
        CHECK_EQ(d.local.physical(), 0u);
        d.clock.set_wall(kT0 + 45 + 600);  // SNTP after a ten-minute outage
        d.run_s(1);
        CHECK_EQ(d.local.physical(), 2u);
        REQUIRE(d.snap()->has_current);
        CHECK_EQ(d.snap()->current.duration_s, 210u);
        CHECK(!d.snap()->resume_pending);
    }
    {
        std::string nvs;
        interrupted(nvs);
        Device d(nvs, cfg, "poweron", 0);
        d.run_s(3599);
        CHECK(d.snap()->resume_pending);
        d.run_s(2);
        CHECK(!d.snap()->resume_pending);
        CHECK(d.has(EventType::Info, "power_resume_skipped", "time_unknown"));
        d.clock.set_wall(kT0 + 1800);
        d.run_s(5);
        CHECK_EQ(d.local.physical(), 0u);
        CHECK(d.snap()->mode == Mode::Manual);
    }
    {
        // A second outage while waiting: the record still holds the run and the first interruption's time.
        std::string nvs;
        interrupted(nvs);
        {
            Device d(nvs, cfg, "poweron", 0);
            d.run_s(60);
            CHECK(d.snap()->resume_pending);
        }
        Device d(nvs, cfg, "brownout", kT0 + 45 + 1200);
        d.run_s(1);
        CHECK_EQ(d.local.physical(), 2u);
        CHECK_EQ(d.count(EventType::ZoneStopped, "interrupted"), 0);  // logged at the previous boot already
        uint32_t late = 0;
        CHECK(d.has(EventType::Info, "power_resumed", nullptr, &late));
        CHECK(late >= 1200u && late <= 1220u);
    }
    {
        std::string nvs;
        interrupted(nvs);
        Device d(nvs, cfg, "poweron", kT0 + 45 + 2 * 3600);  // outage longer than the 60 min window
        d.run_s(5);
        CHECK(d.has(EventType::Info, "power_resume_skipped", "expired"));
        CHECK_EQ(d.local.physical(), 0u);
        CHECK(d.snap()->mode == Mode::Manual);
    }
}

TEST("power loss: STOP or a configuration change while waiting cancel the resume; rain skips a scheduled run") {
    std::string nvs;
    Config cfg = pl_config();
    cfg.inputs[1].function = InputFunction::Rain;
    cfg.inputs[1].debounce_ms = 0;
    {
        Device d(nvs, cfg, "poweron", kT0);
        CHECK(d.arm(Mode::Auto).err == Err::Ok);
        CHECK(d.start_zone(1, 200).err == Err::Ok);
        d.run_s(40);
    }
    const std::string saved = nvs;
    {
        Device d(nvs, cfg, "poweron", 0);
        d.run_s(5);
        CHECK(d.snap()->resume_pending);
        d.e.bus().request_stop(Origin::Web, d.clock.mono_ms());
        d.run_s(1);
        CHECK(d.snap()->mode == Mode::Disarmed);
        CHECK(d.has(EventType::Info, "power_resume_skipped", "stopped"));
        d.clock.set_wall(kT0 + 100);
        d.run_s(5);
        CHECK_EQ(d.local.physical(), 0u);
    }
    {
        nvs = saved;
        Device d(nvs, cfg, "poweron", 0);
        d.run_s(5);
        Command c;
        c.type = CmdType::ApplyConfig;
        auto next = std::make_shared<Config>(cfg);
        next->revision = cfg.revision + 1;
        c.config = next;
        c.expected_revision = cfg.revision;
        CHECK(d.handle(c).err == Err::Ok);
        d.clock.set_wall(kT0 + 100);
        d.run_s(2);
        CHECK(d.has(EventType::Info, "power_resume_skipped", "config_changed"));
        CHECK_EQ(d.local.physical(), 0u);
    }
    {
        // A manual run ignores the rain sensor, as a manual start does.
        nvs = saved;
        Device d(nvs, cfg, "poweron", kT0 + 100, [](Device& x) { x.di.set(2, true); });
        d.run_s(2);
        CHECK(d.has(EventType::Info, "power_resumed"));
        CHECK_EQ(d.local.physical(), 1u);
    }
    {
        // A scheduled run: the scheduler's rain rule applies.
        std::string sched;
        {
            Device d(sched, cfg, "poweron", kT0 + 3600 - 20);
            CHECK(d.arm(Mode::Auto).err == Err::Ok);
            d.run_s(60);
            CHECK_EQ(d.local.physical(), 1u);  // program 1 from the schedule at 06:00
        }
        std::string wet = sched;
        Device d(wet, cfg, "poweron", kT0 + 3600 + 120, [](Device& x) { x.di.set(2, true); });
        d.run_s(2);
        CHECK(d.has(EventType::Info, "power_resume_skipped", "rain"));
        CHECK_EQ(d.local.physical(), 0u);
        CHECK(d.snap()->mode == Mode::Auto);
    }
}

TEST("power loss: a reset loop stops resuming after three resumes") {
    std::string nvs;
    const Config cfg = pl_config();
    {
        Device d(nvs, cfg, "poweron", kT0);
        CHECK(d.arm(Mode::Auto).err == Err::Ok);
        CHECK(d.start_zone(3, 300).err == Err::Ok);
        d.run_s(40);
    }
    int64_t t = kT0 + 40;
    for (int i = 1; i <= 3; ++i) {
        t += 20;
        Device d(nvs, cfg, "brownout", t);
        d.run_s(1);
        CHECK(d.has(EventType::Info, "power_resumed"));
        CHECK_EQ(d.local.physical(), 4u);
        CHECK_EQ(d.snap()->current.duration_s, static_cast<uint32_t>(300 - 30 * i));
        d.run_s(39);
        t += 40;
    }
    Device d(nvs, cfg, "brownout", t + 20);
    d.run_s(2);
    uint32_t n = 0;
    CHECK(d.has(EventType::Info, "power_resume_skipped", "too_many_restarts", &n));
    CHECK_EQ(n, 3u);
    CHECK_EQ(d.local.physical(), 0u);
    CHECK(d.snap()->mode == Mode::Auto);
}

TEST("power loss: the saved record round-trips and malformed records are rejected") {
    PowerState s;
    s.mode = Mode::Manual;
    s.config_revision = 7;
    s.utc = kT0;
    s.resumes = 2;
    s.has_current = true;
    s.watering = true;
    s.current.zone_id = 3;
    s.current.program_id = 1;
    s.current.program_run = 9;
    s.current.origin = Origin::Schedule;
    s.current.duration_s = 600;
    s.elapsed_s = 120;
    s.open_program = 1;
    RunItem q;
    q.zone_id = 2;
    q.program_id = 1;
    q.program_run = 9;
    q.origin = Origin::Schedule;
    q.duration_s = 300;
    s.queue.push_back(q);
    PowerState r;
    REQUIRE(decode_power_state(encode_power_state(s), r));
    CHECK(r.mode == Mode::Manual);
    CHECK_EQ(r.config_revision, 7u);
    CHECK_EQ(r.utc, kT0);
    CHECK_EQ(r.resumes, 2);
    CHECK(r.has_current && r.watering && !r.pending);
    CHECK_EQ(r.current.zone_id, 3);
    CHECK(r.current.origin == Origin::Schedule);
    CHECK_EQ(r.current.duration_s, 600u);
    CHECK_EQ(r.elapsed_s, 120u);
    CHECK_EQ(r.open_program, 1);
    REQUIRE(r.queue.size() == 1u);
    CHECK_EQ(r.queue[0].zone_id, 2);
    CHECK_EQ(r.queue[0].program_run, 9u);
    for (const char* bad : {"", "{}", "garbage", "[]",
                            R"({"v":2,"mode":"auto","rev":1,"utc":0,"resumes":0,"pending":false,"op":0,"q":[]})",
                            R"({"v":1,"mode":"bogus","rev":1,"utc":0,"resumes":0,"pending":false,"op":0,"q":[]})",
                            R"({"v":1,"mode":"auto","rev":1,"utc":0,"resumes":0,"pending":false,"op":0})",
                            R"({"v":1,"mode":"auto","rev":1,"utc":0,"resumes":0,"pending":false,"op":0,"q":[{"z":0,"p":0,"r":0,"o":0,"d":5}]})",
                            R"({"v":1,"mode":"auto","rev":1,"utc":0,"resumes":0,"pending":false,"op":0,"q":[{"z":1,"p":0,"r":0,"o":9,"d":5}]})",
                            R"({"v":1,"mode":"auto","rev":1,"utc":0,"resumes":0,"pending":false,"op":0,"q":[{"z":1,"p":0,"r":0,"o":0,"d":99999}]})"}) {
        PowerState x;
        CHECK(!decode_power_state(bad, x));
    }
    // A record the controller cannot read is ignored: plain disarmed start.
    std::string nvs = "{\"v\":1";
    FakeClock clock;
    FakeOutputDriver local{"local", 8, false};
    SafeOutputs outs{{&local}};
    EventLog log;
    Controller ctl(outs, log, 8);
    CHECK(!ctl.import_power_state(nvs));
    BootInfo bi;
    bi.reset_reason = "poweron";
    bi.config_loaded = true;
    ctl.boot(std::make_shared<Config>(pl_config()), bi, clock.mono_ms(), clock.wall());
    ctl.tick(clock.mono_ms() + 100, clock.wall());
    CHECK(ctl.mode() == Mode::Disarmed);
    CHECK(is_power_loss_reset("poweron") && is_power_loss_reset("brownout"));
    CHECK(!is_power_loss_reset("sw") && !is_power_loss_reset("panic") && !is_power_loss_reset("usb"));
}

TEST("config: power_loss is off by default, range-checked, and resume requires rearm") {
    Inventory inv;
    inv.outputs.push_back({"local", 8, false, false});
    inv.inputs = 8;
    Config c = gctest::base_config();
    CHECK(!c.power_loss.rearm && !c.power_loss.resume);
    CHECK_EQ(c.power_loss.resume_window_min, 60);
    Errors errs;
    CHECK(validate_config(c, inv, errs));
    // Serialized, edited and parsed back; an older configuration without the section gets the defaults.
    auto parse = [&](const std::function<void(cJSON*)>& edit, Config& out, Errors& e) {
        Json j = config_to_json(c);
        edit(j.get());
        return config_from_text(j.dump(), out, e) && validate_config(out, inv, e);
    };
    Config out;
    errs.clear();
    CHECK(parse([](cJSON* r) { cJSON_DeleteItemFromObjectCaseSensitive(r, "power_loss"); }, out, errs));
    CHECK(!out.power_loss.rearm && !out.power_loss.resume && out.power_loss.resume_window_min == 60);
    auto set = [&](bool rearm, bool resume, int window, Errors& e) {
        Config o;
        parse(
            [&](cJSON* r) {
                cJSON* pl = cJSON_GetObjectItemCaseSensitive(r, "power_loss");
                cJSON_ReplaceItemInObjectCaseSensitive(pl, "rearm", cJSON_CreateBool(rearm));
                cJSON_ReplaceItemInObjectCaseSensitive(pl, "resume", cJSON_CreateBool(resume));
                cJSON_ReplaceItemInObjectCaseSensitive(pl, "resume_window_min", cJSON_CreateNumber(window));
            },
            o, e);
        return o;
    };
    errs.clear();
    Config ok = set(true, true, 30, errs);
    CHECK(errs.empty());
    CHECK(ok.power_loss.rearm && ok.power_loss.resume && ok.power_loss.resume_window_min == 30);
    for (int bad : {4, 241}) {
        errs.clear();
        set(true, true, bad, errs);
        REQUIRE(!errs.empty());
        CHECK_EQ(errs[0].path, std::string("power_loss.resume_window_min"));
        CHECK_EQ(errs[0].code, std::string("range"));
    }
    errs.clear();
    set(false, true, 60, errs);
    REQUIRE(!errs.empty());
    CHECK_EQ(errs[0].path, std::string("power_loss.resume"));
    CHECK_EQ(errs[0].code, std::string("requires_rearm"));
}

TEST("power loss: Cycle & Soak cycles are resumed; a zone with cycles left waits a full soak (ADR-042)") {
    std::string nvs;
    Config cfg = pl_config(true, true);
    for (int i : {0, 1}) {
        cfg.zones[i].cycle_s = 60;
        cfg.zones[i].soak_s = 120;
    }
    cfg.programs[0].steps = {{1, 150}, {2, 120}};
    cfg.programs[0].interleave = false;
    {
        Device d(nvs, cfg, "poweron", kT0);
        CHECK(d.arm(Mode::Auto).err == Err::Ok);
        CHECK(d.start_program(1).err == Err::Ok);
        d.run_s(60);  // zone 1 cycle 1 done at 50 s; the run soaks
        CHECK(d.snap()->phase == Phase::Soak);
        CHECK_EQ(d.local.physical(), 0u);
    }
    Device d(nvs, cfg, "poweron", kT0 + 70);
    d.run_s(15);
    CHECK(d.has(EventType::Info, "power_resumed"));
    CHECK(d.snap()->mode == Mode::Auto);
    CHECK(d.snap()->phase == Phase::Soak);
    CHECK_EQ(d.snap()->queue.size(), 4u);
    d.run_s(100);  // 115 s after boot: the full soak (120 s from the resume) is not over
    CHECK_EQ(d.local.physical(), 0u);
    d.run_s(20);
    CHECK(d.local.physical() & 1u);
    CHECK_EQ(d.snap()->current.cycle, 2);
    CHECK_EQ(d.snap()->current.cycles, 3);
}
