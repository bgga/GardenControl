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
};

// Remaining seconds (rounded up) of the current zone; 0 if none.
uint32_t remaining_s(const StatusSnapshot& s, uint64_t now_ms);

Json device_json(const DeviceInfo& d);
Json status_json(const StatusSnapshot& s, uint64_t now_ms, const DeviceInfo& d);
Json zones_json(const StatusSnapshot& s, uint64_t now_ms);
Json programs_json(const StatusSnapshot& s);
Json alarms_json(const StatusSnapshot& s);
Json alarm_json(const Alarm& a);
Json event_json(const Event& e);

}  // namespace gc
