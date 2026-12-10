// Temporary: network bring-up is implemented in net.cpp once the API/MQTT core modules exist.
#include "esp_log.h"
#include "gcp/net.hpp"

namespace gcp {

void net_start(App&) { ESP_LOGW("gc.net", "network not implemented in this build"); }

}  // namespace gcp
