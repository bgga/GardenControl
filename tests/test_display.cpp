// Status display (ADR-061): configuration, drawing, choice of the screen, link to the panel, REST.
#include <algorithm>
#include <set>

#include "engine_rig.hpp"
#include "gc/display.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

struct FakePanel : IDisplayPanel {
    bool online = true;
    int begins = 0, ends = 0, pages = 0;
    bool power = false;
    int contrast = -1;
    uint8_t last_address = 0;
    Canvas::Frame shown{};
    bool begin(DisplayChip, uint8_t address, bool, uint8_t& found) override {
        ++begins;
        last_address = address;
        found = address ? address : 0x3D;
        power = false;
        return online;
    }
    bool write_page(uint8_t p, const uint8_t* d) override {
        ++pages;
        if (online) std::copy(d, d + Canvas::kWidth, shown.begin() + p * Canvas::kWidth);
        return online;
    }
    bool set_contrast(uint8_t v) override { contrast = v; return online; }
    bool set_power(bool on) override { if (online) power = on; return online; }
    void end() override { ++ends; }
};

// The real controller with fake time; one step of the display every 250 ms.
struct Rig {
    gctest::Rig r;
    FakePanel panel;
    std::vector<SensorView> sensors;
    DisplayRunner d{panel, {[this] { return sensors; }, [] { return DisplayNet{"LAN", "10.0.0.2", true, true}; }, "1.2.3"}};

    static Config with(void (*change)(Config&)) {
        Config c = gctest::base_config();
        c.display.enabled = true;
        if (change) change(c);
        return c;
    }
    explicit Rig(void (*change)(Config&) = nullptr) : r(true, with(change)) {}
    void step() {
        auto s = std::make_shared<StatusSnapshot>();
        r.ctl->fill(*s, r.clock.mono_ms(), r.clock.wall());
        d.step(r.clock.mono_ms(), s, r.log);
    }
    void run(uint32_t seconds) {
        for (uint32_t i = 0; i < seconds * 4; ++i) {
            r.run_ms(250, 250);
            step();
        }
    }
    std::string screen() const { return to_string(d.status().screen); }
    void set_config(const Config& c) {
        Command cmd;
        cmd.type = CmdType::ApplyConfig;
        auto next = std::make_shared<Config>(c);
        next->revision = r.ctl->config().revision + 1;
        cmd.config = next;
        cmd.expected_revision = r.ctl->config().revision;
        CHECK(r.cmd(cmd).err == Err::Ok);
    }
};

void only(Config& c, std::initializer_list<DisplayPage> pages) {
    for (auto& p : c.display.pages) p.enabled = std::find(pages.begin(), pages.end(), p.page) != pages.end();
    c.display.disarmed = false;
}

size_t lit(const Canvas::Frame& f) {
    size_t n = 0;
    for (uint8_t b : f) n += static_cast<size_t>(__builtin_popcount(b));
    return n;
}

}  // namespace

TEST("display: off by default, also for configurations of older firmware; round trip") {
    Config c = gctest::base_config();
    CHECK(!c.display.enabled);
    Json j = config_to_json(c);
    cJSON_DeleteItemFromObjectCaseSensitive(j.get(), "display");
    Config back;
    Errors errs;
    REQUIRE(config_from_json(j.get(), back, errs));
    CHECK(!back.display.enabled);
    CHECK_EQ(std::string(to_string(back.display.pages[0].page)), "next");

    c.display.enabled = true;
    c.display.chip = DisplayChip::Ssd1306;
    c.display.address = 0x3D;
    c.display.rotate = true;
    c.display.watering = DisplayWatering::Alternate;
    c.display.off_min = 0;
    c.display.sensor = 7;
    std::swap(c.display.pages[0], c.display.pages[9]);
    Json j2 = config_to_json(c);
    Config b2;
    REQUIRE(config_from_json(j2.get(), b2, errs));
    CHECK_EQ(config_to_json(b2).dump(), config_to_json(c).dump());
    CHECK_EQ(std::string(to_string(b2.display.pages[0].page)), "adjust");
}

