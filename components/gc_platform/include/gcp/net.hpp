#pragma once

namespace gcp {

struct App;

// Starts Ethernet (W5500), SNTP, HTTP server and MQTT according to the active configuration.
// Network failures never affect the engine task; they are reported as alarms/diagnostics.
void net_start(App& a);

}  // namespace gcp
