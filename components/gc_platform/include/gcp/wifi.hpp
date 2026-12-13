// Wi-Fi station link (ADR-033): WPA2/WPA3 only, DHCP, reconnects with backoff. Informational status only; the
// controller works without any network.
#pragma once

#include <cstdint>
#include <string>

#include "esp_err.h"

namespace gcp {

struct WifiStatus {
    bool started = false;
    bool connected = false;  // associated with the access point
    bool has_ip = false;
    std::string ip;
    std::string ssid;
    int8_t rssi = 0;  // dBm, valid while connected
    uint8_t channel = 0;
    uint32_t reconnects = 0;
    uint16_t last_reason = 0;  // last disconnect reason (wifi_err_reason_t)
};

// Start the station. password must be 8-63 characters or 64 hex digits (open networks are refused).
esp_err_t wifi_start(const std::string& ssid, const std::string& password, const std::string& hostname);
WifiStatus wifi_status();

}  // namespace gcp