TEST("display: configuration errors; pages the client left out follow, switched off") {
    auto err = [](const std::string& d) {
        Config out;
        Errors e;
        const bool ok = config_from_text("{\"schema_version\":1,\"display\":" + d + "}", out, e);
        return ok ? std::string() : e[0].path + ":" + e[0].code;
    };
    CHECK_EQ(err("{\"chip\":\"st7567\"}"), "display.chip:unsupported");
    CHECK_EQ(err("{\"watering\":\"x\"}"), "display.watering:unsupported");
    CHECK_EQ(err("{\"page_s\":2}"), "display.page_s:range");
    CHECK_EQ(err("{\"brightness_pct\":0}"), "display.brightness_pct:range");
    CHECK_EQ(err("{\"pages\":[{\"page\":\"clock\",\"enabled\":true},{\"page\":\"clock\",\"enabled\":true}]}"), "display.pages[1].page:duplicate");
    CHECK_EQ(err("{\"pages\":[{\"page\":\"news\",\"enabled\":true}]}"), "display.pages[0].page:unsupported");
    CHECK_EQ(err("{\"pages\":{}}"), "display.pages:type");

    Config c;
    Errors e;
    REQUIRE(config_from_text("{\"schema_version\":1,\"display\":{\"pages\":[{\"page\":\"clock\",\"enabled\":true}]}}", c, e));
    CHECK(c.display.pages[0].page == DisplayPage::Clock && c.display.pages[0].enabled);
    std::set<DisplayPage> all;
    for (size_t i = 0; i < kDisplayPages; ++i) {
        all.insert(c.display.pages[i].page);
        if (i) CHECK(!c.display.pages[i].enabled);
    }
    CHECK_EQ(all.size(), kDisplayPages);

    Config bad = gctest::base_config();
    bad.display.address = 0x20;  // the relay expander has this address, on the other bus
    Inventory inv;
    inv.outputs.push_back({"local", 8, false, false});
    inv.inputs = 8;
    Errors v;
    CHECK(!validate_config(bad, inv, v));
}

TEST("display canvas: memory layout, clipping and UTF-8") {
    Canvas c;
    c.pixel(3, 9);
    CHECK_EQ(static_cast<int>(c.frame()[128 + 3]), 2);  // second page, second bit from the top
    c.pixel(-1, 0);
    c.pixel(0, 64);
    c.text(120, 60, "Wide text", kFontHuge);
    c.text(-5, -5, "x", kFontSmall);
    CHECK(c.get(3, 9));

    CHECK_EQ(text_length("Wejście żółć"), 12u);
    CHECK_EQ(text_fit("Wejście żółć", 9), "Wejście ż");
    CHECK_EQ(text_fit("Trawnik Płot", 8), "Trawnik");  // no trailing space
    CHECK_EQ(text_length("\xC5"), 1u);                 // cut in the middle of a character
    CHECK_EQ(text_length("\xFF\xFE"), 2u);

    Canvas a, b, q, e;
    a.text(0, 0, "ł", kFontSmall);
    b.text(0, 0, "l", kFontSmall);
    q.text(0, 0, "?", kFontSmall);
    e.text(0, 0, "€", kFontSmall);  // not in the font
    CHECK(a.frame() != b.frame());
    CHECK(a.frame() != q.frame());
    CHECK(e.frame() == q.frame());
}

TEST("display: disabled = the panel is never touched") {
    Rig t([](Config& c) { c.display.enabled = false; });
    t.run(5);
    CHECK_EQ(t.panel.begins, 0);
    CHECK_EQ(t.panel.pages, 0);
    CHECK_EQ(std::string(to_string(t.d.status().state)), "off");
}

