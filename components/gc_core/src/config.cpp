#include "gc/config.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>
#include <utility>

#include "sensor_config.hpp"

namespace gc {

bool network_uses_ethernet(const NetworkCfg& n) { return n.mode != "wifi"; }
bool network_uses_wifi(const NetworkCfg& n) { return n.mode == "wifi" || n.mode == "both"; }


const char* to_string(ZoneType t) {
    switch (t) {
        case ZoneType::Sprinkler: return "sprinkler";
        case ZoneType::Drip: return "drip";
        case ZoneType::Other: return "other";
    }
    return "other";
}

const char* to_string(InputFunction f) {
    switch (f) {
        case InputFunction::None: return "none";
        case InputFunction::Rain: return "rain";
        case InputFunction::Stop: return "stop";
        case InputFunction::Arm: return "arm";
    }
    return "none";
}

const char* to_string(DayRule r) {
    switch (r) {
        case DayRule::Weekdays: return "weekdays";
        case DayRule::Interval: return "interval";
        case DayRule::Odd: return "odd";
        case DayRule::Even: return "even";
    }
    return "weekdays";
}

const char* to_string(Rs485Parity p) {
    switch (p) {
        case Rs485Parity::None: return "none";
        case Rs485Parity::Even: return "even";
        case Rs485Parity::Odd: return "odd";
    }
    return "none";
}

const char* to_string(Rs485ModuleType) { return "analog8"; }

const char* to_string(DisplayChip c) { return c == DisplayChip::Sh1106 ? "sh1106" : "ssd1306"; }

const char* to_string(DisplayWatering w) {
    switch (w) {
        case DisplayWatering::Time: return "time";
        case DisplayWatering::Queue: return "queue";
        case DisplayWatering::Alternate: return "alternate";
    }
    return "?";
}

const char* to_string(DisplayPage p) {
    static const char* const kNames[kDisplayPages] = {"next",    "sensor", "upcoming", "clock",  "info",
                                                      "sensors", "zones",  "last",     "inputs", "adjust"};
    const size_t i = static_cast<size_t>(p);
    return i < kDisplayPages ? kNames[i] : "?";
}

// Pages the client did not list follow the listed ones, switched off, so the array always holds every page once.
static void parse_display_pages(const cJSON* list, DisplayCfg& d, Errors& errs) {
    if (!list) return;
    if (!cJSON_IsArray(list)) { errs.push_back({"display.pages", "type"}); return; }
    if (cJSON_GetArraySize(list) > static_cast<int>(kDisplayPages)) { errs.push_back({"display.pages", "too_many"}); return; }
    std::array<DisplayPageCfg, kDisplayPages> out;
    bool seen[kDisplayPages] = {};
    size_t n = 0, i = 0;
    const cJSON* item;
    cJSON_ArrayForEach(item, list) {
        const std::string p = "display.pages[" + std::to_string(i++) + "]";
        if (!cJSON_IsObject(item)) { errs.push_back({p, "type"}); continue; }
        std::string name;
        DisplayPageCfg pc;
        jget_bool(item, "enabled", pc.enabled, errs, p, true);
        if (!jget_str(item, "page", 16, name, errs, p, true)) continue;
        size_t k = 0;
        while (k < kDisplayPages && name != to_string(static_cast<DisplayPage>(k))) ++k;
        if (k == kDisplayPages) { errs.push_back({p + ".page", "unsupported"}); continue; }
        if (seen[k]) { errs.push_back({p + ".page", "duplicate"}); continue; }
        seen[k] = true;
        pc.page = static_cast<DisplayPage>(k);
        out[n++] = pc;
    }
    for (size_t k = 0; k < kDisplayPages; ++k) {
        if (!seen[k] && n < kDisplayPages) out[n++] = {static_cast<DisplayPage>(k), false};
    }
    d.pages = out;
}

bool rs485_baud_supported(uint32_t baud) {
    for (uint32_t b : {4800u, 9600u, 19200u, 38400u, 57600u, 115200u})
        if (b == baud) return true;
    return false;
}

const Zone* Config::zone(uint16_t id) const {
    for (const auto& z : zones)
        if (z.id == id) return &z;
    return nullptr;
}

const Program* Config::program(uint16_t id) const {
    for (const auto& p : programs)
        if (p.id == id) return &p;
    return nullptr;
}

bool Inventory::has_output(const OutputRef& r) const {
    for (const auto& d : outputs)
        if (d.id == r.driver) return r.channel >= 1 && r.channel <= d.channels;
    return false;
}

uint32_t adjust_ppm(const Config& c, const Zone& z, int month) {
    const auto pct = [](int32_t v) { return static_cast<uint32_t>(std::clamp<int32_t>(v, 0, kMaxAdjustPct)); };
    const bool monthly = c.adjust_monthly.enabled && month >= 1 && month <= 12;
    return pct(c.adjust_pct) * pct(z.adjust_pct) *
           (monthly ? pct(c.adjust_monthly.pct[static_cast<size_t>(month - 1)]) : 100u);
}

int highest_adjust_month(const Config& c) {
    if (!c.adjust_monthly.enabled) return 0;
    const auto& t = c.adjust_monthly.pct;
    return static_cast<int>(std::max_element(t.begin(), t.end()) - t.begin()) + 1;
}

uint32_t adjusted_step_seconds(const Config& c, const Zone& z, uint32_t duration_s, int month) {
    const uint64_t d = (static_cast<uint64_t>(duration_s) * adjust_ppm(c, z, month) + 500000) / 1000000;
    return static_cast<uint32_t>(d > z.max_s ? z.max_s : d);
}

uint32_t step_cycles(const Zone& z, uint32_t duration_s) {
    if (z.cycle_s == 0 || duration_s <= z.cycle_s) return 1;
    return (duration_s + z.cycle_s - 1) / z.cycle_s;
}

uint32_t cycle_seconds(uint32_t duration_s, uint32_t n, uint32_t k) {
    if (n <= 1) return duration_s;
    return duration_s / n + (k <= duration_s % n ? 1 : 0);
}

size_t program_run_items(const Config& c, const Program& p) {
    const int month = highest_adjust_month(c);
    size_t n = 0;
    for (const auto& st : p.steps) {
        const Zone* z = c.zone(st.zone_id);
        if (!z || !z->enabled) continue;
        uint32_t d = adjusted_step_seconds(c, *z, st.duration_s, month);
        if (d >= 1) n += step_cycles(*z, d);
    }
    return n;
}

uint64_t program_run_seconds(const Config& c, const Program& p) {
    const int month = highest_adjust_month(c);
    uint64_t total = 0;
    size_t n = 0;
    for (const auto& st : p.steps) {
        const Zone* z = c.zone(st.zone_id);
        if (!z || !z->enabled) continue;
        uint32_t d = adjusted_step_seconds(c, *z, st.duration_s, month);
        if (d < 1) continue;
        total += d;
        n += step_cycles(*z, d);
    }
    if (n > 1) total += static_cast<uint64_t>(n - 1) * c.limits.gap_s;
    if (n && c.master.enabled) total += static_cast<uint64_t>(c.master.lead_s) + c.master.lag_s;
    return total;
}

Config default_config(const Inventory& inv) {
    Config c;
    for (uint8_t i = 1; i <= inv.inputs && i <= kMaxInputs; ++i) {
        InputCfg in;
        in.channel = i;
        in.name = "DI" + std::to_string(i);
        in.enabled = true;
        c.inputs.push_back(in);
    }
    return c;
}

std::vector<InputCfg> switch_inputs(const Config& c) {
    std::vector<InputCfg> out = c.inputs;
    for (InputCfg& i : out)
        if (c.flow.enabled && i.channel == c.flow.input) i.enabled = false;
    return out;
}

std::string weekdays_to_string(uint8_t mask) {
    std::string s;
    for (int i = 0; i < 7; ++i) s.push_back((mask >> i) & 1 ? '1' : '0');
    return s;
}

namespace {

std::string idx(const std::string& base, size_t i) { return base + "[" + std::to_string(i) + "]"; }

bool parse_output_ref(const cJSON* parent, const char* key, OutputRef& out, Errors& errs, const std::string& path,
                      bool required) {
    const cJSON* o = cJSON_GetObjectItemCaseSensitive(parent, key);
    std::string p = path + "." + key;
    if (!o || cJSON_IsNull(o)) {
        if (required) errs.push_back({p, "required"});
        out = OutputRef{};
        return !required;
    }
    if (!cJSON_IsObject(o)) {
        errs.push_back({p, "type"});
        return false;
    }
    std::string drv;
    int64_t ch = 0;
    bool ok = jget_str(o, "driver", 16, drv, errs, p, true, false);
    ok = jget_int(o, "channel", 1, kMaxOutputs, ch, errs, p, true) && ok;
    if (ok) {
        out.driver = drv;
        out.channel = static_cast<uint8_t>(ch);
    }
    return ok;
}

bool parse_hhmm(const std::string& s, uint16_t& minutes) {
    if (s.size() != 5 || s[2] != ':') return false;
    for (int i : {0, 1, 3, 4})
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    int h = (s[0] - '0') * 10 + (s[1] - '0');
    int m = (s[3] - '0') * 10 + (s[4] - '0');
    if (h > 23 || m > 59) return false;
    minutes = static_cast<uint16_t>(h * 60 + m);
    return true;
}

std::string hhmm(uint16_t minutes) {
    char buf[8];
    std::snprintf(buf, sizeof buf, "%02u:%02u", static_cast<unsigned>(minutes / 60), static_cast<unsigned>(minutes % 60));
    return buf;
}

// "MM-DD" at s[at]; 29 February is accepted (in other years the season then starts or ends at the month change).
bool parse_month_day(const std::string& s, size_t at, uint16_t& md) {
    static constexpr int kDays[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (s.size() != at + 5 || s[at + 2] != '-') return false;
    for (size_t i : {at, at + 1, at + 3, at + 4})
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    const int m = (s[at] - '0') * 10 + (s[at + 1] - '0');
    const int d = (s[at + 3] - '0') * 10 + (s[at + 4] - '0');
    if (m < 1 || m > 12 || d < 1 || d > kDays[m - 1]) return false;
    md = static_cast<uint16_t>(m * 100 + d);
    return true;
}

std::string month_day(uint16_t md) {
    if (md == 0) return "";
    char buf[8];
    std::snprintf(buf, sizeof buf, "%02u-%02u", static_cast<unsigned>(md / 100 % 100), static_cast<unsigned>(md % 100));
    return buf;
}

// "20YY-MM-DD" as days since epoch (never 0, which means "not set").
bool parse_date(const std::string& s, int32_t& day) {
    uint16_t md = 0;
    if (s.size() != 10 || s[0] != '2' || s[1] != '0' || s[4] != '-' || !parse_month_day(s, 5, md)) return false;
    if (!std::isdigit(static_cast<unsigned char>(s[2])) || !std::isdigit(static_cast<unsigned char>(s[3]))) return false;
    const int year = 2000 + (s[2] - '0') * 10 + (s[3] - '0');
    const int64_t n = days_from_civil(year, md / 100, md % 100);
    int y = 0, m = 0, d = 0;
    civil_from_days(n, y, m, d);
    if (m != md / 100) return false;  // 29 February in a common year
    day = static_cast<int32_t>(n);
    return true;
}

std::string date_string(int32_t day) {
    if (day == 0) return "";
    int y = 0, m = 0, d = 0;
    civil_from_days(day, y, m, d);
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", y, m, d);
    return buf;
}

const cJSON* section(const cJSON* root, const char* key, Errors& errs) {
    const cJSON* s = cJSON_GetObjectItemCaseSensitive(root, key);
    if (s && !cJSON_IsObject(s)) {
        errs.push_back({key, "type"});
        return nullptr;
    }
    return s;
}

bool valid_hostname(const std::string& h) {
    if (h.empty() || h.size() > 32) return false;
    if (h.front() == '-' || h.back() == '-') return false;
    for (char c : h)
        if (!(std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '-'))
            return false;
    return true;
}

bool valid_ipv4(const std::string& s) {
    int parts = 0;
    size_t i = 0;
    while (i <= s.size()) {
        size_t j = s.find('.', i);
        if (j == std::string::npos) j = s.size();
        std::string p = s.substr(i, j - i);
        if (p.empty() || p.size() > 3) return false;
        for (char c : p)
            if (!std::isdigit(static_cast<unsigned char>(c))) return false;
        if (p.size() > 1 && p[0] == '0') return false;
        if (std::stoi(p) > 255) return false;
        ++parts;
        i = j + 1;
        if (j == s.size()) break;
    }
    return parts == 4;
}

bool valid_topic_segment_path(const std::string& t) {
    if (t.empty() || t.size() > 64) return false;
    if (t.front() == '/' || t.back() == '/') return false;
    for (char c : t) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '/')) return false;
    }
    return t.find("//") == std::string::npos;
}

