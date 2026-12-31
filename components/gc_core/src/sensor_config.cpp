#include "sensor_config.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace gc {

namespace {

std::string at(size_t i) { return "sensors[" + std::to_string(i) + "]"; }

// Number in presentation units => counts of the profile.
bool get_counts(const cJSON* j, const char* key, SensorType t, double min, int64_t& out, Errors& errs, const std::string& p,
                bool required) {
    double d = 0;
    if (!jget_num(j, key, min, kMaxSensorValue, d, errs, p, required)) return false;
    out = units_to_counts(t, d);
    return true;
}

void parse_zones(const cJSON* j, const std::string& p, SensorCfg& s, Errors& errs) {
    const cJSON* zs = cJSON_GetObjectItemCaseSensitive(j, "zones");
    if (!zs) return;
    if (!cJSON_IsArray(zs)) return errs.push_back({p + ".zones", "type"});
    if (cJSON_GetArraySize(zs) > kMaxZones) return errs.push_back({p + ".zones", "too_many"});
    const cJSON* z;
    cJSON_ArrayForEach(z, zs) {
        if (!cJSON_IsNumber(z) || !(z->valuedouble >= 1 && z->valuedouble <= kMaxId) ||
            z->valuedouble != static_cast<int>(z->valuedouble))
            return errs.push_back({p + ".zones", "range"});
        s.zones.push_back(static_cast<uint16_t>(z->valuedouble));
    }
}

void parse_sensor(const cJSON* j, const std::string& p, SensorCfg& s, Errors& errs) {
    int64_t v = 0;
    if (jget_int(j, "id", 1, kMaxId, v, errs, p, true)) s.id = static_cast<uint16_t>(v);
    jget_str(j, "name", kMaxNameLen, s.name, errs, p, true, false);
    jget_bool(j, "enabled", s.enabled, errs, p, false);
    if (jget_int(j, "module", 1, kMaxRs485Address, v, errs, p, true)) s.module = static_cast<uint8_t>(v);
    if (jget_int(j, "channel", 1, kRs485ModuleInputs, v, errs, p, true)) s.channel = static_cast<uint8_t>(v);
    std::string type;
    if (!jget_str(j, "type", 16, type, errs, p, true)) return;
    const SensorProfile* prof = sensor_profile(type);
    if (!prof) return errs.push_back({p + ".type", "unsupported"});
    s.type = prof->type;

    // One notation per type: the same scale written twice could disagree.
    const bool pressure = s.type == SensorType::Pressure;
    for (const char* key : {"min_mbar", "max_mbar", "offset_mbar"})
        if (!pressure && cJSON_GetObjectItemCaseSensitive(j, key)) errs.push_back({p + "." + key, "unsupported"});
    for (const char* key : {"value_4ma", "value_20ma", "offset"})
        if (pressure && cJSON_GetObjectItemCaseSensitive(j, key)) errs.push_back({p + "." + key, "unsupported"});
    if (pressure) {
        jget_int(j, "min_mbar", kMinPressureMbar, kMaxPressureMbar, s.v4, errs, p, false);
        jget_int(j, "max_mbar", kMinPressureMbar, kMaxPressureMbar, s.v20, errs, p, true);
        jget_int(j, "offset_mbar", -kMaxPressureOffsetMbar, kMaxPressureOffsetMbar, s.offset, errs, p, false);
    } else {
        get_counts(j, "value_4ma", s.type, -kMaxSensorValue, s.v4, errs, p, true);
        get_counts(j, "value_20ma", s.type, -kMaxSensorValue, s.v20, errs, p, true);
        get_counts(j, "offset", s.type, -kMaxSensorValue, s.offset, errs, p, false);
    }
    std::string unit;
    if (jget_str(j, "unit", kMaxUnitLen, unit, errs, p, prof->unit == nullptr, false)) {
        if (!prof->unit) s.unit = unit;
        else if (unit != prof->unit) errs.push_back({p + ".unit", "unit_mismatch"});
    }
    s.decimals = prof->decimals;
    if (jget_int(j, "decimals", 0, kMaxSensorDecimals, v, errs, p, false)) s.decimals = static_cast<uint8_t>(v);
    if (jget_int(j, "filter_s", 0, kMaxSensorFilterS, v, errs, p, false)) s.filter_s = static_cast<uint16_t>(v);
    if (jget_int(j, "max_age_s", kMinSampleAgeS, kMaxSampleAgeS, v, errs, p, false)) s.max_age_s = static_cast<uint16_t>(v);
    s.has_low = get_counts(j, "alarm_low", s.type, -kMaxSensorValue, s.alarm_low, errs, p, false);
    s.has_high = get_counts(j, "alarm_high", s.type, -kMaxSensorValue, s.alarm_high, errs, p, false);
    get_counts(j, "alarm_hysteresis", s.type, 0, s.hysteresis, errs, p, false);
    parse_zones(j, p, s, errs);
}

// An alarm limit has to lie inside the scale, and the value that ends the alarm has to be reachable. The hysteresis is
// at least 0.1 % of the scale: without one, the noise of the reading would raise and clear the alarm again and again,
// each time with an entry in the flash history.
void validate_alarms(const SensorCfg& s, const std::string& p, Errors& errs) {
    if (!s.has_low && !s.has_high) return;
    const int64_t span = std::max(s.v4, s.v20) - std::min(s.v4, s.v20);
    // A pressure is never shown below the start of its scale, whatever the correction.
    const int64_t lo = std::min(s.v4, s.v20) + (s.type == SensorType::Pressure ? 0 : s.offset);
    const int64_t hi = std::max(s.v4, s.v20) + s.offset;
    const bool low_ok = !s.has_low || (s.alarm_low > lo && s.alarm_low < hi);
    const bool high_ok = !s.has_high || (s.alarm_high > lo && s.alarm_high < hi);
    if (!low_ok) errs.push_back({p + ".alarm_low", "outside_scale"});
    if (!high_ok) errs.push_back({p + ".alarm_high", "outside_scale"});
    if (!low_ok || !high_ok) return;
    if (s.has_low && s.has_high && s.alarm_low >= s.alarm_high) return errs.push_back({p + ".alarm_high", "below_low"});
    if (s.hysteresis < std::max<int64_t>(span / 1000, 1) || (s.has_low && s.alarm_low + s.hysteresis > hi) ||
        (s.has_high && s.alarm_high - s.hysteresis < lo) ||
        (s.has_low && s.has_high && s.hysteresis >= s.alarm_high - s.alarm_low))
        errs.push_back({p + ".alarm_hysteresis", "range"});
}

bool is_item(const cJSON* o, const char* key) {
    const cJSON* it = cJSON_GetObjectItemCaseSensitive(o, key);
    return it != nullptr;
}

}  // namespace