TEST("display: idle screens in the configured order, only the chosen ones") {
    Rig t([](Config& c) {
        only(c, {DisplayPage::Clock, DisplayPage::Info, DisplayPage::Zones, DisplayPage::Sensor});
        c.display.off_min = 0;
        std::swap(c.display.pages[3], c.display.pages[4]);  // information before the clock
    });
    std::vector<std::string> seen;
    for (int i = 0; i < 90 * 4; ++i) {
        t.r.run_ms(250, 250);
        t.step();
        if (seen.empty() || seen.back() != t.screen()) seen.push_back(t.screen());
    }
    REQUIRE(seen.size() >= 4u);
    CHECK_EQ(seen[0], "info");
    CHECK_EQ(seen[1], "clock");
    CHECK_EQ(seen[2], "zones");
    CHECK_EQ(seen[3], "info");  // no sensor configured: its screen is left out
    CHECK(t.panel.shown == t.d.status().frame);
    CHECK_EQ(static_cast<int>(t.d.status().address), 0x3D);
}

TEST("display: watering takes over, then the idle screens return") {
    Rig t([](Config& c) { only(c, {DisplayPage::Clock}); });
    t.run(1);
    CHECK_EQ(t.screen(), "clock");
    CHECK(t.r.arm().err == Err::Ok);
    CHECK(t.r.start_zone(1, 20).err == Err::Ok);
    t.run(3);
    CHECK_EQ(t.screen(), "watering");
    const auto a = t.d.status().frame;
    t.run(2);
    CHECK(t.d.status().frame != a);  // the time runs
    t.run(25);
    CHECK_EQ(t.screen(), "clock");
}

TEST("display: alternating watering screens") {
    Rig t([](Config& c) { c.display.watering = DisplayWatering::Alternate; c.display.page_s = 3; });
    t.r.arm();
    t.r.start_zone(1, 60);
    std::set<std::string> seen;
    for (int i = 0; i < 20; ++i) { t.run(1); seen.insert(t.screen()); }
    CHECK(seen.count("watering") == 1 && seen.count("queue") == 1);
}

TEST("display: a critical alarm hides everything, a warning takes every other turn") {
    Rig t([](Config& c) { only(c, {DisplayPage::Clock}); });
    auto raise = [&](const char* code, Severity s) {
        Command c;
        c.type = CmdType::ReportAlarm;
        c.code = code;
        c.severity = s;
        t.r.cmd(c);
    };
    raise("sensor_low", Severity::Warning);
    std::set<std::string> seen;
    for (int i = 0; i < 20; ++i) { t.run(1); seen.insert(t.screen()); }
    CHECK(seen == (std::set<std::string>{"alarm", "clock"}));
    raise("network_init_failed", Severity::Critical);
    t.run(1);
    seen.clear();
    for (int i = 0; i < 20; ++i) { t.run(1); seen.insert(t.screen()); }
    CHECK(seen == (std::set<std::string>{"alarm"}));
}

TEST("display: goes dark after the set time; watering and a new alarm wake it") {
    Rig t([](Config& c) { c.display.off_min = 1; });
    t.run(55);
    CHECK(t.panel.power);
    t.run(10);
    CHECK(!t.panel.power);
    CHECK(t.d.status().asleep);
    const int pages = t.panel.pages;
    t.run(30);
    CHECK_EQ(t.panel.pages, pages);  // nothing is sent to a dark panel
    t.r.arm();
    t.r.start_zone(1, 90);
    t.run(80);
    CHECK(t.panel.power);  // on for the whole watering, longer than the time to go dark
    t.run(80);
    CHECK(!t.panel.power);
    const int begins = t.panel.begins;
    Command c;
    c.type = CmdType::ReportAlarm;
    c.code = "sensor_low";  // not time_invalid: the controller clears that one itself
    c.severity = Severity::Warning;
    t.r.cmd(c);
    t.run(1);
    CHECK(t.panel.power);
    CHECK_EQ(t.panel.begins, begins + 1);  // initialised again: it may have lost its supply in the dark
    t.run(70);
    CHECK(!t.panel.power);  // an old alarm does not keep it on (burn-in)
}

