// Analog sensors on RS485 input modules (ADR-054, ADR-057): turns the loop current of a channel into a measurement.
// Pure and stateless: evaluated from the bus status whenever somebody asks. What needs a memory (smoothing, alarms) is in
// gc/sensor_monitor.hpp. Informational only, like the bus itself (ADR-052): no irrigation decision depends on it.
#pragma once

#include <cstdint>
#include <vector>

#include "gc/config.hpp"
#include "gc/json.hpp"
#include "gc/rs485.hpp"

namespace gc {

enum class SensorState : uint8_t {
    Waiting,     // no reading yet
    Ok,
    Off,         // reading is switched off (sensor, bus or module)
    Offline,     // the module does not answer, or the port failed
    WrongRange,  // the module input is not set to a current range
    Open,        // broken wire, swapped wires or no supply: below 3.6 mA
    Over,        // pressure only (contract of 0.6.0-rc.3): at or beyond the end of the range, no value
    // From 0.6.0-rc.5; never reported by a pressure sensor, except Stale:
    Stale,       // the module counts as online, but its last sample is older than max_age_s
    Saturated,   // the end of the module range: the value is a bound, the true one may lie beyond it
    RangeFloor,  // input set to 4-20 mA and at its lower end: the minimum and a broken wire look the same
};
const char* to_string(SensorState s);

// How far a client may trust the value, so that it does not have to know every state.
enum class SensorQuality : uint8_t {
    None,   // no measurement
    Good,
    Limit,  // at the end of the range: "at least that much"
};
SensorQuality quality(SensorState s);
const char* to_string(SensorQuality q);

enum class SensorAlarm : uint8_t { None, Low, High };
const char* to_string(SensorAlarm a);

struct SensorReading {
    SensorState state = SensorState::Waiting;
    bool has_current = false;  // the last loop current, also while the module is offline
    uint16_t current_ua = 0;
    uint64_t age_ms = 0;       // valid when has_current
    uint32_t sample = 0;       // Rs485ModuleStatus::sample of that current
    uint64_t sample_ms = 0;
    bool has_value = false;
    int64_t value = 0;         // counts of the profile. Over: the end of the scale although has_value is false
    SensorAlarm alarm = SensorAlarm::None;  // filled in by SensorMonitor
};

// Value for a loop current: scale_current(), for the pressure never below the start of its scale.
int64_t sensor_value(const SensorCfg& s, uint16_t current_ua);
SensorReading read_sensor(const SensorCfg& s, const Rs485Status& bus);

struct SensorView {
    SensorCfg cfg;
    SensorReading reading;
};
std::vector<SensorView> read_sensors(const std::vector<SensorCfg>& sensors, const Rs485Status& bus);

// Array for GET status and GET rs485 (docs/API.md): the enabled sensors.
Json sensors_json(const std::vector<SensorView>& views);
Json sensors_json(const Config& c, const Rs485Status& bus);  // without smoothing and alarms

}  // namespace gc
