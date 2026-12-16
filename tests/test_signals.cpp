// Local signalling (status LED + buzzer): configuration, planner priorities/patterns, runner glue and API.
#include <iterator>
#include <string>
#include <vector>

#include "engine_rig.hpp"
#include "gc/config.hpp"
#include "gc/engine.hpp"
#include "gc/signals.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

struct Recorder : ISignalOutput {
    std::vector<Rgb> leds;
    std::vector<uint16_t> tones;
    void set_led(Rgb c) override { leds.push_back(c); }
    void set_buzzer(uint16_t hz) override { tones.push_back(hz); }
};

SignalInput idle(Mode m = Mode::Auto) {
    SignalInput in;
    in.valid = true;
    in.mode = m;
    in.time_valid = true;
    in.local_minute = 12 * 60;  // noon: outside the default quiet hours
    return in;
}

std::string st(const SignalPlanner& p, uint64_t now) { return to_string(p.led_state(now)); }

// Milliseconds within [from, to) during which the buzzer is on (1 ms resolution).
uint32_t buzz_ms(const SignalPlanner& p, uint64_t from, uint64_t to) {
    uint32_t n = 0;
    for (uint64_t t = from; t < to; ++t) n += p.buzzer_on(t) ? 1 : 0;
    return n;
}

// Number of separate beeps within [from, to).
int beeps(const SignalPlanner& p, uint64_t from, uint64_t to) {
    int n = 0;
    bool prev = false;
    for (uint64_t t = from; t < to; ++t) {
        bool on = p.buzzer_on(t);
        if (on && !prev) ++n;
        prev = on;
    }
    return n;
}

}  // namespace

// ---- configuration -----------------------------------------------------------------------------------------------

TEST("signals: defaults are safe and serialised; old configurations without the section get them") {
    Config c = gctest::base_config();
    Json j = config_to_json(c);
    const cJSON* s = cJSON_GetObjectItemCaseSensitive(j.get(), "signals");
    REQUIRE(cJSON_IsObject(s));
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(s, "led_enabled")));
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(s, "led_brightness_pct")->valueint, 15);
    CHECK_EQ(cJSON_GetObjectItemCaseSensitive(s, "led_night_pct")->valueint, 3);
    CHECK(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(s, "beep_watering")));
    CHECK_EQ(std::string(cJSON_GetObjectItemCaseSensitive(s, "quiet_start")->valuestring), "22:00");
    CHECK_EQ(std::string(cJSON_GetObjectItemCaseSensitive(s, "quiet_end")->valuestring), "07:00");

    cJSON_DeleteItemFromObjectCaseSensitive(j.get(), "signals");  // configuration saved by firmware <= 0.3.0-dev
    Config back;
    Errors errs;
    REQUIRE(config_from_json(j.get(), back, errs));
    CHECK(back.signals.led_enabled);
    CHECK_EQ(back.signals.led_brightness_pct, 15);
    CHECK(back.signals.beep_stop);
    CHECK(!back.signals.beep_watering);
    CHECK_EQ(back.signals.quiet_start_min, 22 * 60);
}

