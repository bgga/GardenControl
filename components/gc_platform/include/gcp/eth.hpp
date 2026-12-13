#pragma once

#include <string>

#include "esp_err.h"
#include "gc/config.hpp"

namespace gcp {

struct EthStatus {
    bool started = false;
    bool link_up = false;
    bool has_ip = false;
    std::string ip;
    std::string mac;
    uint32_t link_changes = 0;
};

// Initialise W5500 on SPI2 and start the interface. dhcp=false uses `net` static settings.
esp_err_t eth_start(bool dhcp, const gc::NetworkCfg* net = nullptr);
EthStatus eth_status();
// Prefer Ethernet for the default route when Wi-Fi also runs (station default priority is higher).
void eth_prefer_route();

}  // namespace gcp
