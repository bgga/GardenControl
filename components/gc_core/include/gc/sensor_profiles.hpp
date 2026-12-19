// What a 4-20 mA transmitter can measure, and the one conversion from loop current to a value (ADR-057).
// A profile is data, not code: every quantity goes through scale_current(), and a user-defined linear transmitter
// needs no new firmware.
//
// Values are whole numbers ("counts") of 1/per_unit of the presentation unit, so the conversion is exact integer
// arithmetic and the result can be rounded once. The pressure keeps its millibars (per_unit 1000, ADR-054); every other
// quantity uses millionths, far below the resolution of the module.
#pragma once

#include <cstdint>
#include <string>

namespace gc {

// 4-20 mA loop. The gap below 4 mA tells a broken wire or a dead sensor from the start of the scale (the limit follows
// NAMUR NE 43); a healthy transmitter may rest slightly below 4 mA. The module reports at most 20 mA, so a reading at
// the end of the range only proves "at least that much".
constexpr uint16_t kLoopZeroUa = 4000;
constexpr uint16_t kLoopFullUa = 20000;
constexpr uint16_t kLoopOpenBelowUa = 3600;

enum class SensorType : uint8_t {
    Pressure,
    SoilMoisture,
    SoilTemperature,
    SoilSuction,
    AirTemperature,
    AirHumidity,
    WindSpeed,
    WaterLevel,
    SolarRadiation,
    ValveCurrent,
    Conductivity,
    Ph,
    GenericLinear,
};

struct SensorProfile {
    const char* id;          // stable name in the configuration and the API
    const char* unit;        // presentation unit; nullptr = given in the configuration
    const char* ha_class;    // Home Assistant device class; nullptr = none fits
    const char* ha_unit;     // unit for Home Assistant; nullptr = none (pH) or the one from the configuration (generic)
    int32_t per_unit;        // counts per presentation unit
    int32_t example_4ma;     // example scale in presentation units (a suggestion for forms, never a limit)
    int32_t example_20ma;
    SensorType type;
    uint8_t decimals;        // default precision of the presentation
};

constexpr int kSensorTypes = 13;
const SensorProfile& sensor_profile(SensorType t);
const SensorProfile* sensor_profile(const std::string& id);  // nullptr = unknown
const char* to_string(SensorType t);

// Value in counts for a loop current: v4 at 4 mA, v20 at 20 mA, linear in between and beyond, rounded half away from
// zero, plus the correction. Cannot overflow for |v4|, |v20|, |offset| up to kMaxSensorValue units.
int64_t scale_current(int64_t v4, int64_t v20, int64_t offset, uint16_t current_ua);

double counts_to_units(SensorType t, int64_t counts);
int64_t units_to_counts(SensorType t, double units);  // rounded; the caller checks the range

}  // namespace gc