TEST("signals: configuration round trip and validation") {
    Config c = gctest::base_config();
    c.signals.led_enabled = false;
    c.signals.led_brightness_pct = 40;
    c.signals.led_night_pct = 0;
    c.signals.buzzer_enabled = false;
    c.signals.beep_watering = true;
    c.signals.quiet_start_min = 21 * 60 + 30;
    c.signals.quiet_end_min = 6 * 60 + 15;
    Json j = config_to_json(c);
    Config back;
    Errors errs;
    REQUIRE(config_from_json(j.get(), back, errs));
    CHECK(!back.signals.led_enabled);
    CHECK_EQ(back.signals.led_brightness_pct, 40);
    CHECK_EQ(back.signals.led_night_pct, 0);
    CHECK(!back.signals.buzzer_enabled);
    CHECK(back.signals.beep_watering);
    CHECK_EQ(back.signals.quiet_start_min, 21 * 60 + 30);
    CHECK_EQ(back.signals.quiet_end_min, 6 * 60 + 15);

    Inventory inv;
    inv.outputs.push_back({"local", 8, false, false});
    inv.inputs = 8;
    errs.clear();
    CHECK(validate_config(back, inv, errs));

    auto parse_err = [](const char* signals_json) {
        std::string text = std::string("{\"schema_version\":1,\"signals\":") + signals_json + "}";
        Config out;
        Errors e;
        bool ok = config_from_text(text, out, e);
        return ok ? std::string() : (e.empty() ? std::string("?") : e[0].path + ":" + e[0].code);
    };
    CHECK(!parse_err("{\"led_brightness_pct\":0}").empty());    // 1..100
    CHECK(!parse_err("{\"led_brightness_pct\":101}").empty());
    CHECK(!parse_err("{\"led_night_pct\":-1}").empty());
    CHECK_EQ(parse_err("{\"quiet_start\":\"24:00\"}"), std::string("signals.quiet_start:format"));
    CHECK_EQ(parse_err("{\"quiet_end\":\"7:00\"}"), std::string("signals.quiet_end:format"));
    CHECK(!parse_err("[]").empty());
    CHECK(parse_err("{\"led_night_pct\":0,\"quiet_start\":\"23:59\",\"quiet_end\":\"00:00\"}").empty());

    Config same = gctest::base_config();
    same.signals.quiet_start_min = same.signals.quiet_end_min = 8 * 60;
    errs.clear();
    CHECK(!validate_config(same, inv, errs));
    same.signals.quiet_enabled = false;  // an unused window may be anything
    errs.clear();
    CHECK(validate_config(same, inv, errs));
}

// ---- helpers -----------------------------------------------------------------------------------------------------

TEST("signals: brightness scaling and quiet window") {
    CHECK(scale({255, 170, 0}, 0) == (Rgb{0, 0, 0}));
    CHECK(scale({255, 170, 0}, 100) == (Rgb{255, 170, 0}));
    CHECK(scale({255, 80, 0}, 1) == (Rgb{3, 1, 0}));  // dim but never rounds a lit channel to 0
    CHECK(scale({0, 0, 255}, 15) == (Rgb{0, 0, 38}));
    CHECK(in_quiet_window(23 * 60, 22 * 60, 7 * 60));
    CHECK(in_quiet_window(0, 22 * 60, 7 * 60));
    CHECK(in_quiet_window(6 * 60 + 59, 22 * 60, 7 * 60));
    CHECK(!in_quiet_window(7 * 60, 22 * 60, 7 * 60));
    CHECK(!in_quiet_window(12 * 60, 22 * 60, 7 * 60));
    CHECK(in_quiet_window(13 * 60, 12 * 60, 14 * 60));
    CHECK(!in_quiet_window(14 * 60, 12 * 60, 14 * 60));
    CHECK(!in_quiet_window(12 * 60, 12 * 60, 12 * 60));
}

