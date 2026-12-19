// Analog sensors on RS485 input modules (ADR-054): turns the loop current of a channel into a physical value.
// Pure and stateless: evaluated from the bus status whenever a client asks. Informational only, like the bus itself
// (ADR-052): no irrigation decision depends on it.
#pragma once

#include <cstdint>

#include "gc/config.hpp"
#include "gc/json.hpp"
#include "gc/rs485.hpp"

namespace gc {

// 4-20 mA loop. The gap below 4 mA tells a broken wire or a dead sensor from an empty pipe (the limit follows
// NAMUR NE 43); a healthy sensor may rest slightly below 4 mA. The module reports at most 20 mA, so a reading at
// the end of the range only proves "at least that much".
constexpr uint16_t kLoopZeroUa = 4000;
constexpr uint16_t kLoopFullUa = 20000;
constexpr uint16_t kLoopOpenBelowUa = 3600;

enum class SensorState : uint8_t {
    Waiting,     // no reading yet
    Ok,
    Off,         // reading is switched off (bus or module)
    Offline,     // the module does not answer, or the port failed
    WrongRange,  // the module input is not set to a current range
    Open,        // broken wire, swapped wires or no supply: below 3.6 mA
    Over,        // at or beyond the end of the range
};
const char* to_string(SensorState s);

struct SensorReading {
    SensorState state = SensorState::Waiting;
    bool has_current = false;  // the last loop current, also while the module is offline
    uint16_t current_ua = 0;
    uint64_t age_ms = 0;       // valid when has_current
    int32_t mbar = 0;          // valid when state == Ok
};

// Pressure for a loop current: linear between min_mbar (4 mA) and max_mbar (20 mA), plus the zero correction,
// never below min_mbar.
int32_t loop_pressure_mbar(const SensorCfg& s, uint16_t current_ua);
SensorReading read_sensor(const SensorCfg& s, const Rs485Status& bus);

// Array for GET status and GET rs485 (docs/API.md): the enabled sensors.
Json sensors_json(const Config& c, const Rs485Status& bus);

}  // namespace gc
