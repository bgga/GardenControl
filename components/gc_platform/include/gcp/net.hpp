#pragma once

#include <string>

#include "gc/display.hpp"

namespace gcp {

struct App;

// Starts Ethernet (W5500), SNTP, HTTP server and MQTT according to the active configuration.
// Network failures never affect the engine task; they are reported as alarms/diagnostics.
void net_start(App& a);
// Persist scheduler dedupe state from the engine task without blocking it (written by a service task).
void net_schedule_persist(const std::string& s);
// Same for the power-loss record (ADR-040): mode and watering progress, key "pl_state".
void net_power_persist(const std::string& s);
// Usage counters record (ADR-043), written by the service task (key "op_counters").
void net_usage_persist(const std::string& s);
// For the status display: address and MQTT state. Never waits for a network operation.
gc::DisplayNet net_display_info();
std::string net_firmware_version();

}  // namespace gcp