bool valid_mqtt_host(const std::string& h) {
    if (h.empty() || h.size() > 64) return false;
    for (char c : h)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == ':')) return false;
    return true;
}

}  // namespace

bool config_from_json(const cJSON* root, Config& out, Errors& errs) {
    size_t before = errs.size();
    if (!cJSON_IsObject(root)) {
        errs.push_back({"", "type"});
        return false;
    }
    Config c;
    int64_t v = 0;
    bool b = false;
    std::string s;

    if (jget_int(root, "schema_version", 1, 1000, v, errs, "", true)) {
        if (v != kSchemaVersion) errs.push_back({"schema_version", "unsupported"});
        c.schema_version = static_cast<uint32_t>(v);
    }
    if (jget_int(root, "revision", 0, 0x7FFFFFFF, v, errs, "", false)) c.revision = static_cast<uint32_t>(v);
    jget_str(root, "device_name", kMaxNameLen, c.device_name, errs, "", false, false);
    if (jget_str(root, "language", 5, s, errs, "", false)) {
        if (s != "pl" && s != "en") errs.push_back({"language", "unsupported"});
        else c.language = s;
    }
    if (jget_int(root, "adjust_pct", 0, kMaxAdjustPct, v, errs, "", false)) c.adjust_pct = static_cast<int32_t>(v);
    if (const cJSON* am = section(root, "adjust_monthly", errs)) {
        jget_bool(am, "enabled", c.adjust_monthly.enabled, errs, "adjust_monthly", false);
        const cJSON* t = cJSON_GetObjectItemCaseSensitive(am, "pct");
        if (t && !cJSON_IsArray(t)) errs.push_back({"adjust_monthly.pct", "type"});
        else if (t && cJSON_GetArraySize(t) != 12) errs.push_back({"adjust_monthly.pct", "length"});
        else if (t) {
            size_t i = 0;
            const cJSON* e;
            cJSON_ArrayForEach(e, t) {
                if (!cJSON_IsNumber(e) || e->valuedouble < 0 || e->valuedouble > kMaxAdjustPct ||
                    e->valuedouble != static_cast<int>(e->valuedouble))
                    errs.push_back({idx("adjust_monthly.pct", i), "range"});
                else c.adjust_monthly.pct[i] = static_cast<uint8_t>(e->valuedouble);
                ++i;
            }
        }
    }

    if (const cJSON* t = section(root, "time", errs)) {
        jget_str(t, "tz_name", 48, c.time.tz_name, errs, "time", false);
        jget_str(t, "tz_posix", 64, c.time.tz_posix, errs, "time", false, false);
        jget_bool(t, "sntp_enabled", c.time.sntp_enabled, errs, "time", false);
        jget_str(t, "sntp_server", 64, c.time.sntp_server, errs, "time", false);
    }
    if (const cJSON* n = section(root, "network", errs)) {
        jget_str(n, "hostname", 32, c.network.hostname, errs, "network", false, false);
        jget_bool(n, "dhcp", c.network.dhcp, errs, "network", false);
        jget_str(n, "ip", 15, c.network.ip, errs, "network", false);
        jget_str(n, "netmask", 15, c.network.netmask, errs, "network", false);
        jget_str(n, "gateway", 15, c.network.gateway, errs, "network", false);
        jget_str(n, "dns", 15, c.network.dns, errs, "network", false);
        jget_str(n, "mode", 8, c.network.mode, errs, "network", false, false);
        jget_str(n, "wifi_ssid", 32, c.network.wifi_ssid, errs, "network", false);
    }
    if (const cJSON* m = section(root, "mqtt", errs)) {
        jget_bool(m, "enabled", c.mqtt.enabled, errs, "mqtt", false);
        jget_str(m, "host", 64, c.mqtt.host, errs, "mqtt", false);
        if (jget_int(m, "port", 1, 65535, v, errs, "mqtt", false)) c.mqtt.port = static_cast<uint16_t>(v);
        jget_str(m, "username", 64, c.mqtt.username, errs, "mqtt", false);
        jget_str(m, "client_id", 64, c.mqtt.client_id, errs, "mqtt", false);
        jget_str(m, "base_topic", 64, c.mqtt.base_topic, errs, "mqtt", false, false);
        jget_bool(m, "discovery", c.mqtt.discovery, errs, "mqtt", false);
        jget_str(m, "discovery_prefix", 64, c.mqtt.discovery_prefix, errs, "mqtt", false, false);
        jget_bool(m, "allow_arm", c.mqtt.allow_arm, errs, "mqtt", false);
    }
    if (const cJSON* l = section(root, "limits", errs)) {
        if (jget_int(l, "zone_max_s", 60, kHardZoneMaxS, v, errs, "limits", false)) c.limits.zone_max_s = uint32_t(v);
        if (jget_int(l, "cycle_max_s", 60, kHardCycleMaxS, v, errs, "limits", false)) c.limits.cycle_max_s = uint32_t(v);
        if (jget_int(l, "gap_s", 0, kHardGapMaxS, v, errs, "limits", false)) c.limits.gap_s = uint32_t(v);
        if (jget_int(l, "service_max_s", 5, kHardServiceMaxS, v, errs, "limits", false))
            c.limits.service_max_s = uint32_t(v);
    }
    if (const cJSON* pl = section(root, "power_loss", errs)) {
        jget_bool(pl, "rearm", c.power_loss.rearm, errs, "power_loss", false);
        jget_bool(pl, "resume", c.power_loss.resume, errs, "power_loss", false);
        if (jget_int(pl, "resume_window_min", kMinResumeWindowMin, kHardResumeWindowMaxMin, v, errs, "power_loss",
                     false))
            c.power_loss.resume_window_min = uint16_t(v);
    }
    if (const cJSON* mv = section(root, "master", errs)) {
        jget_bool(mv, "enabled", c.master.enabled, errs, "master", false);
        parse_output_ref(mv, "output", c.master.output, errs, "master", c.master.enabled);
        if (jget_int(mv, "lead_s", 0, kHardMasterDelayMaxS, v, errs, "master", false)) c.master.lead_s = uint32_t(v);
        if (jget_int(mv, "lag_s", 0, kHardMasterDelayMaxS, v, errs, "master", false)) c.master.lag_s = uint32_t(v);
    }

    if (const cJSON* sg = section(root, "signals", errs)) {
        SignalsCfg& S = c.signals;
        jget_bool(sg, "led_enabled", S.led_enabled, errs, "signals", false);
        if (jget_int(sg, "led_brightness_pct", 1, 100, v, errs, "signals", false)) S.led_brightness_pct = uint8_t(v);
        if (jget_int(sg, "led_night_pct", 0, 100, v, errs, "signals", false)) S.led_night_pct = uint8_t(v);
        jget_bool(sg, "led_breathe", S.led_breathe, errs, "signals", false);
        jget_bool(sg, "buzzer_enabled", S.buzzer_enabled, errs, "signals", false);
        jget_bool(sg, "beep_stop", S.beep_stop, errs, "signals", false);
        jget_bool(sg, "beep_arm", S.beep_arm, errs, "signals", false);
        jget_bool(sg, "beep_fault", S.beep_fault, errs, "signals", false);
        jget_bool(sg, "beep_watering", S.beep_watering, errs, "signals", false);
        jget_bool(sg, "quiet_enabled", S.quiet_enabled, errs, "signals", false);
        if (jget_str(sg, "quiet_start", 5, s, errs, "signals", false) && !parse_hhmm(s, S.quiet_start_min))
            errs.push_back({"signals.quiet_start", "format"});
        if (jget_str(sg, "quiet_end", 5, s, errs, "signals", false) && !parse_hhmm(s, S.quiet_end_min))
            errs.push_back({"signals.quiet_end", "format"});
    }

    if (const cJSON* rn = section(root, "rain", errs)) {
        jget_bool(rn, "interrupt", c.rain.interrupt, errs, "rain", false);
        if (jget_int(rn, "delay_s", kMinRainDelayS, kMaxRainDelayS, v, errs, "rain", false)) c.rain.delay_s = uint16_t(v);
    }
    if (const cJSON* rs = section(root, "rs485", errs)) {
        Rs485Cfg& R = c.rs485;
        jget_bool(rs, "enabled", R.enabled, errs, "rs485", false);
        if (jget_int(rs, "baud", 1, 1000000, v, errs, "rs485", false)) R.baud = uint32_t(v);
        if (jget_str(rs, "parity", 8, s, errs, "rs485", false)) {
            if (s == "none") R.parity = Rs485Parity::None;
            else if (s == "even") R.parity = Rs485Parity::Even;
            else if (s == "odd") R.parity = Rs485Parity::Odd;
            else errs.push_back({"rs485.parity", "unsupported"});
        }
        const cJSON* mods = cJSON_GetObjectItemCaseSensitive(rs, "modules");
        if (mods && !cJSON_IsArray(mods)) errs.push_back({"rs485.modules", "type"});
        else if (mods && cJSON_GetArraySize(mods) > kMaxRs485Modules) errs.push_back({"rs485.modules", "too_many"});
        else if (mods) {
            size_t i = 0;
            const cJSON* mj;
            cJSON_ArrayForEach(mj, mods) {
                std::string p = idx("rs485.modules", i++);
                if (!cJSON_IsObject(mj)) { errs.push_back({p, "type"}); continue; }
                Rs485ModuleCfg mod;
                if (jget_int(mj, "address", 1, kMaxRs485Address, v, errs, p, true)) mod.address = uint8_t(v);
                jget_str(mj, "name", kMaxNameLen, mod.name, errs, p, true, false);
                if (jget_str(mj, "type", 16, s, errs, p, true) && s != to_string(Rs485ModuleType::Analog8))
                    errs.push_back({p + ".type", "unsupported"});
                jget_bool(mj, "enabled", mod.enabled, errs, p, false);
                R.modules.push_back(std::move(mod));
            }
        }
    }

    if (const cJSON* fl = section(root, "flow", errs)) {
        FlowCfg& L = c.flow;
        double d = 0;
        jget_bool(fl, "enabled", L.enabled, errs, "flow", false);
        if (jget_int(fl, "input", 0, kMaxInputs, v, errs, "flow", false)) L.input = uint8_t(v);
        // Three decimals are far below the accuracy of any calibration and keep the stored form short.
        if (jget_num(fl, "pulses_per_litre", kMinPulsesPerLitre, kMaxPulsesPerLitre, d, errs, "flow", false))
            L.pulses_per_litre = std::round(d * 1000) / 1000;
        if (jget_num(fl, "offset_hz", -kMaxFlowOffsetHz, kMaxFlowOffsetHz, d, errs, "flow", false))
            L.offset_hz = std::round(d * 1000) / 1000;
    }

    if (const cJSON* dj = section(root, "display", errs)) {
        DisplayCfg& D = c.display;
        jget_bool(dj, "enabled", D.enabled, errs, "display", false);
        if (jget_str(dj, "chip", 16, s, errs, "display", false)) {
            if (s == "sh1106") D.chip = DisplayChip::Sh1106;
            else if (s == "ssd1306") D.chip = DisplayChip::Ssd1306;
            else errs.push_back({"display.chip", "unsupported"});
        }
        if (jget_int(dj, "address", 0, 127, v, errs, "display", false)) D.address = uint8_t(v);
        jget_bool(dj, "rotate", D.rotate, errs, "display", false);
        if (jget_int(dj, "brightness_pct", 1, 100, v, errs, "display", false)) D.brightness_pct = uint8_t(v);
        if (jget_int(dj, "night_pct", 0, 100, v, errs, "display", false)) D.night_pct = uint8_t(v);
        jget_bool(dj, "night_dim", D.night_dim, errs, "display", false);
        if (jget_int(dj, "page_s", 3, 60, v, errs, "display", false)) D.page_s = uint8_t(v);
        if (jget_int(dj, "off_min", 0, 240, v, errs, "display", false)) D.off_min = uint8_t(v);
        if (jget_str(dj, "watering", 16, s, errs, "display", false)) {
            if (s == "time") D.watering = DisplayWatering::Time;
            else if (s == "queue") D.watering = DisplayWatering::Queue;
            else if (s == "alternate") D.watering = DisplayWatering::Alternate;
            else errs.push_back({"display.watering", "unsupported"});
        }
        jget_bool(dj, "soak", D.soak, errs, "display", false);
        jget_bool(dj, "rain", D.rain, errs, "display", false);
        jget_bool(dj, "disarmed", D.disarmed, errs, "display", false);
        if (jget_int(dj, "sensor", 0, kMaxId, v, errs, "display", false)) D.sensor = uint16_t(v);
        parse_display_pages(cJSON_GetObjectItemCaseSensitive(dj, "pages"), D, errs);
    }

    parse_sensors(root, c, errs);

    const cJSON* zones = cJSON_GetObjectItemCaseSensitive(root, "zones");
    if (zones && !cJSON_IsArray(zones)) errs.push_back({"zones", "type"});
    else if (zones) {
        if (cJSON_GetArraySize(zones) > kMaxZones) errs.push_back({"zones", "too_many"});
        size_t i = 0;
        const cJSON* zj;
        cJSON_ArrayForEach(zj, zones) {
            std::string p = idx("zones", i++);
            if (i > static_cast<size_t>(kMaxZones)) break;
            if (!cJSON_IsObject(zj)) { errs.push_back({p, "type"}); continue; }
            Zone z;
            if (jget_int(zj, "id", 1, kMaxId, v, errs, p, true)) z.id = uint16_t(v);
            jget_str(zj, "name", kMaxNameLen, z.name, errs, p, true, false);
            jget_str(zj, "description", kMaxDescLen, z.description, errs, p, false);
            if (jget_str(zj, "type", 16, s, errs, p, false)) {
                if (s == "sprinkler") z.type = ZoneType::Sprinkler;
                else if (s == "drip") z.type = ZoneType::Drip;
                else if (s == "other") z.type = ZoneType::Other;
                else errs.push_back({p + ".type", "unsupported"});
            }
            parse_output_ref(zj, "output", z.output, errs, p, true);
            jget_bool(zj, "enabled", z.enabled, errs, p, false);
            if (jget_int(zj, "default_s", 1, kHardZoneMaxS, v, errs, p, false)) z.default_s = uint32_t(v);
            if (jget_int(zj, "max_s", 1, kHardZoneMaxS, v, errs, p, false)) z.max_s = uint32_t(v);
            if (jget_int(zj, "cycle_s", 0, kHardZoneMaxS, v, errs, p, false)) z.cycle_s = uint32_t(v);
            if (jget_int(zj, "soak_s", 0, kHardSoakMaxS, v, errs, p, false)) z.soak_s = uint32_t(v);
            if (jget_int(zj, "adjust_pct", 0, kMaxAdjustPct, v, errs, p, false)) z.adjust_pct = int32_t(v);
            c.zones.push_back(z);
        }
    }

    const cJSON* progs = cJSON_GetObjectItemCaseSensitive(root, "programs");
    if (progs && !cJSON_IsArray(progs)) errs.push_back({"programs", "type"});
    else if (progs) {
        if (cJSON_GetArraySize(progs) > kMaxPrograms) errs.push_back({"programs", "too_many"});
        size_t i = 0;
        const cJSON* pj;
        cJSON_ArrayForEach(pj, progs) {
            std::string p = idx("programs", i++);
            if (i > static_cast<size_t>(kMaxPrograms)) break;
            if (!cJSON_IsObject(pj)) { errs.push_back({p, "type"}); continue; }
            Program pr;
            if (jget_int(pj, "id", 1, kMaxId, v, errs, p, true)) pr.id = uint16_t(v);
            jget_str(pj, "name", kMaxNameLen, pr.name, errs, p, true, false);
            jget_bool(pj, "enabled", pr.enabled, errs, p, false);
            jget_bool(pj, "interleave", pr.interleave, errs, p, false);
            const cJSON* steps = cJSON_GetObjectItemCaseSensitive(pj, "steps");
            if (!steps || !cJSON_IsArray(steps)) errs.push_back({p + ".steps", steps ? "type" : "required"});
            else {
                if (cJSON_GetArraySize(steps) > kMaxStepsPerProgram) errs.push_back({p + ".steps", "too_many"});
                size_t k = 0;
                const cJSON* sj;
                cJSON_ArrayForEach(sj, steps) {
                    std::string sp = idx(p + ".steps", k++);
                    if (k > static_cast<size_t>(kMaxStepsPerProgram)) break;
                    if (!cJSON_IsObject(sj)) { errs.push_back({sp, "type"}); continue; }
                    ProgramStep st;
                    if (jget_int(sj, "zone_id", 1, kMaxId, v, errs, sp, true)) st.zone_id = uint16_t(v);
                    if (jget_int(sj, "duration_s", 1, kHardZoneMaxS, v, errs, sp, true)) st.duration_s = uint32_t(v);
                    pr.steps.push_back(st);
                }
            }
            const cJSON* wd = cJSON_GetObjectItemCaseSensitive(pj, "weekdays");
            if (wd && !cJSON_IsArray(wd)) errs.push_back({p + ".weekdays", "type"});
            else if (wd) {
                const cJSON* d;
                cJSON_ArrayForEach(d, wd) {
                    if (!cJSON_IsNumber(d) || d->valuedouble < 1 || d->valuedouble > 7 ||
                        d->valuedouble != static_cast<int>(d->valuedouble)) {
                        errs.push_back({p + ".weekdays", "range"});
                        break;
                    }
                    pr.weekdays |= uint8_t(1u << (static_cast<int>(d->valuedouble) - 1));
                }
            }
            if (jget_str(pj, "day_rule", 16, s, errs, p, false)) {
                if (s == "weekdays") pr.day_rule = DayRule::Weekdays;
                else if (s == "interval") pr.day_rule = DayRule::Interval;
                else if (s == "odd") pr.day_rule = DayRule::Odd;
                else if (s == "even") pr.day_rule = DayRule::Even;
                else errs.push_back({p + ".day_rule", "unsupported"});
            }
            if (jget_int(pj, "interval_days", kMinIntervalDays, kMaxIntervalDays, v, errs, p, false))
                pr.interval_days = uint8_t(v);
            if (jget_str(pj, "interval_start", 10, s, errs, p, false) && !s.empty() && !parse_date(s, pr.interval_start))
                errs.push_back({p + ".interval_start", "format"});
            if (jget_str(pj, "season_from", 5, s, errs, p, false) && !s.empty() && !parse_month_day(s, 0, pr.season_from))
                errs.push_back({p + ".season_from", "format"});
            if (jget_str(pj, "season_to", 5, s, errs, p, false) && !s.empty() && !parse_month_day(s, 0, pr.season_to))
                errs.push_back({p + ".season_to", "format"});
            const cJSON* st = cJSON_GetObjectItemCaseSensitive(pj, "start_times");
            if (st && !cJSON_IsArray(st)) errs.push_back({p + ".start_times", "type"});
            else if (st) {
                if (cJSON_GetArraySize(st) > kMaxStartTimes) errs.push_back({p + ".start_times", "too_many"});
                const cJSON* t;
                cJSON_ArrayForEach(t, st) {
                    uint16_t mins = 0;
                    if (!cJSON_IsString(t) || !parse_hhmm(t->valuestring, mins)) {
                        errs.push_back({p + ".start_times", "format"});
                        break;
                    }
                    if (std::find(pr.start_minutes.begin(), pr.start_minutes.end(), mins) != pr.start_minutes.end()) {
                        errs.push_back({p + ".start_times", "duplicate"});
                        break;
                    }
                    pr.start_minutes.push_back(mins);
                    if (pr.start_minutes.size() > static_cast<size_t>(kMaxStartTimes)) break;
                }
                std::sort(pr.start_minutes.begin(), pr.start_minutes.end());
            }
            c.programs.push_back(pr);
        }
    }

    const cJSON* inputs = cJSON_GetObjectItemCaseSensitive(root, "inputs");
    if (inputs && !cJSON_IsArray(inputs)) errs.push_back({"inputs", "type"});
    else if (inputs) {
        size_t i = 0;
        const cJSON* ij;
        cJSON_ArrayForEach(ij, inputs) {
            std::string p = idx("inputs", i++);
            if (i > static_cast<size_t>(kMaxInputs)) { errs.push_back({"inputs", "too_many"}); break; }
            if (!cJSON_IsObject(ij)) { errs.push_back({p, "type"}); continue; }
            InputCfg in;
            if (jget_int(ij, "channel", 1, kMaxInputs, v, errs, p, true)) in.channel = uint8_t(v);
            jget_str(ij, "name", kMaxNameLen, in.name, errs, p, false);
            jget_bool(ij, "enabled", in.enabled, errs, p, false);
            jget_bool(ij, "invert", in.invert, errs, p, false);
            if (jget_int(ij, "debounce_ms", 0, 10000, v, errs, p, false)) in.debounce_ms = uint16_t(v);
            if (jget_str(ij, "function", 16, s, errs, p, false)) {
                if (s == "none") in.function = InputFunction::None;
                else if (s == "rain") in.function = InputFunction::Rain;
                else if (s == "stop") in.function = InputFunction::Stop;
                else if (s == "arm") in.function = InputFunction::Arm;
                else errs.push_back({p + ".function", "unsupported"});
            }
            c.inputs.push_back(in);
        }
    }
    (void)b;
    if (errs.size() != before) return false;
    out = c;
    return true;
}