TEST("display: a short press of the arm button wakes it without arming") {
    Rig t([](Config& c) {
        c.display.off_min = 1;
        c.inputs[2].enabled = true;
        c.inputs[2].function = InputFunction::Arm;
    });
    t.run(65);
    CHECK(!t.panel.power);
    for (int i = 0; i < 2; ++i) {
        t.r.clock.advance_ms(250);
        t.r.ctl->update_inputs(4, true, t.r.clock.mono_ms(), t.r.clock.wall());
        t.r.tick();
        t.step();
    }
    t.run(1);
    CHECK(t.panel.power);
    CHECK(t.r.ctl->mode() == Mode::Disarmed);
}

TEST("display: brightness by day and in the quiet hours") {
    Rig t;  // Monday 05:00, quiet until 07:00
    t.run(1);
    CHECK_EQ(t.panel.contrast, 5 * 255 / 100);
    Rig day([](Config& c) { c.signals.quiet_end_min = 4 * 60; });
    day.run(1);
    CHECK_EQ(day.panel.contrast, 60 * 255 / 100);
}

TEST("display: a missing panel is tried every 30 s and picked up when it appears") {
    Rig t([](Config& c) { c.display.off_min = 0; });
    t.panel.online = false;
    t.run(29);
    CHECK_EQ(t.panel.begins, 1);
    CHECK_EQ(std::string(to_string(t.d.status().state)), "error");
    CHECK(lit(t.d.status().frame) > 0);  // the preview works without a panel
    t.run(62);
    CHECK_EQ(t.panel.begins, 4);
    t.panel.online = true;
    t.run(31);
    CHECK_EQ(std::string(to_string(t.d.status().state)), "ok");
    CHECK(t.panel.power);
    CHECK(t.panel.shown == t.d.status().frame);
}

TEST("display: a cable pulled out stops the transfers after three attempts") {
    Rig t([](Config& c) { c.display.off_min = 0; only(c, {DisplayPage::Clock}); });
    t.run(2);
    t.panel.online = false;
    t.d.request_test();  // a new image to send
    t.panel.pages = 0;
    t.run(20);
    CHECK_EQ(t.panel.pages, 3);
    CHECK_EQ(std::string(to_string(t.d.status().state)), "error");
    t.panel.online = true;
    t.run(20);
    CHECK_EQ(std::string(to_string(t.d.status().state)), "ok");
    CHECK(t.panel.shown == t.d.status().frame);
}

TEST("display: a changed address applies at once, also during the pause") {
    Rig t;
    t.panel.online = false;
    t.run(2);
    t.panel.online = true;
    Config c = t.r.ctl->config();
    c.display.address = 0x3C;
    t.set_config(c);
    t.run(1);
    CHECK_EQ(static_cast<int>(t.panel.last_address), 0x3C);
    CHECK_EQ(std::string(to_string(t.d.status().state)), "ok");
    c.display.enabled = false;
    t.set_config(c);
    t.run(1);
    CHECK(!t.panel.power);
    CHECK_EQ(std::string(to_string(t.d.status().state)), "off");
}

TEST("display: test image for 10 s, then back") {
    Rig t([](Config& c) { only(c, {DisplayPage::Clock}); });
    t.run(1);
    t.d.request_test();
    t.run(1);
    CHECK_EQ(t.screen(), "test");
    Canvas::Frame f = t.d.status().frame;
    CHECK((f[0] & 1) && (f[127] & 1) && (f[7 * 128] & 0x80) && (f[1023] & 0x80));  // all four corners
    t.run(11);
    CHECK_EQ(t.screen(), "clock");
}

TEST("display: the last watering, finished and stopped") {
    Rig t([](Config& c) { only(c, {DisplayPage::Last, DisplayPage::Clock}); c.display.off_min = 0; c.display.page_s = 3; });
    std::set<std::string> seen;
    for (int i = 0; i < 10; ++i) { t.run(1); seen.insert(t.screen()); }
    CHECK(!seen.count("last"));  // nothing yet
    t.r.arm();
    t.r.start_zone(1, 5);
    t.run(12);
    for (int i = 0; i < 10; ++i) { t.run(1); seen.insert(t.screen()); }
    CHECK(seen.count("last"));
}

