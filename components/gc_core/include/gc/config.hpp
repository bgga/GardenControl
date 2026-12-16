// Configuration model, defaults, JSON (de)serialization and validation.
// Secrets (passwords) are never part of Config.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "gc/common.hpp"
#include "gc/json.hpp"
#include "gc/tz.hpp"

namespace gc {

constexpr uint32_t kSchemaVersion = 1;

enum class ZoneType : uint8_t { Sprinkler, Drip, Other };
// Stop: a (debounced) activation triggers STOP ALL; arming is refused while it is active or unreadable.
// Arm: holding the button (kArmHoldMs) arms the automatic mode, with the checks of a panel arm (ADR-045).
enum class InputFunction : uint8_t { None, Rain, Stop, Arm };

const char* to_string(ZoneType t);
const char* to_string(InputFunction f);

struct Zone {
    uint16_t id = 0;
    std::string name;
    std::string description;
    ZoneType type = ZoneType::Sprinkler;
    OutputRef output;
    bool enabled = true;
    uint32_t default_s = kDefaultZoneS;
    uint32_t max_s = kDefaultZoneMaxS;
    // Cycle & Soak (ADR-042), program runs only: water at most cycle_s at a time (0 = off), then let it soak
    // for at least soak_s before the next cycle of this zone.
    uint32_t cycle_s = 0;
    uint32_t soak_s = 0;
};

struct ProgramStep {
    uint16_t zone_id = 0;
    uint32_t duration_s = 0;
};

struct Program {
    uint16_t id = 0;
    std::string name;
    bool enabled = false;
    std::vector<ProgramStep> steps;
    uint8_t weekdays = 0;                // bit0 = Monday .. bit6 = Sunday
    std::vector<uint16_t> start_minutes;  // minutes after local midnight, sorted, unique
    bool interleave = true;               // Cycle & Soak: water other zones while one soaks (ADR-042)
};

struct Limits {
    uint32_t zone_max_s = kDefaultZoneMaxS;     // upper bound for every zone's max_s
    uint32_t cycle_max_s = kDefaultCycleMaxS;   // continuous busy period limit
    uint32_t gap_s = kDefaultGapS;              // pause between zones (break-before-make)
    uint32_t service_max_s = kDefaultServiceMaxS;
};

struct MasterValve {
    bool enabled = false;
    OutputRef output;
    uint32_t lead_s = 1;  // master opens this long before the zone
    uint32_t lag_s = 1;   // master closes this long after the last zone
};

struct InputCfg {
    uint8_t channel = 0;  // 1-based
    std::string name;
    bool enabled = true;
    bool invert = false;  // true for NC contacts
    uint16_t debounce_ms = 50;
    InputFunction function = InputFunction::None;
};

struct NetworkCfg {
    std::string hostname = "gardencontrol";
    bool dhcp = true;  // Ethernet; Wi-Fi always uses DHCP
    std::string ip, netmask, gateway, dns;
    // Links (from 0.4.0, ADR-033): "ethernet" (default), "wifi" or "both" (Ethernet preferred for the default route).
    std::string mode = "ethernet";
    std::string wifi_ssid;  // WPA2/WPA3 only; the password is a write-only secret (POST secrets/wifi)
};
bool network_uses_ethernet(const NetworkCfg& n);
bool network_uses_wifi(const NetworkCfg& n);

struct MqttCfg {
    bool enabled = false;
    std::string host;
    uint16_t port = 1883;
    std::string username;
    std::string client_id;           // empty = derived from device id
    std::string base_topic = "gardencontrol";
    bool discovery = true;
    std::string discovery_prefix = "homeassistant";
    bool allow_arm = false;          // arming via MQTT disabled by default (ADR-010)
};

struct TimeCfg {
    std::string tz_name = "Europe/Warsaw";
    std::string tz_posix = "CET-1CEST,M3.5.0,M10.5.0/3";
    bool sntp_enabled = true;
    std::string sntp_server = "pool.ntp.org";
};

// Local signalling: status RGB LED and buzzer (docs/API.md "signals", ADR-030). Informational only: never part
// of the safety path, never blocks the engine. Missing in older configurations => these defaults.
struct SignalsCfg {
    bool led_enabled = true;
    uint8_t led_brightness_pct = 15;   // 1..100 (WS2812 LEDs are very bright at full scale)
    uint8_t led_night_pct = 3;         // 0..100 during quiet hours (0 = LED off at night)
    bool led_breathe = false;          // calm states (standby, automatic, watering) pulse slowly instead of steady
    bool buzzer_enabled = true;
    bool beep_stop = true;             // confirm STOP ALL (also during quiet hours: somebody is there)
    bool beep_arm = true;              // arm button: armed or refused (also during quiet hours, as above)
    bool beep_fault = true;            // FAULT / unacknowledged critical alarm (muted during quiet hours)
    bool beep_watering = false;        // start/end of watering (muted during quiet hours)
    bool quiet_enabled = true;
    uint16_t quiet_start_min = 22 * 60;  // local time, minutes after midnight
    uint16_t quiet_end_min = 7 * 60;
};

// Behaviour after a power loss (ADR-040, SAFETY.md). Off by default: the controller then starts disarmed after
// every reset, as before 0.5.0. Missing in older configurations => these defaults.
struct PowerLossCfg {
    bool rearm = false;   // restore auto/manual mode after a power-on or brownout reset
    bool resume = false;  // finish the watering run the reset interrupted (requires rearm)
    uint16_t resume_window_min = kDefaultResumeWindowMin;  // latest resume, counted from the interruption
};

struct Config {
    uint32_t schema_version = kSchemaVersion;
    uint32_t revision = 0;
    std::string device_name = "GardenControl";
    std::string language = "pl";
    int32_t adjust_pct = 100;  // global seasonal adjustment 0..200 %
    TimeCfg time;
    NetworkCfg network;
    MqttCfg mqtt;
    Limits limits;
    MasterValve master;
    std::vector<Zone> zones;
    std::vector<Program> programs;
    std::vector<InputCfg> inputs;
    SignalsCfg signals;
    PowerLossCfg power_loss;

