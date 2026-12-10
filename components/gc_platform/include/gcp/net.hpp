#pragma once

#include <string>

namespace gcp {

struct App;

// Starts Ethernet (W5500), SNTP, HTTP server and MQTT according to the active configuration.
// Network failures never affect the engine task; they are reported as alarms/diagnostics.
void net_start(App& a);
// Persist scheduler dedupe state from the engine task without blocking it (written by a service task).
void net_schedule_persist(const std::string& s);

}  // namespace gcp
