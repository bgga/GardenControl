// Boot-time configuration loading shared by the firmware and the simulator.
#pragma once

#include <string>

#include "gc/config.hpp"
#include "gc/controller.hpp"
#include "gc/storage.hpp"

namespace gc {

struct ConfigBootResult {
    ConfigPtr cfg;                          // never null
    ConfigStore::Load load = ConfigStore::Load::Empty;
    std::string error;                      // first validation error of a rejected stored config
};

// Loads and validates the stored configuration (sets bi.config_loaded / bi.config_corrupt). Without a
// usable stored configuration it returns the safe default configuration with a revision that continues
// after the highest revision found in storage, so the next save always becomes the newest slot (a newer
// slot that fails validation must not shadow later saves).
ConfigBootResult load_boot_config(ConfigStore& store, const Inventory& inv, BootInfo& bi);

}  // namespace gc