TEST("signals: controller snapshot -> planner input") {
    StatusSnapshot s;
    s.mode = Mode::Manual;
    s.phase = Phase::Watering;
    s.wall = {true, gctest::kMonday0500Local};
    Alarm warn;
    warn.code = "w";
    warn.severity = Severity::Warning;
    Alarm warn_acked = warn;
    warn_acked.acked = true;
    Alarm info;
    info.severity = Severity::Info;
    s.alarms = {warn_acked, info};
    PosixTz tz;
    REQUIRE(parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0/3", tz));
    SignalInput in = signal_input(s, tz);
    CHECK(in.valid);
    CHECK(in.time_valid);
    CHECK_EQ(in.local_minute, 5 * 60);
    CHECK(!in.warning);  // acknowledged / info alarms do not signal
    CHECK(!in.fault);

    s.alarms.push_back(warn);
    in = signal_input(s, tz);
    CHECK(in.warning);
    CHECK(!in.unacked_critical);

    Alarm crit;
    crit.severity = Severity::Critical;
    crit.active = false;  // latched: still unacknowledged
    s.alarms.push_back(crit);
    in = signal_input(s, tz);
    CHECK(in.unacked_critical);
    CHECK(in.fault);
    s.alarms.back().acked = true;
    s.mode = Mode::Fault;
    in = signal_input(s, tz);
    CHECK(!in.unacked_critical);  // acknowledged: the buzzer stops
    CHECK(in.fault);              // but FAULT still shows on the LED
}

// ---- LED -----------------------------------------------------------------------------------------------------------

TEST("signals: LED states follow the controller, highest priority first") {
    SignalPlanner p;
    p.update(0, SignalInput{});
    CHECK_EQ(st(p, 0), std::string("boot"));

    p.update(10, idle(Mode::Auto));
    CHECK_EQ(st(p, 10), std::string("auto_idle"));
    CHECK(p.led(10) == scale({0, 255, 0}, 15));

    p.update(20, idle(Mode::Disarmed));
    CHECK_EQ(st(p, 20), std::string("disarmed"));
    p.update(30, idle(Mode::Manual));
    CHECK_EQ(st(p, 30), std::string("manual_idle"));
    p.update(40, idle(Mode::Service));
    CHECK_EQ(st(p, 40), std::string("service_idle"));

    SignalInput w = idle(Mode::Auto);
    w.warning = true;
    p.update(1000, w);
    CHECK_EQ(st(p, 1000), std::string("warning"));
    CHECK(p.led(2000) != Rgb{});  // slow blink (2 s period): on for one second ...
    CHECK(p.led(3500) == Rgb{});  // ... off for the next

    SignalInput wat = w;
    wat.phase = Phase::Watering;
    p.update(3000, wat);
    CHECK_EQ(st(p, 3000), std::string("watering"));  // water flowing beats a warning
    for (Phase ph : {Phase::PreOpen, Phase::Gap, Phase::PostClose}) {
        wat.phase = ph;
        p.update(3001, wat);
        CHECK_EQ(st(p, 3001), std::string("watering"));
    }

    SignalInput f = wat;
    f.fault = true;
    p.update(4000, f);
    CHECK_EQ(st(p, 4000), std::string("fault"));
    CHECK(p.led(4000) == scale({255, 0, 0}, 15));  // fast blink: 250 ms on ...
    CHECK(p.led(4300) == Rgb{});                    // ... 250 ms off

    p.on_stop(5000);
    CHECK_EQ(st(p, 5000), std::string("stop"));
    CHECK(p.led(5300) == scale({255, 0, 0}, 15));  // steady red
    CHECK_EQ(st(p, 5000 + SignalPlanner::kStopShowMs), std::string("fault"));
}

TEST("signals: every mode has its own colour, also at night brightness") {
    const LedState shown[] = {LedState::Disarmed, LedState::ManualIdle, LedState::ServiceIdle,
                              LedState::AutoIdle, LedState::Watering,   LedState::Fault};
    for (uint8_t pct : {uint8_t{3}, uint8_t{15}, uint8_t{100}})
        for (size_t i = 0; i < std::size(shown); ++i)
            for (size_t k = i + 1; k < std::size(shown); ++k)
                CHECK(scale(led_base_color(shown[i]), pct) != scale(led_base_color(shown[k]), pct));
    // Red is the only colour shared by several states; they differ by the blink pattern.
    CHECK(led_base_color(LedState::Warning) == led_base_color(LedState::Fault));
    CHECK(led_blink(LedState::Warning) != led_blink(LedState::Fault));
    CHECK(led_blink(LedState::Stop) == Blink::None);
}

TEST("signals: LED disabled, night brightness and the test sequence") {
    SignalPlanner p;
    SignalsCfg cfg;
    cfg.led_brightness_pct = 50;
    cfg.led_night_pct = 2;
    p.configure(cfg);
    SignalInput night = idle(Mode::Auto);
    night.local_minute = 23 * 60;
    p.update(0, night);
    CHECK(p.quiet());
    CHECK_EQ(p.led_pct(0), 2);
    SignalInput unknown_time = night;
    unknown_time.time_valid = false;  // no wall time: quiet hours cannot apply
    p.update(1, unknown_time);
    CHECK(!p.quiet());
    CHECK_EQ(p.led_pct(1), 50);

    cfg.led_night_pct = 0;
    p.configure(cfg);
    p.update(2, night);
    CHECK(p.led(2) == Rgb{});  // dark at night
    CHECK_EQ(st(p, 2), std::string("auto_idle"));

    cfg.led_enabled = false;
    p.configure(cfg);
    p.update(3, idle());
    CHECK_EQ(st(p, 3), std::string("off"));
    CHECK(p.led(3) == Rgb{});

    p.start_test(1000);  // the test lights a disabled LED, at >= 20 %
    CHECK_EQ(st(p, 1000), std::string("test"));
    CHECK(p.led(1000) == scale({255, 0, 0}, 50));
    CHECK(p.led(1000 + SignalPlanner::kTestStepMs) == scale({0, 255, 0}, 50));
    CHECK(p.led(1000 + 2 * SignalPlanner::kTestStepMs) == scale({0, 0, 255}, 50));
    CHECK(p.led(1000 + 3 * SignalPlanner::kTestStepMs) == scale({255, 255, 255}, 50));
    CHECK_EQ(st(p, 1000 + SignalPlanner::kTestMs), std::string("off"));
    cfg.led_brightness_pct = 5;
    p.configure(cfg);
    p.start_test(10000);
    CHECK_EQ(p.led_pct(10000), SignalPlanner::kTestMinPct);
}

// ---- buzzer --------------------------------------------------------------------------------------------------------

TEST("signals: STOP confirmation beeps, also at night; flags switch it off") {
    SignalPlanner p;
    SignalInput night = idle(Mode::Disarmed);
    night.local_minute = 2 * 60;
    p.update(0, night);
    REQUIRE(p.quiet());
    p.on_stop(100);
    CHECK_EQ(buzz_ms(p, 0, 2000), 400u);
    CHECK_EQ(beeps(p, 0, 2000), 1);

    SignalsCfg cfg;
    cfg.beep_stop = false;
    SignalPlanner q;
    q.configure(cfg);
    q.update(0, idle());
    q.on_stop(100);
    CHECK_EQ(buzz_ms(q, 0, 2000), 0u);
    CHECK_EQ(st(q, 100), std::string("stop"));  // the LED still confirms

    cfg = SignalsCfg{};
    cfg.buzzer_enabled = false;
    SignalPlanner r;
    r.configure(cfg);
    r.update(0, idle());
    r.on_stop(100);
    CHECK_EQ(buzz_ms(r, 0, 2000), 0u);
    r.start_test(3000);  // the test beeps even with the buzzer disabled
    CHECK_EQ(buzz_ms(r, 3000, 4000), 200u);
}

TEST("signals: critical alarm beeps on entry, repeats every 10 min until acknowledged") {
    SignalPlanner p;
    SignalInput a = idle(Mode::Auto);
    p.update(0, a);
    CHECK_EQ(p.queued_tones(), 0u);
    SignalInput crit = a;
    crit.unacked_critical = true;
    crit.fault = true;
    crit.mode = Mode::Fault;
    p.update(1000, crit);
    CHECK_EQ(beeps(p, 1000, 3000), 3);  // counted before later updates prune the played tones
    uint64_t t = 1020;
    for (; t < 3000; t += 20) p.update(t, crit);
    CHECK_EQ(p.queued_tones(), 0u);  // no second pattern while the alarm simply stays
    // Nothing more until the repeat is due.
    for (; t < 1000 + SignalPlanner::kFaultRepeatMs - 20; t += 1000) p.update(t, crit);
    CHECK_EQ(p.queued_tones(), 0u);
    uint64_t rep = 1000 + SignalPlanner::kFaultRepeatMs;
    p.update(rep, crit);
    CHECK_EQ(beeps(p, rep, rep + 2000), 3);
    // Acknowledged: FAULT stays on the LED, the buzzer stays quiet.
    SignalInput acked = crit;
    acked.unacked_critical = false;
    for (t = rep + 2000; t < rep + 3 * SignalPlanner::kFaultRepeatMs; t += 1000) p.update(t, acked);
    CHECK_EQ(p.queued_tones(), 0u);
    CHECK_EQ(st(p, t), std::string("fault"));
    // A new critical alarm starts again.
    p.update(t, crit);
    CHECK_EQ(beeps(p, t, t + 2000), 3);
}

TEST("signals: quiet hours mute alarm and watering beeps; beep_fault switch") {
    SignalsCfg cfg;
    cfg.beep_watering = true;
    SignalPlanner p;
    p.configure(cfg);
    SignalInput night = idle(Mode::Auto);
    night.local_minute = 23 * 60;
    p.update(0, night);
    SignalInput crit = night;
    crit.unacked_critical = true;
    crit.fault = true;
    p.update(100, crit);
    SignalInput busy = crit;
    busy.phase = Phase::Watering;
    p.update(200, busy);
    CHECK_EQ(p.queued_tones(), 0u);
    CHECK_EQ(st(p, 200), std::string("fault"));  // the LED still tells

    cfg = SignalsCfg{};
    cfg.beep_fault = false;
    SignalPlanner q;
    q.configure(cfg);
    q.update(0, idle());
    SignalInput day_crit = idle();
    day_crit.unacked_critical = true;
    q.update(100, day_crit);
    CHECK_EQ(q.queued_tones(), 0u);
}

TEST("signals: watering start/end beeps only when enabled, never for the first sample") {
    SignalPlanner off;
    SignalInput busy = idle();
    busy.phase = Phase::Watering;
    off.update(0, idle());
    off.update(100, busy);
    off.update(200, idle());
    CHECK_EQ(off.queued_tones(), 0u);  // default: off

    SignalsCfg cfg;
    cfg.beep_watering = true;
    SignalPlanner p;
    p.configure(cfg);
    p.update(0, busy);  // booted while watering (e.g. after a restart): no edge
    CHECK_EQ(p.queued_tones(), 0u);
    p.update(100, idle());
    CHECK_EQ(beeps(p, 100, 1000), 1);  // end: one short beep
    p.update(2000, busy);
    CHECK_EQ(beeps(p, 2000, 3000), 2);  // start: two short beeps
}

TEST("signals: queued tones never overlap and the queue is bounded") {
    SignalPlanner p;
    p.update(0, idle());
    p.on_stop(0);
    p.start_test(0);
    // STOP (400 ms) then the test beep (200 ms) after a gap.
    CHECK_EQ(beeps(p, 0, 2000), 2);
    CHECK_EQ(buzz_ms(p, 0, 2000), 600u);
    CHECK(!p.buzzer_on(400 + SignalPlanner::kToneGapMs - 1));
    for (int i = 0; i < 100; ++i) p.on_stop(0);
    CHECK(p.queued_tones() <= SignalPlanner::kMaxTones);
    p.update(60000, idle());
    CHECK_EQ(p.queued_tones(), 0u);  // played or expired
}

// ---- runner + engine -------------------------------------------------------------------------------------------------

TEST("signals: runner follows the engine, confirms STOP and writes outputs only on change") {
    FakeClock clock;
    clock.set_wall(gctest::kMonday0500Local);
    FakeOutputDriver d{"local", 8, false};
    FakeInputDriver di{8};
    SafeOutputs so{{&d}};
    EventLog log;
    Engine e(clock, so, &di, log, 8);
    e.boot(std::make_shared<Config>(gctest::base_config()));
    e.step(0);

    Recorder rec;
    SignalRunner run(rec, 2700);
    run.step(clock.mono_ms(), e.snapshot(), log);  // boot events are history, not news
    CHECK_EQ(std::string(to_string(run.status().state)), "disarmed");
    CHECK_EQ(rec.tones.size(), 1u);  // initial "silent"
    CHECK_EQ(rec.tones[0], 0);
    size_t leds = rec.leds.size();
    for (int i = 0; i < 10; ++i) {
        clock.advance_ms(20);
        run.step(clock.mono_ms(), e.snapshot(), log);
    }
    CHECK_EQ(rec.leds.size(), leds);  // steady state: no traffic to the LED

    e.bus().request_stop(Origin::Web, clock.mono_ms());
    e.step(0);
    run.step(clock.mono_ms(), e.snapshot(), log);
    SignalStatus s = run.status();
    CHECK_EQ(std::string(to_string(s.state)), "stop");
    CHECK(s.buzzer);
    CHECK_EQ(rec.tones.back(), 2700);
    clock.advance_ms(500);
    run.step(clock.mono_ms(), e.snapshot(), log);
    CHECK_EQ(rec.tones.back(), 0);
    CHECK(!run.status().buzzer);

    run.request_test();
    run.step(clock.mono_ms(), e.snapshot(), log);
    CHECK_EQ(std::string(to_string(run.status().state)), "test");
    CHECK_EQ(run.status().tests, 1u);

    Json j = Json::object();
    add_signal_status(j.get(), run.status(), true);
    const cJSON* o = cJSON_GetObjectItemCaseSensitive(j.get(), "signals");
    REQUIRE(cJSON_IsObject(o));
    CHECK_EQ(std::string(cJSON_GetObjectItemCaseSensitive(o, "led")->valuestring), "test");
    CHECK_EQ(std::string(cJSON_GetObjectItemCaseSensitive(o, "color")->valuestring), "#ffffff");
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "simulated")));
}

