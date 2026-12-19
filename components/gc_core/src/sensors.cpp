#include "gc/sensors.hpp"

#include <algorithm>

namespace gc {

const char* to_string(SensorState s) {
    switch (s) {
        case SensorState::Waiting: return "waiting";
        case SensorState::Ok: return "ok";
        case SensorState::Off: return "off";
        case SensorState::Offline: return "offline";
        case SensorState::WrongRange: return "wrong_range";
        case SensorState::Open: return "open";
        case SensorState::Over: return "over";
    }
    return "waiting";
}

int32_t loop_pressure_mbar(const SensorCfg& s, uint16_t current_ua) {
    const int64_t span_ua = kLoopFullUa - kLoopZeroUa;
    const int64_t scaled = (static_cast<int64_t>(current_ua) - kLoopZeroUa) * (s.max_mbar - s.min_mbar);
    const int64_t rounded = (scaled + (scaled < 0 ? -span_ua / 2 : span_ua / 2)) / span_ua;
    return static_cast<int32_t>(std::max<int64_t>(s.min_mbar + rounded + s.offset_mbar, s.min_mbar));
}

SensorReading read_sensor(const SensorCfg& s, const Rs485Status& bus) {
    SensorReading r;
    const auto fail = [&r](SensorState state) {
        r.state = state;
        return r;
    };
    if (bus.bus == Rs485BusState::Off) return fail(SensorState::Off);
    if (bus.bus == Rs485BusState::PortError) return fail(SensorState::Offline);
    const auto it = std::find_if(bus.modules.begin(), bus.modules.end(),
                                 [&s](const Rs485ModuleStatus& m) { return m.cfg.address == s.module; });
    // The configuration always lists the module; the bus worker may still have to take the new list over.
    if (it == bus.modules.end() || s.channel < 1 || s.channel > kRs485Channels) return fail(SensorState::Waiting);
    const Rs485ModuleStatus& m = *it;
    if (!m.cfg.enabled) return fail(SensorState::Off);
    const size_t ch = s.channel - 1u;
    const bool current_range = m.ranges_known && (m.ranges[ch] == 2 || m.ranges[ch] == 3);
    if (m.ever && current_range) {
        r.has_current = true;
        r.current_ua = m.values[ch];
        r.age_ms = m.age_ms;
    }
    if (!m.online) return fail(m.ever || m.failed_polls >= Rs485Manager::kOfflineAfter ? SensorState::Offline : SensorState::Waiting);
    if (!m.ranges_known) return fail(SensorState::Waiting);  // without the range code the unit is unknown
    if (!current_range) return fail(SensorState::WrongRange);
    if (r.current_ua < kLoopOpenBelowUa) return fail(SensorState::Open);
    if (r.current_ua >= kLoopFullUa) return fail(SensorState::Over);
    r.state = SensorState::Ok;
    r.mbar = loop_pressure_mbar(s, r.current_ua);
    return r;
}

Json sensors_json(const Config& c, const Rs485Status& bus) {
    Json arr = Json::array();
    for (const SensorCfg& s : c.sensors) {
        if (!s.enabled) continue;
        const SensorReading r = read_sensor(s, bus);
        cJSON* o = cJSON_CreateObject();
        jadd_int(o, "id", s.id);
        jadd_str(o, "name", s.name);
        jadd_str(o, "type", to_string(s.type));
        jadd_str(o, "state", to_string(r.state));
        if (r.state == SensorState::Ok) jadd_int(o, "mbar", r.mbar);
        if (r.has_current) {
            jadd_int(o, "current_ua", r.current_ua);
            jadd_int(o, "age_ms", static_cast<int64_t>(r.age_ms));
        }
        cJSON_AddItemToArray(arr.get(), o);
    }
    return arr;
}

}  // namespace gc
