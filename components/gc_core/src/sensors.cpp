#include "gc/sensors.hpp"

#include <algorithm>

namespace gc {

namespace {

constexpr uint16_t kRange0To20 = 2, kRange4To20 = 3;  // register 0x1000.. codes that mean microamperes

}  // namespace

const char* to_string(SensorState s) {
    switch (s) {
        case SensorState::Waiting: return "waiting";
        case SensorState::Ok: return "ok";
        case SensorState::Off: return "off";
        case SensorState::Offline: return "offline";
        case SensorState::WrongRange: return "wrong_range";
        case SensorState::Open: return "open";
        case SensorState::Over: return "over";
        case SensorState::Stale: return "stale";
        case SensorState::Saturated: return "saturated";
        case SensorState::RangeFloor: return "range_floor";
    }
    return "waiting";
}

SensorQuality quality(SensorState s) {
    if (s == SensorState::Ok) return SensorQuality::Good;
    return s == SensorState::Over || s == SensorState::Saturated ? SensorQuality::Limit : SensorQuality::None;
}

const char* to_string(SensorQuality q) {
    switch (q) {
        case SensorQuality::None: return "none";
        case SensorQuality::Good: return "good";
        case SensorQuality::Limit: return "limit";
    }
    return "none";
}

const char* to_string(SensorAlarm a) {
    switch (a) {
        case SensorAlarm::None: return "none";
        case SensorAlarm::Low: return "low";
        case SensorAlarm::High: return "high";
    }
    return "none";
}

int64_t sensor_value(const SensorCfg& s, uint16_t current_ua) {
    const int64_t v = scale_current(s.v4, s.v20, s.offset, current_ua);
    return s.type == SensorType::Pressure ? std::max(v, s.v4) : v;
}

SensorReading read_sensor(const SensorCfg& s, const Rs485Status& bus) {
    SensorReading r;
    const auto result = [&r](SensorState state) {
        r.state = state;
        return r;
    };
    if (!s.enabled || bus.bus == Rs485BusState::Off) return result(SensorState::Off);
    if (bus.bus == Rs485BusState::PortError) return result(SensorState::Offline);
    const auto it = std::find_if(bus.modules.begin(), bus.modules.end(),
                                 [&s](const Rs485ModuleStatus& m) { return m.cfg.address == s.module; });
    // The configuration always lists the module; the bus worker may still have to take the new list over.
    if (it == bus.modules.end() || s.channel < 1 || s.channel > kRs485Channels) return result(SensorState::Waiting);
    const Rs485ModuleStatus& m = *it;
    if (!m.cfg.enabled) return result(SensorState::Off);
    const size_t ch = s.channel - 1u;
    const bool current_range = m.ranges_known && (m.ranges[ch] == kRange0To20 || m.ranges[ch] == kRange4To20);
    if (m.ever && current_range) {
        r.has_current = true;
        r.current_ua = m.values[ch];
        r.age_ms = m.age_ms;
        r.sample = m.sample;
        r.sample_ms = m.sample_ms;
    }
    if (!m.online) return result(m.ever || m.failed_polls >= Rs485Manager::kOfflineAfter ? SensorState::Offline : SensorState::Waiting);
    if (!m.ranges_known) return result(SensorState::Waiting);  // without the range code the unit is unknown
    if (!current_range) return result(SensorState::WrongRange);
    if (r.age_ms > s.max_age_s * 1000ull) return result(SensorState::Stale);
    if (r.current_ua < kLoopOpenBelowUa) return result(SensorState::Open);
    const bool pressure = s.type == SensorType::Pressure;
    // In its 4-20 mA range the module reports 4000..20000 uA only (vendor's protocol description), so a broken wire may
    // come out as exactly 4 mA: a false minimum. The pressure keeps its contract (0 bar), the panel warns about the range.
    if (!pressure && m.ranges[ch] == kRange4To20 && r.current_ua <= kLoopZeroUa) return result(SensorState::RangeFloor);
    const bool full = r.current_ua >= kLoopFullUa;
    r.value = sensor_value(s, full ? kLoopFullUa : r.current_ua);
    r.has_value = !(pressure && full);
    if (full) return result(pressure ? SensorState::Over : SensorState::Saturated);
    return result(SensorState::Ok);
}

std::vector<SensorView> read_sensors(const std::vector<SensorCfg>& sensors, const Rs485Status& bus) {
    std::vector<SensorView> out;
    out.reserve(sensors.size());
    for (const SensorCfg& s : sensors) out.push_back({s, read_sensor(s, bus)});
    return out;
}

Json sensors_json(const std::vector<SensorView>& views) {
    Json arr = Json::array();
    for (const SensorView& v : views) {
        const SensorCfg& s = v.cfg;
        const SensorReading& r = v.reading;
        if (!s.enabled) continue;
        cJSON* o = cJSON_CreateObject();
        jadd_int(o, "id", s.id);
        jadd_str(o, "name", s.name);
        jadd_str(o, "type", to_string(s.type));
        jadd_str(o, "state", to_string(r.state));
        if (s.type == SensorType::Pressure && r.has_value) jadd_int(o, "mbar", r.value);
        if (r.has_current) {
            jadd_int(o, "current_ua", r.current_ua);
            jadd_int(o, "age_ms", static_cast<int64_t>(r.age_ms));
        }
        // The same for every type (from 0.6.0-rc.5); the fields above are the pressure contract of rc.3.
        jadd_str(o, "quality", to_string(quality(r.state)));
        if (r.has_value) jadd_num(o, "value", counts_to_units(s.type, r.value));
        jadd_str(o, "unit", s.unit_text());
        jadd_int(o, "decimals", s.decimals);
        if (s.has_low || s.has_high) jadd_str(o, "alarm", to_string(r.alarm));
        cJSON_AddItemToArray(arr.get(), o);
    }
    return arr;
}

Json sensors_json(const Config& c, const Rs485Status& bus) { return sensors_json(read_sensors(c.sensors, bus)); }

}  // namespace gc
