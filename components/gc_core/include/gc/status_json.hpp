// Serialisation of controller snapshots and events for the REST API, UI and MQTT.
#pragma once

#include <string>

#include "gc/controller.hpp"
#include "gc/events.hpp"
#include "gc/json.hpp"

namespace gc {

struct DeviceInfo {
    std::string device_id;        // stable, derived from MAC (device) or fixed (simulator)
    std::string fw_version;
    std::string build;            // build id / date
    std::string board;            // board profile id
    bool simulated = false;
    std::string hw_status = "UNVERIFIED_HARDWARE";
    std::string hil_report;       // HIL_VALIDATED: version of the HIL report that covers this build (ADR-037)
};

// Server <-> controller link protocol version (docs/PROTOCOL.md). Firmware 0.2.0 = 0 (implicit).
constexpr int kLinkProto = 1;
// Adds "proto" and "caps" (link capabilities) to a JSON object (GET info, MQTT meta).
void add_link_info(cJSON* o);

// A run of the program is under way: its zone is opening or watering, or the run pauses between its zones
// (gap, master lag, Cycle & Soak wait) with its next item at the front of the queue.
bool program_in_progress(const StatusSnapshot& s, uint16_t program_id);
// Remaining seconds (rounded up) of the current zone; 0 if none.
uint32_t remaining_s(const StatusSnapshot& s, uint64_t now_ms);

Json device_json(const DeviceInfo& d);
Json status_json(const StatusSnapshot& s, uint64_t now_ms, const DeviceInfo& d);
Json zones_json(const StatusSnapshot& s, uint64_t now_ms);
Json programs_json(const StatusSnapshot& s);
Json alarms_json(const StatusSnapshot& s);
Json alarm_json(const Alarm& a);
// Usage counters (ADR-043): outputs in channel order, zones in configuration order; running time included.
Json usage_json(const StatusSnapshot& s, uint64_t now_ms);
Json event_json(const Event& e);

}  // namespace gc
