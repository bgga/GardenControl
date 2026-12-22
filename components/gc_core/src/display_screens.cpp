// The screens of the status display (ADR-061). Pure drawing from a DisplayModel: same input, same image.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "gc/display.hpp"

namespace gc {

namespace {

struct Text {
    const char* pl;
    const char* en;
};
const char* tr(const DisplayModel& m, const Text& t) { return m.snap->config->language == "en" ? t.en : t.pl; }
const char* tr(const DisplayModel& m, const char* pl, const char* en) { return tr(m, Text{pl, en}); }

// Texts of the alarms, short enough for two lines of 16 characters. Checked by tests/js/check_panel_texts.mjs.
struct AlarmText {
    const char* code;
    Text text;
};
const AlarmText kAlarmTexts[] = {
    {"config_invalid", {"Zła konfiguracja, domyślna", "Bad config, defaults used"}},
    {"config_load_failed", {"Błąd odczytu konfiguracji", "Config load failed"}},
    {"config_persist_failed", {"Błąd zapisu konfiguracji", "Config save failed"}},
    {"cycle_limit_exceeded", {"Przekroczony limit cyklu", "Cycle limit exceeded"}},
    {"expander_init_failed", {"Przekaźniki nie odpowiadają", "Relays do not answer"}},
    {"input_read_failed", {"Błąd odczytu wejść", "Input read error"}},
    {"network_init_failed", {"Sieć nie wystartowała", "Network did not start"}},
    {"output_driver_reset", {"Reset układu przekaźników", "Relay chip was reset"}},
    {"output_unknown", {"Stan wyjścia nieznany", "Output state unknown"}},
    {"output_write_failed", {"Błąd zapisu wyjścia", "Output write failed"}},
    {"readback_failed", {"Błąd odczytu przekaźników", "Relay readback failed"}},
    {"readback_failed_while_on", {"Błąd odczytu przy podlewaniu", "Readback failed in watering"}},
    {"reset_abnormal", {"Nieprawidłowy restart", "Abnormal restart"}},
    {"time_invalid", {"Czas nieustalony", "Clock not set"}},
    {"sensor_low", {"Wartość poniżej progu", "Value below the limit"}},
    {"sensor_high", {"Wartość powyżej progu", "Value above the limit"}},
    {"supervisor_master_without_zone", {"Zawór główny bez sekcji", "Master valve without zone"}},
    {"supervisor_on_too_long", {"Wyjście włączone za długo", "Output on for too long"}},
    {"supervisor_readback_mismatch", {"Zły stan przekaźnika", "Wrong relay state"}},
    {"supervisor_unassigned_on", {"Włączone obce wyjście", "Unassigned output on"}},
};

const Text kDays[] = {{"pon", "Mon"}, {"wt", "Tue"}, {"śr", "Wed"}, {"czw", "Thu"}, {"pt", "Fri"}, {"sob", "Sat"}, {"ndz", "Sun"}};
const Text kMonthOf[] = {{"stycznia", "Jan"}, {"lutego", "Feb"}, {"marca", "Mar"}, {"kwietnia", "Apr"}, {"maja", "May"}, {"czerwca", "Jun"},
                         {"lipca", "Jul"}, {"sierpnia", "Aug"}, {"września", "Sep"}, {"października", "Oct"}, {"listopada", "Nov"}, {"grudnia", "Dec"}};
const Text kMonths[] = {{"styczeń", "January"}, {"luty", "February"}, {"marzec", "March"}, {"kwiecień", "April"}, {"maj", "May"}, {"czerwiec", "June"},
                        {"lipiec", "July"}, {"sierpień", "August"}, {"wrzesień", "September"}, {"październik", "October"}, {"listopad", "November"}, {"grudzień", "December"}};

constexpr int kSmallLine = 12;
constexpr int kBottom = 52;  // last small line

std::string hhmm(const CivilTime& t) {
    char b[16];
    std::snprintf(b, sizeof b, "%02d:%02d", t.hour, t.minute);
    return b;
}

std::string clock_text(const DisplayModel& m) { return m.snap->wall.valid ? hhmm(m.local) : "--:--"; }

// 4:07, 04:12 (wide) or 1:02:33
std::string countdown(uint64_t s, bool wide) {
    char b[32];
    const auto h = static_cast<unsigned>(s / 3600), mi = static_cast<unsigned>(s / 60 % 60), se = static_cast<unsigned>(s % 60);
    if (h) std::snprintf(b, sizeof b, "%u:%02u:%02u", h, mi, se);
    else std::snprintf(b, sizeof b, wide ? "%02u:%02u" : "%u:%02u", mi, se);
    return b;
}

uint64_t left_s(uint64_t deadline_ms, uint64_t now_ms) { return deadline_ms > now_ms ? (deadline_ms - now_ms + 999) / 1000 : 0; }

int64_t local_days(const DisplayModel& m, int64_t utc) {
    const CivilTime t = to_local(m.tz, utc);
    return days_from_civil(t.year, t.month, t.day);
}

std::string day_text(const DisplayModel& m, int64_t utc, bool today_named) {
    const int64_t diff = local_days(m, utc) - local_days(m, m.snap->wall.utc);
    if (diff == 0) return today_named ? tr(m, "dziś", "today") : "";
    if (diff == 1 && today_named) return tr(m, "jutro", "tomorrow");
    const CivilTime t = to_local(m.tz, utc);
    if (diff > -7 && diff < 7) return tr(m, kDays[t.wday - 1]);
    char b[16];
    std::snprintf(b, sizeof b, "%d.%02d", t.day, t.month);
    return b;
}

std::string moment(const DisplayModel& m, int64_t utc, bool today_named) {
    const std::string d = day_text(m, utc, today_named);
    return d + (d.empty() ? "" : " ") + hhmm(to_local(m.tz, utc));
}

const char* mode_text(const DisplayModel& m) {
    switch (m.snap->mode) {
        case Mode::Auto: return "AUTO";
        case Mode::Manual: return tr(m, "RĘCZNY", "MANUAL");
        case Mode::Service: return tr(m, "SERWIS", "SERVICE");
        case Mode::Fault: return tr(m, "AWARIA", "FAULT");
        case Mode::Disarmed: break;
    }
    return tr(m, "ROZBROJONY", "DISARMED");
}

std::string zone_name(const DisplayModel& m, uint16_t id) {
    const Zone* z = m.snap->config->zone(id);
    return z ? z->name : "#" + std::to_string(id);
}

std::string program_name(const DisplayModel& m, uint16_t id) {
    const Program* p = m.snap->config->program(id);
    return p ? p->name : "#" + std::to_string(id);
}

void header(Canvas& c, const std::string& left, const std::string& right, bool inverted = false) {
    if (inverted) c.fill(0, 0, Canvas::kWidth - 1, 11);
    else c.hline(0, Canvas::kWidth - 1, 12);
    c.text(1, 0, text_fit(left, 20 - text_length(right)), kFontSmall, !inverted);
    c.text_right(127, 0, right, kFontSmall, !inverted);
}

// A line with a name on the left, shortened to leave room for the value on the right.
void row(Canvas& c, int y, const std::string& name, const std::string& value, bool on = true, int x1 = Canvas::kWidth) {
    const size_t used = text_length(value) + (value.empty() ? 0 : 1);
    c.text(0, y, text_fit(name, used < 21 ? 21 - used : 0), kFontSmall, on);
    c.text_right(x1, y, value, kFontSmall, on);
}

void title(Canvas& c, int y, const std::string& s) {  // 16 characters in bold, a longer one in the small font
    if (text_length(s) <= 16) c.text(0, y, s, kFontMedium);
    else c.text(0, y + 1, text_fit(s, 21), kFontSmall);
}

// Up to two lines of 16 characters, broken at spaces.
void wrapped(Canvas& c, int y, const std::string& s) {
    std::string line[2];
    size_t i = 0;
    int n = 0;
    while (i < s.size()) {
        const size_t e = std::min(s.find(' ', i), s.size());
        const std::string word = s.substr(i, e - i);
        if (!line[n].empty() && text_length(line[n]) + 1 + text_length(word) > 16) {
            if (n == 1) break;
            ++n;
        }
        line[n] += (line[n].empty() ? "" : " ") + word;
        i = e + 1;
    }
    c.text(0, y, text_fit(line[0], 16), kFontMedium);
    c.text(0, y + 16, text_fit(line[1], 16), kFontMedium);
}

std::string number(const DisplayModel& m, const SensorCfg& s, int64_t counts) {
    char b[40];
    std::snprintf(b, sizeof b, "%.*f", std::min<int>(s.decimals, 3), counts_to_units(s.type, counts));
    std::string out = b;
    if (m.snap->config->language != "en") std::replace(out.begin(), out.end(), '.', ',');
    return out;
}

const char* no_value(const DisplayModel& m, SensorState s) {
    switch (s) {
        case SensorState::Waiting: return "...";
        case SensorState::Open: return tr(m, "brak sygnału", "no signal");
        case SensorState::Over: return tr(m, "poza zakresem", "over range");
        default: return tr(m, "brak odczytu", "no reading");
    }
}

// The scheduled starts, nearest first.
std::vector<std::pair<int64_t, uint16_t>> starts(const DisplayModel& m) {
    std::vector<std::pair<int64_t, uint16_t>> v;
    if (m.snap->wall.valid)
        for (const auto& n : m.snap->next_runs)
            if (n.second > 0) v.emplace_back(n.second, n.first);
    std::sort(v.begin(), v.end());
    return v;
}

std::string position(const DisplayModel& m) { return m.run_total ? std::to_string(m.run_pos) + "/" + std::to_string(m.run_total) : ""; }

// The item that waters, opens or comes next, and the time it still needs.
const RunItem* running_item(const StatusSnapshot& s) {
    if (s.has_current) return &s.current;
    return s.queue.empty() ? nullptr : &s.queue.front();
}
uint64_t running_left_s(const StatusSnapshot& s) {
    if (s.phase == Phase::Watering) return left_s(s.deadline_ms, s.taken_ms);
    const RunItem* r = running_item(s);
    return r ? r->duration_s : 0;
}

void draw_watering(Canvas& c, const DisplayModel& m) {
    const StatusSnapshot& s = *m.snap;
    header(c, mode_text(m), clock_text(m));
    const RunItem* it = running_item(s);
    const bool watering = s.phase == Phase::Watering;
    if (!it) {
        title(c, 14, tr(m, "Kończę", "Finishing"));
        return;
    }
    title(c, 14, zone_name(m, it->zone_id));
    const uint64_t left = running_left_s(s);
    const std::string time = countdown(left, true);
    c.text(0, 30, time, text_length(time) > 5 ? kFontMedium : kFontBig);
    if (watering && it->duration_s) {
        const uint64_t done = it->duration_s > left ? it->duration_s - left : 0;
        c.rect(86, 37, 127, 45);
        const int w = static_cast<int>(38 * done / it->duration_s);
        if (w) c.fill(88, 39, 87 + w, 43);
    } else if (!watering) {
        c.text_right(128, 35, tr(m, "czeka", "waits"), kFontSmall);
    }
    const RunItem* next = s.has_current ? (s.queue.empty() ? nullptr : &s.queue.front()) : (s.queue.size() > 1 ? &s.queue[1] : nullptr);
    row(c, kBottom, next ? tr(m, "dalej: ", "next: ") + zone_name(m, next->zone_id) : "", position(m));
}

void draw_queue(Canvas& c, const DisplayModel& m) {
    const StatusSnapshot& s = *m.snap;
    const RunItem* it = running_item(s);
    header(c, it && it->program_id ? program_name(m, it->program_id) : mode_text(m), m.run_total ? position(m) : clock_text(m));
    if (!it) return;
    c.fill(0, 14, 127, 25);
    c.text(2, 14, text_fit(zone_name(m, it->zone_id), 14), kFontSmall, false);
    c.text_right(126, 14, countdown(running_left_s(s), true), kFontSmall, false);
    const size_t skip = s.has_current ? 0 : 1;
    for (size_t k = 0; k < 3 && k + skip < s.queue.size(); ++k)
        row(c, 27 + static_cast<int>(k) * kSmallLine, zone_name(m, s.queue[k + skip].zone_id), countdown(s.queue[k + skip].duration_s, false), true, 126);
}

void draw_soak(Canvas& c, const DisplayModel& m) {
    const StatusSnapshot& s = *m.snap;
    header(c, tr(m, "WSIĄKANIE", "SOAKING"), clock_text(m));
    const RunItem* it = running_item(s);
    if (!it) return;
    title(c, 14, zone_name(m, it->zone_id));
    const std::string time = countdown(left_s(s.phase_deadline_ms, s.taken_ms), true);
    c.text(0, 30, time, text_length(time) > 5 ? kFontMedium : kFontBig);
    if (it->cycles > 1) {
        c.text_right(128, 30, tr(m, "cykl", "cycle"), kFontSmall);
        c.text_right(128, 41, std::to_string(it->cycle) + "/" + std::to_string(it->cycles), kFontSmall);
    }
    row(c, kBottom, tr(m, "do podlewania", "until watering"), "");
}

void draw_rain(Canvas& c, const DisplayModel& m) {
    const StatusSnapshot& s = *m.snap;
    header(c, tr(m, "DESZCZ", "RAIN"), clock_text(m), true);
    c.text(0, 14, tr(m, "Przerwę za", "Ends in"), kFontMedium);
    c.text(0, 30, countdown(static_cast<uint64_t>(std::max<int32_t>(s.rain_interrupt_in_s, 0)), true), kFontBig);
    const RunItem* it = running_item(s);
    if (it) row(c, kBottom, zone_name(m, it->zone_id), position(m));
}

void draw_alarm(Canvas& c, const DisplayModel& m) {
    const auto open = display_alarms(*m.snap);
    if (open.empty()) return;
    const Alarm& a = *open[m.alarm % open.size()];
    header(c, open.size() > 1 ? "! ALARM " + std::to_string(m.alarm % open.size() + 1) + "/" + std::to_string(open.size()) : "! ALARM",
           clock_text(m), true);
    std::string text = a.code;
    for (const AlarmText& t : kAlarmTexts)
        if (a.code == t.code) text = tr(m, t.text);
    wrapped(c, 14, text);
    row(c, kBottom, a.detail, "");
}

void draw_disarmed(Canvas& c, const DisplayModel& m) {
    header(c, tr(m, "STEROWNIK", "CONTROLLER"), clock_text(m));
    c.text_center(18, mode_text(m), kFontMedium);
    c.text_center(38, tr(m, "harmonogram", "the schedule"), kFontSmall);
    c.text_center(49, tr(m, "nie podlewa", "does not water"), kFontSmall);
}

void draw_next(Canvas& c, const DisplayModel& m) {
    header(c, mode_text(m), clock_text(m));
    const auto v = starts(m);
    c.text(0, 14, tr(m, "Następny start:", "Next start:"), kFontSmall);
    if (v.empty()) {
        wrapped(c, 27, m.snap->wall.valid ? tr(m, "nic nie zaplanowano", "nothing scheduled") : tr(m, "Czas nieustalony", "Clock not set"));
        return;
    }
    title(c, 25, program_name(m, v[0].second));
    c.text(0, 39, moment(m, v[0].first, true), kFontMedium);
    const int64_t min = std::max<int64_t>(0, (v[0].first - m.snap->wall.utc + 59) / 60);
    char b[48];
    if (min >= 24 * 60) std::snprintf(b, sizeof b, tr(m, "za %d d %d h", "in %d d %d h"), static_cast<int>(min / 1440), static_cast<int>(min / 60 % 24));
    else if (min >= 60) std::snprintf(b, sizeof b, tr(m, "za %d h %d min", "in %d h %d min"), static_cast<int>(min / 60), static_cast<int>(min % 60));
    else std::snprintf(b, sizeof b, tr(m, "za %d min", "in %d min"), static_cast<int>(min));
    c.text_right(128, kBottom, b, kFontSmall);
}

void draw_upcoming(Canvas& c, const DisplayModel& m) {
    header(c, tr(m, "NAJBLIŻSZE", "UPCOMING"), clock_text(m));
    const auto v = starts(m);
    for (size_t i = 0; i < v.size() && i < 4; ++i)
        row(c, 14 + static_cast<int>(i) * kSmallLine, program_name(m, v[i].second), moment(m, v[i].first, false));
}

void draw_clock(Canvas& c, const DisplayModel& m) {
    c.text_center(6, hhmm(m.local), kFontHuge);
    c.text_center(46, std::string(tr(m, kDays[m.local.wday - 1])) + ", " + std::to_string(m.local.day) + " " + tr(m, kMonthOf[m.local.month - 1]), kFontSmall);
}

void draw_info(Canvas& c, const DisplayModel& m) {
    header(c, tr(m, "STEROWNIK", "CONTROLLER"), clock_text(m));
    c.text(0, 14, m.net.ip.empty() ? tr(m, "sieć: brak połączenia", "network: offline") : text_fit(m.net.link + " " + m.net.ip, 21), kFontSmall);
    c.text(0, 26, std::string("MQTT ") + (!m.net.mqtt_enabled ? tr(m, "wyłączone", "off") : m.net.mqtt_connected ? tr(m, "połączone", "connected")
                                                                                               : tr(m, "brak połączenia", "offline")), kFontSmall);
    const uint64_t h = m.snap->taken_ms / 3600000;
    c.text(0, 38, tr(m, "działa ", "up ") + std::to_string(h / 24) + " d " + std::to_string(h % 24) + " h", kFontSmall);
    c.text(0, 50, text_fit(m.version, 21), kFontSmall);
}

void draw_sensor(Canvas& c, const DisplayModel& m) {
    const SensorView* v = trend_sensor(m.snap->config->display, m.sensors);
    if (!v) return;
    header(c, v->cfg.name, clock_text(m));
    if (!v->reading.has_value) {
        c.text(0, 17, no_value(m, v->reading.state), kFontMedium);
    } else {
        const std::string val = number(m, v->cfg, v->reading.value);
        const Font& f = text_length(val) > 4 ? kFontMedium : kFontBig;
        c.text(0, 14, val, f);
        c.text(text_width(val, f) + 3, &f == &kFontBig ? 23 : 17, text_fit(v->cfg.unit_text(), 4), kFontSmall);
    }
    if (!m.trend || m.trend->sensor != v->cfg.id) return;
    const auto& p = m.trend->points;
    int64_t lo = 0, hi = 0;
    bool any = false;
    for (const auto& q : p) {
        if (!q.valid) continue;
        lo = any ? std::min(lo, q.value) : q.value;
        hi = any ? std::max(hi, q.value) : q.value;
        any = true;
    }
    if (!any) return;
    if (v->reading.has_value) {
        c.text_right(128, 14, number(m, v->cfg, hi), kFontSmall);  // highest and lowest of the chart
        c.text_right(128, 25, number(m, v->cfg, lo), kFontSmall);
    }
    // A steady value is a flat line, not amplified noise: the chart spans at least 2 % of the scale of the sensor.
    const double span = std::max({static_cast<double>(hi - lo), std::fabs(static_cast<double>(v->cfg.v20 - v->cfg.v4)) / 50, 1.0});
    const double mid = (static_cast<double>(lo) + static_cast<double>(hi)) / 2;
    int prev = -1;
    for (size_t i = 0; i < p.size(); ++i) {
        const int x = static_cast<int>(Canvas::kWidth - p.size() + i);
        if (!p[i].valid) { prev = -1; continue; }
        const int y = 50 - static_cast<int>(std::lround((static_cast<double>(p[i].value) - mid) / span * 20));
        if (prev < 0) prev = y;
        c.vline(x, std::min(prev, y), std::max(prev, y));
        prev = y;
    }
    for (int x = 0; x < Canvas::kWidth; x += 4) c.pixel(x, 63);
}

void draw_sensors(Canvas& c, const DisplayModel& m) {
    header(c, tr(m, "CZUJNIKI", "SENSORS"), clock_text(m));
    for (size_t i = 0; i < m.sensors.size() && i < 4; ++i) {
        const SensorView& v = m.sensors[i];
        const std::string val = v.reading.has_value ? number(m, v.cfg, v.reading.value) + " " + text_fit(v.cfg.unit_text(), 5) : tr(m, "brak", "none");
        row(c, 14 + static_cast<int>(i) * kSmallLine, v.cfg.name, val);
    }
}

void draw_zones(Canvas& c, const DisplayModel& m) {
    header(c, tr(m, "SEKCJE", "ZONES"), clock_text(m));
    const auto& zones = m.snap->config->zones;
    for (size_t i = 0; i < zones.size() && i < 8; ++i) {
        const int x = static_cast<int>(i % 4) * 32 + 2, y = static_cast<int>(i / 4) * 25 + 15;
        const bool on = m.snap->has_current && m.snap->phase == Phase::Watering && m.snap->current.zone_id == zones[i].id;
        if (on) c.fill(x, y, x + 27, y + 21);
        else if (zones[i].enabled) c.rect(x, y, x + 27, y + 21);  // a switched-off zone has no frame
        const std::string n = std::to_string(zones[i].id);
        c.text(x + (28 - text_width(n, kFontMedium)) / 2, y + 4, n, kFontMedium, !on);
    }
}

void draw_last(Canvas& c, const DisplayModel& m) {
    const LastRun& r = m.last;
    header(c, tr(m, "OSTATNIO", "LAST"), clock_text(m));
    title(c, 14, r.program_id ? program_name(m, r.program_id) : zone_name(m, r.zone_id));
    if (r.start_utc && r.end_utc && m.snap->wall.valid)
        c.text(0, 29, moment(m, r.start_utc, true) + "-" + hhmm(to_local(m.tz, r.end_utc)), kFontSmall);
    const char* why = r.code == "completed" ? tr(m, "zakończone", "completed")
                      : r.code == "rain"    ? tr(m, "przerwał deszcz", "ended by rain")
                      : r.code == "fault"   ? tr(m, "przerwała awaria", "ended by a fault")
                                            : tr(m, "przerwane", "stopped");
    c.text(0, 40, why, kFontSmall);
    const Program* p = r.program_id ? m.snap->config->program(r.program_id) : nullptr;
    if (p) {
        std::set<uint16_t> all;
        for (const ProgramStep& st : p->steps) all.insert(st.zone_id);
        c.text(0, kBottom, tr(m, "sekcje: ", "zones: ") + std::to_string(r.zones_done) + "/" + std::to_string(all.size()), kFontSmall);
    }
}

void draw_inputs(Canvas& c, const DisplayModel& m) {
    header(c, tr(m, "WEJŚCIA", "INPUTS"), clock_text(m));
    int y = 14;
    for (const InputState& i : m.snap->inputs) {
        if (!i.enabled || i.function == InputFunction::None || y > kBottom) continue;
        const char* what = i.function == InputFunction::Rain   ? tr(m, "deszcz", "rain")
                           : i.function == InputFunction::Stop ? "STOP"
                                                               : tr(m, "uzbrojenie", "arming");
        row(c, y, "DI" + std::to_string(i.channel) + " " + what, !i.valid ? "?" : i.active ? tr(m, "AKTYWNE", "ACTIVE") : "-");
        y += kSmallLine;
    }
}

void draw_adjust(Canvas& c, const DisplayModel& m) {
    const Config& cfg = *m.snap->config;
    header(c, tr(m, "KOREKTA", "ADJUSTMENT"), clock_text(m));
    const bool monthly = cfg.adjust_monthly.enabled && m.snap->wall.valid;
    const int month_pct = monthly ? cfg.adjust_monthly.pct[static_cast<size_t>(m.local.month - 1)] : 100;
    c.text(0, 13, std::to_string((cfg.adjust_pct * month_pct + 50) / 100) + "%", kFontHuge);
    row(c, 41, monthly ? tr(m, kMonths[m.local.month - 1]) : tr(m, "miesięczna", "monthly"), monthly ? std::to_string(month_pct) + "%" : tr(m, "wyłączona", "off"));
    row(c, kBottom, tr(m, "globalna", "global"), std::to_string(cfg.adjust_pct) + "%");
}

// Frame on the outermost pixels: a wrong chip type shows as a shifted or cut edge.
void draw_test(Canvas& c, const DisplayModel& m) {
    c.rect(0, 0, 127, 63);
    c.text_center(6, "128 x 64", kFontMedium);
    c.text_center(24, m.snap->config->display.chip == DisplayChip::Sh1106 ? "SH1106" : "SSD1306", kFontMedium);
    c.text_center(41, tr(m, "ramka na brzegach?", "frame at the edges?"), kFontSmall);
    for (int x = 4; x < 124; x += 2) c.vline(x, 56, 60);
}

}  // namespace

const char* to_string(DisplayScreen s) {
    static const char* const kNames[] = {"none", "test", "alarm", "rain", "watering", "queue", "soak", "disarmed", "next", "sensor",
                                         "upcoming", "clock", "info", "sensors", "zones", "last", "inputs", "adjust"};
    const size_t i = static_cast<size_t>(s);
    return i < sizeof kNames / sizeof kNames[0] ? kNames[i] : "?";
}

DisplayScreen idle_screen(DisplayPage p) {
    return static_cast<DisplayScreen>(static_cast<uint8_t>(DisplayScreen::Next) + static_cast<uint8_t>(p));
}

std::vector<const Alarm*> display_alarms(const StatusSnapshot& s) {
    std::vector<const Alarm*> v;
    for (const Severity want : {Severity::Critical, Severity::Warning})
        for (const Alarm& a : s.alarms)
            if (a.severity == want && !a.acked && (a.active || a.severity == Severity::Critical)) v.push_back(&a);
    return v;
}

const SensorView* trend_sensor(const DisplayCfg& c, const std::vector<SensorView>& views) {
    for (const SensorView& v : views)
        if (v.cfg.id == c.sensor) return &v;
    return views.empty() ? nullptr : &views.front();
}

bool screen_available(DisplayScreen s, const DisplayModel& m) {
    switch (s) {
        case DisplayScreen::Sensor:
        case DisplayScreen::Sensors: return !m.sensors.empty();
        case DisplayScreen::Upcoming: return starts(m).size() > 1;  // a single one is on the "next" screen
        case DisplayScreen::Clock: return m.snap->wall.valid;
        case DisplayScreen::Zones: return !m.snap->config->zones.empty();
        case DisplayScreen::Last: return m.last.valid;
        case DisplayScreen::Inputs:
            return std::any_of(m.snap->inputs.begin(), m.snap->inputs.end(), [](const InputState& i) { return i.enabled && i.function != InputFunction::None; });
        default: return true;
    }
}

void draw_screen(Canvas& c, DisplayScreen s, const DisplayModel& m) {
    c.clear();
    if (!m.snap || !m.snap->config) return;
    switch (s) {
        case DisplayScreen::None: break;
        case DisplayScreen::Test: draw_test(c, m); break;
        case DisplayScreen::Alarm: draw_alarm(c, m); break;
        case DisplayScreen::Rain: draw_rain(c, m); break;
        case DisplayScreen::Watering: draw_watering(c, m); break;
        case DisplayScreen::Queue: draw_queue(c, m); break;
        case DisplayScreen::Soak: draw_soak(c, m); break;
        case DisplayScreen::Disarmed: draw_disarmed(c, m); break;
        case DisplayScreen::Next: draw_next(c, m); break;
        case DisplayScreen::Sensor: draw_sensor(c, m); break;
        case DisplayScreen::Upcoming: draw_upcoming(c, m); break;
        case DisplayScreen::Clock: draw_clock(c, m); break;
        case DisplayScreen::Info: draw_info(c, m); break;
        case DisplayScreen::Sensors: draw_sensors(c, m); break;
        case DisplayScreen::Zones: draw_zones(c, m); break;
        case DisplayScreen::Last: draw_last(c, m); break;
        case DisplayScreen::Inputs: draw_inputs(c, m); break;
        case DisplayScreen::Adjust: draw_adjust(c, m); break;
    }
}

}  // namespace gc
