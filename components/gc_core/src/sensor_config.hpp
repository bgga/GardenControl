// The `sensors` section of the configuration: parsing, validation and serialization (used by config.cpp only).
#pragma once

#include <cstdint>
#include <set>

#include "gc/config.hpp"

namespace gc {

void parse_sensors(const cJSON* root, Config& c, Errors& errs);
void validate_sensors(const Config& c, const std::set<uint8_t>& modules, Errors& errs);
void add_sensors(cJSON* root, const Config& c);

}  // namespace gc
