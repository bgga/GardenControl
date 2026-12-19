#include "gc/sensor_profiles.hpp"

#include <cmath>

namespace gc {

namespace {

constexpr int32_t kMicro = 1000000;

// Indexed by SensorType. "% VWC" and "% RH" keep soil and air apart on the screen; Home Assistant knows both as "%".
constexpr SensorProfile kProfiles[kSensorTypes] = {
    {"pressure", "bar", "pressure", "bar", 1000, 0, 16, SensorType::Pressure, 2},
    {"soil_moisture", "% VWC", "moisture", "%", kMicro, 0, 100, SensorType::SoilMoisture, 1},
    {"soil_temperature", "\xc2\xb0" "C", "temperature", "\xc2\xb0" "C", kMicro, -30, 70, SensorType::SoilTemperature, 1},
    {"soil_suction", "kPa", "pressure", "kPa", kMicro, 0, 100, SensorType::SoilSuction, 1},
    {"air_temperature", "\xc2\xb0" "C", "temperature", "\xc2\xb0" "C", kMicro, -40, 60, SensorType::AirTemperature, 1},
    {"air_humidity", "% RH", "humidity", "%", kMicro, 0, 100, SensorType::AirHumidity, 1},
    {"wind_speed", "m/s", "wind_speed", "m/s", kMicro, 0, 30, SensorType::WindSpeed, 1},
    {"water_level", "m", "distance", "m", kMicro, 0, 2, SensorType::WaterLevel, 2},
    {"solar_radiation", "W/m\xc2\xb2", "irradiance", "W/m\xc2\xb2", kMicro, 0, 1500, SensorType::SolarRadiation, 0},
    {"valve_current", "A", "current", "A", kMicro, 0, 2, SensorType::ValveCurrent, 2},
    {"conductivity", "mS/cm", "conductivity", "mS/cm", kMicro, 0, 10, SensorType::Conductivity, 2},
    {"ph", "pH", "ph", nullptr, kMicro, 0, 14, SensorType::Ph, 2},
    {"generic_linear", nullptr, nullptr, nullptr, kMicro, 0, 100, SensorType::GenericLinear, 2},
};

constexpr bool in_order() {
    for (int i = 0; i < kSensorTypes; ++i)
        if (static_cast<int>(kProfiles[i].type) != i) return false;
    return true;
}
static_assert(in_order(), "kProfiles must follow SensorType");

}  // namespace

const SensorProfile& sensor_profile(SensorType t) { return kProfiles[static_cast<size_t>(t)]; }

const SensorProfile* sensor_profile(const std::string& id) {
    for (const SensorProfile& p : kProfiles)
        if (id == p.id) return &p;
    return nullptr;
}

const char* to_string(SensorType t) { return sensor_profile(t).id; }

int64_t scale_current(int64_t v4, int64_t v20, int64_t offset, uint16_t current_ua) {
    const int64_t span_ua = kLoopFullUa - kLoopZeroUa;
    const int64_t scaled = (static_cast<int64_t>(current_ua) - kLoopZeroUa) * (v20 - v4);
    return v4 + (scaled + (scaled < 0 ? -span_ua / 2 : span_ua / 2)) / span_ua + offset;
}

double counts_to_units(SensorType t, int64_t counts) { return static_cast<double>(counts) / sensor_profile(t).per_unit; }

int64_t units_to_counts(SensorType t, double units) { return std::llround(units * sensor_profile(t).per_unit); }

}  // namespace gc