TEST("display: every screen draws something in both languages, with long names and extreme values") {
    Config c = gctest::base_config();
    for (Zone& z : c.zones) z.name = "Żywopłot za garażem od północy";
    for (Program& p : c.programs) p.name = "Podlewanie wieczorne trawnika";
    c.adjust_pct = 200;
    c.adjust_monthly.enabled = true;
    c.adjust_monthly.pct.fill(200);
    for (const char* lang : {"pl", "en"}) {
        c.language = lang;
        gctest::Rig r(true, c);
        r.arm();
        r.start_zone(1, 3600);
        r.run_ms(3000);
        StatusSnapshot s;
        r.ctl->fill(s, r.clock.mono_ms(), r.clock.wall());
        s.rain_interrupt_in_s = 42;
        s.phase_deadline_ms = s.taken_ms + 90000;
        Alarm al;
        al.code = "supervisor_unassigned_on";
        al.detail = "local:8 a very long technical detail";
        al.severity = Severity::Critical;
        s.alarms = {al};
        for (InputState& i : s.inputs) { i.enabled = true; i.function = InputFunction::Rain; }
        s.next_runs = {{1, s.wall.utc + 86400 * 9}, {2, s.wall.utc + 60}, {3, s.wall.utc + 7200}};
        DisplayModel m;
        m.snap = &s;
        parse_posix_tz(c.time.tz_posix, m.tz);
        m.local = to_local(m.tz, s.wall.utc);
        SensorView v;
        v.cfg.id = 1;
        v.cfg.name = "Ciśnienie";
        v.reading.has_value = true;
        v.reading.value = -123456;
        v.reading.state = SensorState::Ok;
        m.sensors = {v, v, v, v, v};
        SensorTrend tr;
        tr.sensor = 1;
        for (int i = 0; i < 128; ++i) tr.points.push_back({i % 10 != 0, i * 100});
        m.trend = &tr;
        m.last.valid = true;
        m.last.program_id = 1;
        m.last.start_utc = m.last.end_utc = s.wall.utc;
        m.run_pos = 32;
        m.run_total = 64;
        m.version = "0.6.0-rc.9";
        for (int k = 1; k <= static_cast<int>(DisplayScreen::Adjust); ++k) {
            Canvas cv;
            draw_screen(cv, static_cast<DisplayScreen>(k), m);
            if (lit(cv.frame()) < 60) gctest::report(__FILE__, __LINE__, std::string("empty screen ") + to_string(static_cast<DisplayScreen>(k)));
        }
    }
}

TEST("api: display state, next screen and test image") {
    FakePanel panel;
    DisplayRunner d(panel, {});
    Config c = gctest::base_config();
    gctest::EngineRig r(c, true, 512, [&](gctest::EngineRig&, ApiHooks& h) { h.display = [&d] { return &d; }; });
    d.step(r.clock.mono_ms(), r.snap(), r.log);
    CHECK_EQ(r.get("/api/v1/display", false).status, 401);
    HttpResponse g = r.get("/api/v1/display");
    CHECK_EQ(g.status, 200);
    CHECK_EQ(gctest::jstr(g.body, "state"), "off");
    CHECK_EQ(gctest::jstr(g.body, "frame").size(), Canvas::kBytes * 2);
    CHECK_EQ(r.post("/api/v1/display/test").status, 409);

    gctest::EngineRig none;
    CHECK_EQ(none.get("/api/v1/display").status, 501);

    c.display.enabled = true;
    gctest::EngineRig on(c, true, 512, [&](gctest::EngineRig&, ApiHooks& h) { h.display = [&d] { return &d; }; });
    CHECK_EQ(on.post("/api/v1/display/test").status, 200);
    CHECK_EQ(on.post("/api/v1/display/next").status, 200);
    CHECK_EQ(on.post("/api/v1/display/other").status, 404);
    d.step(on.clock.mono_ms(), on.snap(), on.log);
    CHECK_EQ(gctest::jstr(on.get("/api/v1/display").body, "screen"), "test");
}