// ---- API -------------------------------------------------------------------------------------------------------------

TEST("signals: API status field and test endpoint") {
    {
        gctest::EngineRig rig;  // no hooks: endpoint not implemented, status without "signals"
        CHECK_EQ(rig.post("/api/v1/signals/test").status, 501);
        gc::HttpResponse s = rig.get("/api/v1/status");
        CHECK_EQ(s.status, 200);
        CHECK(s.body.find("\"signals\"") == std::string::npos);
    }
    int tests = 0;
    gctest::EngineRig rig(gctest::base_config(), true, 512, [&tests](gctest::EngineRig&, gc::ApiHooks& h) {
        h.signals_status = [](cJSON* o) {
            SignalStatus s;
            s.state = LedState::AutoIdle;
            s.color = led_base_color(s.state);
            add_signal_status(o, s, true);
        };
        h.signals_test = [&tests] { ++tests; };
    });
    CHECK_EQ(rig.post("/api/v1/signals/test", "{}", false).status, 401);
    CHECK_EQ(tests, 0);
    CHECK_EQ(rig.post("/api/v1/signals/test").status, 200);
    CHECK_EQ(tests, 1);
    CHECK_EQ(rig.get("/api/v1/signals/test").status, 404);
    gc::HttpResponse s = rig.get("/api/v1/status");
    CHECK(s.body.find("\"signals\":{\"led\":\"auto_idle\",\"color\":\"#00ff00\"") != std::string::npos);
}