void parse_sensors(const cJSON* root, Config& c, Errors& errs) {
    const cJSON* list = cJSON_GetObjectItemCaseSensitive(root, "sensors");
    if (!list) return;
    if (!cJSON_IsArray(list)) return errs.push_back({"sensors", "type"});
    if (cJSON_GetArraySize(list) > kMaxSensors) return errs.push_back({"sensors", "too_many"});
    size_t i = 0;
    const cJSON* j;
    cJSON_ArrayForEach(j, list) {
        const std::string p = at(i++);
        if (!cJSON_IsObject(j)) {
            errs.push_back({p, "type"});
            continue;
        }
        SensorCfg s;
        parse_sensor(j, p, s, errs);
        c.sensors.push_back(std::move(s));
    }
}

void validate_sensors(const Config& c, const std::set<uint8_t>& modules, Errors& errs) {
    std::set<uint16_t> ids;
    std::set<std::pair<uint8_t, uint8_t>> inputs;
    if (c.sensors.size() > static_cast<size_t>(kMaxSensors)) errs.push_back({"sensors", "too_many"});
    for (size_t i = 0; i < c.sensors.size(); ++i) {
        const SensorCfg& s = c.sensors[i];
        const std::string p = at(i);
        const bool pressure = s.type == SensorType::Pressure;
        if (s.id == 0) errs.push_back({p + ".id", "range"});
        if (!ids.insert(s.id).second) errs.push_back({p + ".id", "duplicate"});
        if (has_control_chars(s.name) || !utf8_valid(s.name)) errs.push_back({p + ".name", "format"});
        if (!modules.count(s.module)) errs.push_back({p + ".module", "unknown_ref"});
        if (s.channel < 1 || s.channel > kRs485ModuleInputs) errs.push_back({p + ".channel", "range"});
        if (!inputs.insert({s.module, s.channel}).second) errs.push_back({p + ".channel", "duplicate"});
        bool scale_ok = true;
        if (pressure) {
            scale_ok = s.v20 - s.v4 >= kMinPressureSpanMbar;
            if (!scale_ok) errs.push_back({p + ".max_mbar", "range"});
        } else {
            const int64_t cap = static_cast<int64_t>(kMaxSensorValue) * sensor_profile(s.type).per_unit;
            for (const auto& [key, v] : {std::pair<const char*, int64_t>{"value_4ma", s.v4}, {"value_20ma", s.v20}, {"offset", s.offset}}) {
                if (v >= -cap && v <= cap) continue;
                errs.push_back({p + "." + key, "range"});
                scale_ok = false;
            }
            if (s.v4 == s.v20) {
                errs.push_back({p + ".value_20ma", "equal_ends"});
                scale_ok = false;
            } else if (s.v20 < s.v4 && s.type != SensorType::GenericLinear) {
                errs.push_back({p + ".value_20ma", "descending"});
                scale_ok = false;
            }
        }
        if (s.type == SensorType::GenericLinear) {
            if (s.unit.empty()) errs.push_back({p + ".unit", "required"});
            else if (s.unit.size() > static_cast<size_t>(kMaxUnitLen)) errs.push_back({p + ".unit", "length"});
            else if (has_control_chars(s.unit) || !utf8_valid(s.unit)) errs.push_back({p + ".unit", "format"});
        }
        if (s.decimals > kMaxSensorDecimals) errs.push_back({p + ".decimals", "range"});
        if (s.filter_s > kMaxSensorFilterS) errs.push_back({p + ".filter_s", "range"});
        if (s.max_age_s < kMinSampleAgeS || s.max_age_s > kMaxSampleAgeS) errs.push_back({p + ".max_age_s", "range"});
        if (scale_ok) validate_alarms(s, p, errs);
        std::set<uint16_t> seen;
        for (uint16_t z : s.zones) {
            if (!c.zone(z)) errs.push_back({p + ".zones", "unknown_ref"});
            else if (!seen.insert(z).second) errs.push_back({p + ".zones", "duplicate"});
            else continue;
            break;
        }
    }
}