    const Zone* zone(uint16_t id) const;
    const Program* program(uint16_t id) const;
};

using ConfigPtr = std::shared_ptr<const Config>;

// What the platform can actually drive. Validation rejects references to anything else.
struct OutputDriverInfo {
    std::string id;
    uint8_t channels = 0;
    bool simulated = false;
    bool remote = false;  // field-bus outputs (Modbus): zones on them need a local master valve
};

struct Inventory {
    std::vector<OutputDriverInfo> outputs;
    uint8_t inputs = 0;
    bool has_output(const OutputRef& r) const;
};

// Safe factory defaults: no zones, no programs (nothing can water), inputs listed but inert.
Config default_config(const Inventory& inv);
// Step duration after the percentage adjustment, clamped to the zone maximum (0 = step skipped).
uint32_t adjusted_step_seconds(const Config& c, const Zone& z, uint32_t duration_s);
// Worst-case busy time of one program run from idle (adjusted steps split into their cycles, gaps between all
// of them, master lead/lag). Soak waits are not deducted: with interleaving the run may never pause.
uint64_t program_run_seconds(const Config& c, const Program& p);
// Cycle & Soak (ADR-042): cycles a step of `duration_s` (already adjusted) takes on zone z (1 = not split), and
// the length of cycle k (1-based) of n: equal parts, the first (duration_s % n) cycles one second longer.
uint32_t step_cycles(const Zone& z, uint32_t duration_s);
uint32_t cycle_seconds(uint32_t duration_s, uint32_t n, uint32_t k);
// Queue items one run of the program takes (every cycle of every step that would run).
size_t program_run_items(const Config& c, const Program& p);

// Parse JSON text into a Config (structural checks). Returns false and fills errs on failure.
bool config_from_json(const cJSON* root, Config& out, Errors& errs);
bool config_from_text(const std::string& text, Config& out, Errors& errs);
// Semantic validation against hardware inventory and safety bounds.
bool validate_config(const Config& c, const Inventory& inv, Errors& errs);
// Serialize (never contains secrets).
Json config_to_json(const Config& c);

std::string weekdays_to_string(uint8_t mask);  // e.g. "1111100"

}  // namespace gc