TEST("signals: optional breathing of calm states") {
    SignalPlanner p;
    SignalsCfg cfg;
    cfg.led_brightness_pct = 40;
    p.configure(cfg);
    p.update(0, idle(Mode::Auto));
    CHECK(p.blink(0) == Blink::None);  // off by default: steady, as validated on the bench
    CHECK(p.led(0) == scale({0, 255, 0}, 40));

    cfg.led_breathe = true;
    p.configure(cfg);
    p.update(0, idle(Mode::Auto));
    CHECK(p.blink(0) == Blink::Breathe);
    const uint32_t T = SignalPlanner::kBreathePeriodMs;
    const uint8_t full = scale({0, 255, 0}, 40).g;              // 102
    const uint8_t dim = p.led(0).g;                             // darkest point at the start of a period
    CHECK_EQ(int(p.led(T / 2).g), int(full));                    // brightest half way
    CHECK_EQ(int(dim), int((255u * 40 * SignalPlanner::kBreatheFloorPermille + 50000) / 100000));
    CHECK(p.led(T / 4).g > dim && p.led(T / 4).g < full);       // ramps in between
    CHECK(p.led(T).g == dim);                                    // periodic
    uint8_t prev = dim;
    for (uint32_t t = 0; t <= T / 2; t += SignalRunner::kPeriodMs) {  // monotonic rise at the task rate
        CHECK(p.led(t).g >= prev);
        prev = p.led(t).g;
    }

    SignalInput wat = idle(Mode::Auto);
    wat.phase = Phase::Watering;
    p.update(10, wat);
    CHECK(p.blink(10) == Blink::Breathe);
    p.update(20, idle(Mode::Disarmed));
    CHECK(p.blink(20) == Blink::Breathe);

    SignalInput w = idle(Mode::Auto);
    w.warning = true;  // warnings and faults keep their blink patterns
    p.update(30, w);
    CHECK(p.blink(30) == Blink::Slow);
    SignalInput f = idle(Mode::Auto);
    f.fault = true;
    p.update(40, f);
    CHECK(p.blink(40) == Blink::Fast);
    p.on_stop(50);
    CHECK(p.blink(50) == Blink::None);

    SignalInput night = idle(Mode::Auto);
    night.local_minute = 23 * 60;  // quiet hours: steady dim light
    p.update(5000, night);
    CHECK(p.blink(5000) == Blink::None);

    Config c;
    c.signals.led_breathe = true;
    Config back;
    Errors errs;
    Json j = config_to_json(c);
    REQUIRE(config_from_json(j.get(), back, errs));
    CHECK(back.signals.led_breathe);
}