// Settings left at their defaults are not written: a pressure sensor of 0.6.0-rc.4 stays byte for byte the same, and a
// full configuration still fits the storage.
void add_sensors(cJSON* root, const Config& c) {
    jadd_int(root, "sensor_schema", kSensorSchema);
    cJSON* list = cJSON_AddArrayToObject(root, "sensors");
    for (const SensorCfg& s : c.sensors) {
        const SensorProfile& prof = sensor_profile(s.type);
        const auto units = [&s](int64_t counts) { return counts_to_units(s.type, counts); };
        cJSON* o = cJSON_CreateObject();
        jadd_int(o, "id", s.id);
        jadd_str(o, "name", s.name);
        jadd_bool(o, "enabled", s.enabled);
        jadd_str(o, "type", prof.id);
        jadd_int(o, "module", s.module);
        jadd_int(o, "channel", s.channel);
        if (s.type == SensorType::Pressure) {
            jadd_int(o, "min_mbar", s.v4);
            jadd_int(o, "max_mbar", s.v20);
            jadd_int(o, "offset_mbar", s.offset);
        } else {
            jadd_num(o, "value_4ma", units(s.v4));
            jadd_num(o, "value_20ma", units(s.v20));
            jadd_num(o, "offset", units(s.offset));
            jadd_str(o, "unit", s.unit_text());
        }
        if (s.decimals != prof.decimals) jadd_int(o, "decimals", s.decimals);
        if (s.filter_s) jadd_int(o, "filter_s", s.filter_s);
        if (s.max_age_s != kDefaultSampleAgeS) jadd_int(o, "max_age_s", s.max_age_s);
        if (s.has_low) jadd_num(o, "alarm_low", units(s.alarm_low));
        if (s.has_high) jadd_num(o, "alarm_high", units(s.alarm_high));
        if (s.has_low || s.has_high) jadd_num(o, "alarm_hysteresis", units(s.hysteresis));
        if (!s.zones.empty()) {
            cJSON* zs = cJSON_AddArrayToObject(o, "zones");
            for (uint16_t z : s.zones) cJSON_AddItemToArray(zs, cJSON_CreateNumber(z));
        }
        cJSON_AddItemToArray(list, o);
    }
}

bool merge_old_client_sensors(const cJSON* root, const Config& current, Config& next, Errors& errs) {
    const auto drop_unknown_zones = [&next](SensorCfg& s) {
        s.zones.erase(std::remove_if(s.zones.begin(), s.zones.end(), [&next](uint16_t z) { return next.zone(z) == nullptr; }),
                      s.zones.end());
    };
    if (!is_item(root, "flow")) next.flow = current.flow;
    const cJSON* list = cJSON_GetObjectItemCaseSensitive(root, "sensors");
    if (!list) {  // the client does not know the section at all; "sensors": [] removes every sensor
        next.sensors = current.sensors;
        for (SensorCfg& s : next.sensors) drop_unknown_zones(s);
        if (!is_item(root, "rs485")) next.rs485 = current.rs485;
        return true;
    }
    const cJSON* schema = cJSON_GetObjectItemCaseSensitive(root, "sensor_schema");
    if (cJSON_IsNumber(schema) && schema->valuedouble >= kSensorSchema) return true;
    for (const SensorCfg& cur : current.sensors) {
        size_t i = 0;
        while (i < next.sensors.size() && next.sensors[i].id != cur.id) ++i;
        const bool kept = i < next.sensors.size() && next.sensors[i].type == cur.type;
        if (!kept && cur.type != SensorType::Pressure) {
            errs.push_back({"sensors", "old_client"});
            return false;
        }
        if (!kept) continue;
        SensorCfg& s = next.sensors[i];
        const cJSON* j = cJSON_GetArrayItem(list, static_cast<int>(i));
        if (!is_item(j, "decimals")) s.decimals = cur.decimals;
        if (!is_item(j, "filter_s")) s.filter_s = cur.filter_s;
        if (!is_item(j, "max_age_s")) s.max_age_s = cur.max_age_s;
        if (!is_item(j, "alarm_low") && !is_item(j, "alarm_high")) {
            s.has_low = cur.has_low;
            s.has_high = cur.has_high;
            s.alarm_low = cur.alarm_low;
            s.alarm_high = cur.alarm_high;
            s.hysteresis = cur.hysteresis;
        }
        if (!is_item(j, "zones")) {
            s.zones = cur.zones;
            drop_unknown_zones(s);
        }
    }
    return true;
}

}  // namespace gc