bool config_from_text(const std::string& text, Config& out, Errors& errs) {
    if (text.size() > static_cast<size_t>(kMaxConfigJson)) {
        errs.push_back({"", "too_large"});
        return false;
    }
    Json j = Json::parse(text);
    if (!j) {
        errs.push_back({"", "json"});
        return false;
    }
    return config_from_json(j.get(), out, errs);
}

bool validate_config(const Config& c, const Inventory& inv, Errors& errs) {
    size_t before = errs.size();
    if (c.schema_version != kSchemaVersion) errs.push_back({"schema_version", "unsupported"});
    if (c.device_name.empty() || c.device_name.size() > static_cast<size_t>(kMaxNameLen))
        errs.push_back({"device_name", "length"});
    if (c.adjust_pct < 0 || c.adjust_pct > kMaxAdjustPct) errs.push_back({"adjust_pct", "range"});
    for (size_t i = 0; i < c.adjust_monthly.pct.size(); ++i)
        if (c.adjust_monthly.pct[i] > kMaxAdjustPct) errs.push_back({idx("adjust_monthly.pct", i), "range"});

    PosixTz tz;
    if (!parse_posix_tz(c.time.tz_posix, tz)) errs.push_back({"time.tz_posix", "format"});
    if (c.time.sntp_enabled && !valid_mqtt_host(c.time.sntp_server)) errs.push_back({"time.sntp_server", "format"});

    if (!valid_hostname(c.network.hostname)) errs.push_back({"network.hostname", "format"});
    if (!c.network.dhcp) {
        if (!valid_ipv4(c.network.ip)) errs.push_back({"network.ip", "format"});
        if (!valid_ipv4(c.network.netmask)) errs.push_back({"network.netmask", "format"});
        if (!c.network.gateway.empty() && !valid_ipv4(c.network.gateway)) errs.push_back({"network.gateway", "format"});
        if (!c.network.dns.empty() && !valid_ipv4(c.network.dns)) errs.push_back({"network.dns", "format"});
    }
    if (c.network.mode != "ethernet" && c.network.mode != "wifi" && c.network.mode != "both")
        errs.push_back({"network.mode", "unsupported"});
    if (has_control_chars(c.network.wifi_ssid) || !utf8_valid(c.network.wifi_ssid))
        errs.push_back({"network.wifi_ssid", "format"});
    else if (network_uses_wifi(c.network) && c.network.wifi_ssid.empty())
        errs.push_back({"network.wifi_ssid", "required"});

    if (c.mqtt.enabled && !valid_mqtt_host(c.mqtt.host)) errs.push_back({"mqtt.host", "format"});
    if (!valid_topic_segment_path(c.mqtt.base_topic)) errs.push_back({"mqtt.base_topic", "format"});
    if (!valid_topic_segment_path(c.mqtt.discovery_prefix)) errs.push_back({"mqtt.discovery_prefix", "format"});
    for (char ch : c.mqtt.client_id)
        if (!(std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-')) {
            errs.push_back({"mqtt.client_id", "format"});
            break;
        }

    const SignalsCfg& S = c.signals;
    if (S.led_brightness_pct < 1 || S.led_brightness_pct > 100) errs.push_back({"signals.led_brightness_pct", "range"});
    if (S.led_night_pct > 100) errs.push_back({"signals.led_night_pct", "range"});
    if (S.quiet_start_min >= 24 * 60) errs.push_back({"signals.quiet_start", "range"});
    if (S.quiet_end_min >= 24 * 60) errs.push_back({"signals.quiet_end", "range"});
    if (S.quiet_enabled && S.quiet_start_min == S.quiet_end_min) errs.push_back({"signals.quiet_end", "same_as_start"});

    const PowerLossCfg& P = c.power_loss;
    if (P.resume_window_min < kMinResumeWindowMin || P.resume_window_min > kHardResumeWindowMaxMin)
        errs.push_back({"power_loss.resume_window_min", "range"});
    if (P.resume && !P.rearm) errs.push_back({"power_loss.resume", "requires_rearm"});

    if (c.rain.delay_s < kMinRainDelayS || c.rain.delay_s > kMaxRainDelayS) errs.push_back({"rain.delay_s", "range"});

    // The sensor of the chart is not checked: a removed one only falls back to the first.
    if (c.display.address != 0 && c.display.address != 0x3C && c.display.address != 0x3D)
        errs.push_back({"display.address", "unsupported"});
    if (!rs485_baud_supported(c.rs485.baud)) errs.push_back({"rs485.baud", "unsupported"});
    std::set<uint8_t> bus_addr;
    for (size_t i = 0; i < c.rs485.modules.size(); ++i) {
        const Rs485ModuleCfg& m = c.rs485.modules[i];
        std::string p = idx("rs485.modules", i);
        if (m.address < 1 || m.address > kMaxRs485Address) errs.push_back({p + ".address", "range"});
        if (!bus_addr.insert(m.address).second) errs.push_back({p + ".address", "duplicate"});
        if (has_control_chars(m.name) || !utf8_valid(m.name)) errs.push_back({p + ".name", "format"});
    }

    validate_sensors(c, bus_addr, errs);

    const Limits& L = c.limits;
    if (L.zone_max_s < 60 || L.zone_max_s > kHardZoneMaxS) errs.push_back({"limits.zone_max_s", "range"});
    if (L.cycle_max_s < 60 || L.cycle_max_s > kHardCycleMaxS) errs.push_back({"limits.cycle_max_s", "range"});
    if (L.cycle_max_s < L.zone_max_s) errs.push_back({"limits.cycle_max_s", "less_than_zone_max"});
    if (L.gap_s > kHardGapMaxS) errs.push_back({"limits.gap_s", "range"});
    if (L.service_max_s < 5 || L.service_max_s > kHardServiceMaxS) errs.push_back({"limits.service_max_s", "range"});

    std::set<std::string> used_outputs;
    // A latched relay on a field bus can stay on when the bus, the module or the controller fails: zones
    // on remote outputs require a master valve on a local output that is switched off on every fault.
    {
        auto remote = [&](const OutputRef& r) {
            for (const auto& o : inv.outputs)
                if (o.id == r.driver) return o.remote;
            return false;
        };
        bool local_master = c.master.enabled && !c.master.output.empty() && !remote(c.master.output);
        for (size_t i = 0; i < c.zones.size(); ++i)
            if (remote(c.zones[i].output) && !local_master)
                errs.push_back({idx("zones", i) + ".output", "remote_requires_local_master"});
    }
    if (c.master.enabled) {
        if (c.master.output.empty() || !inv.has_output(c.master.output)) errs.push_back({"master.output", "unknown_ref"});
        else used_outputs.insert(c.master.output.str());
        if (c.master.lead_s > kHardMasterDelayMaxS) errs.push_back({"master.lead_s", "range"});
        if (c.master.lag_s > kHardMasterDelayMaxS) errs.push_back({"master.lag_s", "range"});
    }

    std::set<uint16_t> zone_ids;
    if (c.zones.size() > static_cast<size_t>(kMaxZones)) errs.push_back({"zones", "too_many"});
    for (size_t i = 0; i < c.zones.size(); ++i) {
        const Zone& z = c.zones[i];
        std::string p = idx("zones", i);
        if (z.id < 1 || z.id > kMaxId) errs.push_back({p + ".id", "range"});
        if (!zone_ids.insert(z.id).second) errs.push_back({p + ".id", "duplicate"});
        if (z.name.empty() || z.name.size() > static_cast<size_t>(kMaxNameLen)) errs.push_back({p + ".name", "length"});
        if (z.output.empty() || !inv.has_output(z.output)) errs.push_back({p + ".output", "unknown_ref"});
        else if (!used_outputs.insert(z.output.str()).second) errs.push_back({p + ".output", "duplicate"});
        if (z.max_s < 1 || z.max_s > L.zone_max_s) errs.push_back({p + ".max_s", "range"});
        if (z.default_s < 1 || z.default_s > z.max_s) errs.push_back({p + ".default_s", "range"});
        if (z.cycle_s != 0 && (z.cycle_s < kMinCycleS || z.cycle_s > z.max_s)) errs.push_back({p + ".cycle_s", "range"});
        if (z.soak_s > kHardSoakMaxS || (z.cycle_s != 0 && z.soak_s < kMinSoakS)) errs.push_back({p + ".soak_s", "range"});
        if (z.adjust_pct < 0 || z.adjust_pct > kMaxAdjustPct) errs.push_back({p + ".adjust_pct", "range"});
    }

    std::set<uint16_t> prog_ids;
    if (c.programs.size() > static_cast<size_t>(kMaxPrograms)) errs.push_back({"programs", "too_many"});
    for (size_t i = 0; i < c.programs.size(); ++i) {
        const Program& pr = c.programs[i];
        std::string p = idx("programs", i);
        if (pr.id < 1 || pr.id > kMaxId) errs.push_back({p + ".id", "range"});
        if (!prog_ids.insert(pr.id).second) errs.push_back({p + ".id", "duplicate"});
        if (pr.name.empty() || pr.name.size() > static_cast<size_t>(kMaxNameLen)) errs.push_back({p + ".name", "length"});
        if (pr.steps.empty()) errs.push_back({p + ".steps", "empty"});
        if (pr.steps.size() > static_cast<size_t>(kMaxStepsPerProgram)) errs.push_back({p + ".steps", "too_many"});
        if (pr.weekdays > 0x7F) errs.push_back({p + ".weekdays", "range"});
        if (pr.interval_days < kMinIntervalDays || pr.interval_days > kMaxIntervalDays)
            errs.push_back({p + ".interval_days", "range"});
        if (pr.day_rule == DayRule::Interval && pr.interval_start <= 0) errs.push_back({p + ".interval_start", "required"});
        if (pr.season_from != 0 && pr.season_to == 0) errs.push_back({p + ".season_to", "required"});
        if (pr.season_to != 0 && pr.season_from == 0) errs.push_back({p + ".season_from", "required"});
        if (pr.start_minutes.size() > static_cast<size_t>(kMaxStartTimes)) errs.push_back({p + ".start_times", "too_many"});
        std::set<uint16_t> mins;
        for (uint16_t m : pr.start_minutes) {
            if (m >= 1440) errs.push_back({p + ".start_times", "range"});
            if (!mins.insert(m).second) errs.push_back({p + ".start_times", "duplicate"});
        }
        std::set<uint16_t> seen_zones;
        bool refs_ok = true;
        for (size_t k = 0; k < pr.steps.size(); ++k) {
            const ProgramStep& st = pr.steps[k];
            std::string sp = idx(p + ".steps", k);
            const Zone* z = c.zone(st.zone_id);
            if (!z) {
                errs.push_back({sp + ".zone_id", "unknown_ref"});
                refs_ok = false;
                continue;
            }
            if (!seen_zones.insert(st.zone_id).second) errs.push_back({sp + ".zone_id", "duplicate"});
            if (st.duration_s < 1 || st.duration_s > z->max_s) errs.push_back({sp + ".duration_s", "range"});
        }
        // Same budget as the runtime check (adjusted durations, gaps, master lead/lag): a program that
        // validates can actually run.
        if (refs_ok && program_run_seconds(c, pr) > L.cycle_max_s) errs.push_back({p + ".steps", "exceeds_cycle_limit"});
        // Every cycle is a queue item (ADR-042): a run that does not fit the queue could never start.
        if (refs_ok && program_run_items(c, pr) > static_cast<size_t>(kMaxQueue))
            errs.push_back({p + ".steps", "too_many_cycles"});
    }

    std::set<uint8_t> in_ch;
    for (size_t i = 0; i < c.inputs.size(); ++i) {
        const InputCfg& in = c.inputs[i];
        std::string p = idx("inputs", i);
        if (in.channel < 1 || in.channel > inv.inputs) errs.push_back({p + ".channel", "unknown_ref"});
        if (!in_ch.insert(in.channel).second) errs.push_back({p + ".channel", "duplicate"});
        if (in.debounce_ms > 10000) errs.push_back({p + ".debounce_ms", "range"});
        // With an inverted (NC) contact a broken wire would read as a pressed button and arm the controller.
        if (in.function == InputFunction::Arm && in.invert) errs.push_back({p + ".invert", "arm_requires_no"});
    }
    if (!(c.flow.pulses_per_litre >= kMinPulsesPerLitre && c.flow.pulses_per_litre <= kMaxPulsesPerLitre))
        errs.push_back({"flow.pulses_per_litre", "range"});
    if (!(c.flow.offset_hz >= -kMaxFlowOffsetHz && c.flow.offset_hz <= kMaxFlowOffsetHz)) errs.push_back({"flow.offset_hz", "range"});
    if (c.flow.enabled) {
        if (c.flow.input < 1 || c.flow.input > inv.inputs) errs.push_back({"flow.input", "unknown_ref"});
        // Pulses on a STOP, rain or arm input would work it: one input does one thing, also while its function is off.
        for (const InputCfg& in : c.inputs)
            if (in.channel == c.flow.input && in.function != InputFunction::None) errs.push_back({"flow.input", "input_in_use"});
    }
    return errs.size() == before;
}

Json config_to_json(const Config& c) {
    Json root = Json::object();
    cJSON* r = root.get();
    jadd_int(r, "schema_version", c.schema_version);
    jadd_int(r, "revision", c.revision);
    jadd_str(r, "device_name", c.device_name);
    jadd_str(r, "language", c.language);
    jadd_int(r, "adjust_pct", c.adjust_pct);
    cJSON* am = cJSON_AddObjectToObject(r, "adjust_monthly");
    jadd_bool(am, "enabled", c.adjust_monthly.enabled);
    cJSON* ap = cJSON_AddArrayToObject(am, "pct");
    for (uint8_t v : c.adjust_monthly.pct) cJSON_AddItemToArray(ap, cJSON_CreateNumber(v));

    cJSON* t = cJSON_AddObjectToObject(r, "time");
    jadd_str(t, "tz_name", c.time.tz_name);
    jadd_str(t, "tz_posix", c.time.tz_posix);
    jadd_bool(t, "sntp_enabled", c.time.sntp_enabled);
    jadd_str(t, "sntp_server", c.time.sntp_server);

    cJSON* n = cJSON_AddObjectToObject(r, "network");
    jadd_str(n, "hostname", c.network.hostname);
    jadd_bool(n, "dhcp", c.network.dhcp);
    jadd_str(n, "ip", c.network.ip);
    jadd_str(n, "netmask", c.network.netmask);
    jadd_str(n, "gateway", c.network.gateway);
    jadd_str(n, "dns", c.network.dns);
    jadd_str(n, "mode", c.network.mode);
    jadd_str(n, "wifi_ssid", c.network.wifi_ssid);

    cJSON* m = cJSON_AddObjectToObject(r, "mqtt");
    jadd_bool(m, "enabled", c.mqtt.enabled);
    jadd_str(m, "host", c.mqtt.host);
    jadd_int(m, "port", c.mqtt.port);
    jadd_str(m, "username", c.mqtt.username);
    jadd_str(m, "client_id", c.mqtt.client_id);
    jadd_str(m, "base_topic", c.mqtt.base_topic);
    jadd_bool(m, "discovery", c.mqtt.discovery);
    jadd_str(m, "discovery_prefix", c.mqtt.discovery_prefix);
    jadd_bool(m, "allow_arm", c.mqtt.allow_arm);

    cJSON* l = cJSON_AddObjectToObject(r, "limits");
    jadd_int(l, "zone_max_s", c.limits.zone_max_s);
    jadd_int(l, "cycle_max_s", c.limits.cycle_max_s);
    jadd_int(l, "gap_s", c.limits.gap_s);
    jadd_int(l, "service_max_s", c.limits.service_max_s);

    auto add_ref = [](cJSON* parent, const char* key, const OutputRef& ref) {
        if (ref.empty()) {
            cJSON_AddNullToObject(parent, key);
            return;
        }
        cJSON* o = cJSON_AddObjectToObject(parent, key);
        jadd_str(o, "driver", ref.driver);
        jadd_int(o, "channel", ref.channel);
    };

    cJSON* mv = cJSON_AddObjectToObject(r, "master");
    jadd_bool(mv, "enabled", c.master.enabled);
    add_ref(mv, "output", c.master.output);
    jadd_int(mv, "lead_s", c.master.lead_s);
    jadd_int(mv, "lag_s", c.master.lag_s);

    cJSON* zs = cJSON_AddArrayToObject(r, "zones");
    for (const auto& z : c.zones) {
        cJSON* o = cJSON_CreateObject();
        jadd_int(o, "id", z.id);
        jadd_str(o, "name", z.name);
        jadd_str(o, "description", z.description);
        jadd_str(o, "type", to_string(z.type));
        add_ref(o, "output", z.output);
        jadd_bool(o, "enabled", z.enabled);
        jadd_int(o, "default_s", z.default_s);
        jadd_int(o, "max_s", z.max_s);
        jadd_int(o, "cycle_s", z.cycle_s);
        jadd_int(o, "soak_s", z.soak_s);
        jadd_int(o, "adjust_pct", z.adjust_pct);
        cJSON_AddItemToArray(zs, o);
    }

    cJSON* ps = cJSON_AddArrayToObject(r, "programs");
    for (const auto& p : c.programs) {
        cJSON* o = cJSON_CreateObject();
        jadd_int(o, "id", p.id);
        jadd_str(o, "name", p.name);
        jadd_bool(o, "enabled", p.enabled);
        jadd_bool(o, "interleave", p.interleave);
        cJSON* steps = cJSON_AddArrayToObject(o, "steps");
        for (const auto& st : p.steps) {
            cJSON* so = cJSON_CreateObject();
            jadd_int(so, "zone_id", st.zone_id);
            jadd_int(so, "duration_s", st.duration_s);
            cJSON_AddItemToArray(steps, so);
        }
        jadd_str(o, "day_rule", to_string(p.day_rule));
        jadd_int(o, "interval_days", p.interval_days);
        jadd_str(o, "interval_start", date_string(p.interval_start));
        jadd_str(o, "season_from", month_day(p.season_from));
        jadd_str(o, "season_to", month_day(p.season_to));
        cJSON* wd = cJSON_AddArrayToObject(o, "weekdays");
        for (int d = 0; d < 7; ++d)
            if ((p.weekdays >> d) & 1) cJSON_AddItemToArray(wd, cJSON_CreateNumber(d + 1));
        cJSON* st = cJSON_AddArrayToObject(o, "start_times");
        for (uint16_t mins : p.start_minutes) cJSON_AddItemToArray(st, cJSON_CreateString(hhmm(mins).c_str()));
        cJSON_AddItemToArray(ps, o);
    }

    cJSON* is = cJSON_AddArrayToObject(r, "inputs");
    for (const auto& in : c.inputs) {
        cJSON* o = cJSON_CreateObject();
        jadd_int(o, "channel", in.channel);
        jadd_str(o, "name", in.name);
        jadd_bool(o, "enabled", in.enabled);
        jadd_bool(o, "invert", in.invert);
        jadd_int(o, "debounce_ms", in.debounce_ms);
        jadd_str(o, "function", to_string(in.function));
        cJSON_AddItemToArray(is, o);
    }

    cJSON* sg = cJSON_AddObjectToObject(r, "signals");
    jadd_bool(sg, "led_enabled", c.signals.led_enabled);
    jadd_int(sg, "led_brightness_pct", c.signals.led_brightness_pct);
    jadd_int(sg, "led_night_pct", c.signals.led_night_pct);
    jadd_bool(sg, "led_breathe", c.signals.led_breathe);
    jadd_bool(sg, "buzzer_enabled", c.signals.buzzer_enabled);
    jadd_bool(sg, "beep_stop", c.signals.beep_stop);
    jadd_bool(sg, "beep_arm", c.signals.beep_arm);
    jadd_bool(sg, "beep_fault", c.signals.beep_fault);
    jadd_bool(sg, "beep_watering", c.signals.beep_watering);
    jadd_bool(sg, "quiet_enabled", c.signals.quiet_enabled);
    jadd_str(sg, "quiet_start", hhmm(c.signals.quiet_start_min));
    jadd_str(sg, "quiet_end", hhmm(c.signals.quiet_end_min));

    cJSON* pl = cJSON_AddObjectToObject(r, "power_loss");
    jadd_bool(pl, "rearm", c.power_loss.rearm);
    jadd_bool(pl, "resume", c.power_loss.resume);
    jadd_int(pl, "resume_window_min", c.power_loss.resume_window_min);

    cJSON* rn = cJSON_AddObjectToObject(r, "rain");
    jadd_bool(rn, "interrupt", c.rain.interrupt);
    jadd_int(rn, "delay_s", c.rain.delay_s);

    cJSON* rs = cJSON_AddObjectToObject(r, "rs485");
    jadd_bool(rs, "enabled", c.rs485.enabled);
    jadd_int(rs, "baud", c.rs485.baud);
    jadd_str(rs, "parity", to_string(c.rs485.parity));
    cJSON* ms = cJSON_AddArrayToObject(rs, "modules");
    for (const auto& mod : c.rs485.modules) {
        cJSON* o = cJSON_CreateObject();
        jadd_int(o, "address", mod.address);
        jadd_str(o, "name", mod.name);
        jadd_str(o, "type", to_string(mod.type));
        jadd_bool(o, "enabled", mod.enabled);
        cJSON_AddItemToArray(ms, o);
    }

    cJSON* fl = cJSON_AddObjectToObject(r, "flow");
    jadd_bool(fl, "enabled", c.flow.enabled);
    jadd_int(fl, "input", c.flow.input);
    jadd_num(fl, "pulses_per_litre", c.flow.pulses_per_litre);
    jadd_num(fl, "offset_hz", c.flow.offset_hz);

    const DisplayCfg& D = c.display;
    cJSON* dj = cJSON_AddObjectToObject(r, "display");
    jadd_bool(dj, "enabled", D.enabled);
    jadd_str(dj, "chip", to_string(D.chip));
    jadd_int(dj, "address", D.address);
    jadd_bool(dj, "rotate", D.rotate);
    jadd_int(dj, "brightness_pct", D.brightness_pct);
    jadd_int(dj, "night_pct", D.night_pct);
    jadd_bool(dj, "night_dim", D.night_dim);
    jadd_int(dj, "page_s", D.page_s);
    jadd_int(dj, "off_min", D.off_min);
    jadd_str(dj, "watering", to_string(D.watering));
    jadd_bool(dj, "soak", D.soak);
    jadd_bool(dj, "rain", D.rain);
    jadd_bool(dj, "disarmed", D.disarmed);
    jadd_int(dj, "sensor", D.sensor);
    cJSON* dp = cJSON_AddArrayToObject(dj, "pages");
    for (const auto& pc : D.pages) {
        cJSON* o = cJSON_CreateObject();
        jadd_str(o, "page", to_string(pc.page));
        jadd_bool(o, "enabled", pc.enabled);
        cJSON_AddItemToArray(dp, o);
    }

    add_sensors(r, c);
    return root;
}

}  // namespace gc
