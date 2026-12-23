// Prints every screen of the status display (ADR-061) with sample data, for the pictures in docs/OLED.md: one line per
// screen, "<name> <1024 bytes in hex>". The images come from draw_screen(), the same code as in the firmware.
// Used by scripts/gen_oled_images.py; nothing here runs on the device.
#include <cmath>
#include <cstdio>

#include "gc/crypto.hpp"
#include "gc/display.hpp"

using namespace gc;

namespace {

constexpr int64_t kNow = 1782108720;  // Monday, 2026-06-22 08:12 in Poland
constexpr int64_t kDay = 86400;
constexpr uint64_t kUptimeMs = (12 * 24 + 5) * 3600000ull;

SensorView sensor(uint16_t id, const char* name, SensorType type, int64_t v20, uint8_t decimals, int64_t value) {
    SensorView v;
    v.cfg.id = id;
    v.cfg.name = name;
    v.cfg.type = type;
    v.cfg.v20 = v20;
    v.cfg.decimals = decimals;
    v.reading.state = SensorState::Ok;
    v.reading.has_value = true;
    v.reading.value = value;
    return v;
}

Config sample_config() {
    Config c;
    c.language = "pl";
    const char* const zones[] = {"Trawnik front", "Trawnik tył", "Rabaty", "Żywopłot", "Warzywnik", "Drzewa"};
    for (uint16_t i = 0; i < 6; ++i) {
        Zone z;
        z.id = static_cast<uint16_t>(i + 1);
        z.name = zones[i];
        c.zones.push_back(z);
    }
    c.zones.back().enabled = false;
    const char* const programs[] = {"Trawnik rano", "Rabaty wieczór", "Warzywnik"};
    for (uint16_t i = 0; i < 3; ++i) {
        Program p;
        p.id = static_cast<uint16_t>(i + 1);
        p.name = programs[i];
        p.steps = {{1, 600}, {2, 600}, {3, 300}, {4, 420}};
        c.programs.push_back(p);
    }
    c.adjust_pct = 110;
    c.adjust_monthly.enabled = true;
    c.adjust_monthly.pct[5] = 120;
    return c;
}

RunItem item(uint16_t zone, uint32_t duration_s) {
    RunItem r;
    r.zone_id = zone;
    r.program_id = 1;
    r.program_run = 1;
    r.duration_s = duration_s;
    return r;
}

InputState input(uint8_t channel, InputFunction f) {
    InputState i;
    i.channel = channel;
    i.configured = i.enabled = i.valid = true;
    i.function = f;
    return i;
}

void print(DisplayScreen s, const DisplayModel& m) {
    Canvas c;
    draw_screen(c, s, m);
    std::printf("%s %s\n", to_string(s), to_hex(c.frame().data(), c.frame().size()).c_str());
}

}  // namespace

int main() {
    const auto cfg = std::make_shared<Config>(sample_config());

    StatusSnapshot idle;
    idle.taken_ms = kUptimeMs;
    idle.wall = {true, kNow};
    idle.mode = Mode::Auto;
    idle.config = cfg;
    idle.next_runs = {{1, kNow + kDay - 132 * 60}, {2, kNow + 648 * 60}, {3, kNow + 2 * kDay - 72 * 60}};
    idle.inputs = {input(1, InputFunction::Rain), input(7, InputFunction::Stop), input(8, InputFunction::Arm)};
    idle.inputs[0].active = true;

    // A pressure line: at rest, then a watering, then at rest again.
    SensorTrend trend;
    trend.sensor = 1;
    for (int i = 0; i < Canvas::kWidth; ++i) {
        const bool watering = i > 40 && i < 88;
        trend.points.push_back({true, static_cast<int64_t>((watering ? 2650 : 3400) + 60 * std::sin(i * 0.9) + 40 * std::sin(i * 0.23))});
    }

    DisplayModel m;
    m.snap = &idle;
    parse_posix_tz(cfg->time.tz_posix, m.tz);
    m.local = to_local(m.tz, kNow);
    m.sensors = {sensor(1, "Ciśnienie wody", SensorType::Pressure, 16000, 2, 3420),
                 sensor(2, "Gleba", SensorType::SoilMoisture, 100000000, 0, 34000000),
                 sensor(3, "Temp. gleby", SensorType::SoilTemperature, 80000000, 1, 18400000)};
    m.trend = &trend;
    m.net = {"Wi-Fi", "192.168.1.50", true, true};
    m.version = "0.6.0";
    m.last.valid = true;
    m.last.program_id = 1;
    m.last.start_utc = kNow - 132 * 60;
    m.last.end_utc = kNow - 98 * 60;
    m.last.zones_done = 4;
    m.last.code = "completed";

    for (size_t i = 0; i < kDisplayPages; ++i) print(idle_screen(static_cast<DisplayPage>(i)), m);
    print(DisplayScreen::Test, m);

    StatusSnapshot disarmed = idle;
    disarmed.mode = Mode::Disarmed;
    m.snap = &disarmed;
    print(DisplayScreen::Disarmed, m);

    StatusSnapshot alarm = idle;
    Alarm a;
    a.id = 1;
    a.code = "sensor_low";
    a.detail = "#1 Ciśnienie wody";
    alarm.alarms = {a};
    m.snap = &alarm;
    print(DisplayScreen::Alarm, m);

    StatusSnapshot run = idle;
    run.phase = Phase::Watering;
    run.has_current = true;
    run.current = item(2, 600);
    run.deadline_ms = run.taken_ms + 252 * 1000;
    run.queue = {item(3, 300), item(4, 420)};
    m.snap = &run;
    m.run_pos = 2;
    m.run_total = 4;
    print(DisplayScreen::Watering, m);
    print(DisplayScreen::Queue, m);

    StatusSnapshot rain = run;
    rain.rain_interrupt_in_s = 42;
    m.snap = &rain;
    print(DisplayScreen::Rain, m);

    StatusSnapshot soak = run;
    soak.phase = Phase::Soak;
    soak.has_current = false;
    RunItem second = item(1, 300);
    second.cycle = 2;
    second.cycles = 3;
    soak.queue = {second};
    soak.phase_deadline_ms = soak.taken_ms + 754 * 1000;
    m.snap = &soak;
    print(DisplayScreen::Soak, m);
    return 0;
}
