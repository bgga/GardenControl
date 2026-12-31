// Configuration model, defaults, JSON (de)serialization and validation.
// Secrets (passwords) are never part of Config.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "gc/common.hpp"
#include "gc/json.hpp"
#include "gc/sensor_profiles.hpp"
#include "gc/tz.hpp"

namespace gc {

constexpr uint32_t kSchemaVersion = 1;

enum class ZoneType : uint8_t { Sprinkler, Drip, Other };
// Stop: a (debounced) activation triggers STOP ALL; arming is refused while it is active or unreadable.
// Arm: holding the button (kArmHoldMs) arms the automatic mode, with the checks of a panel arm (ADR-045).
enum class InputFunction : uint8_t { None, Rain, Stop, Arm };
// Which local days a program starts on (ADR-047). Odd/Even: day of the month, so the 31st is followed by another
// odd day. Interval: every interval_days days counted from interval_start.
enum class DayRule : uint8_t { Weekdays, Interval, Odd, Even };

const char* to_string(ZoneType t);
const char* to_string(InputFunction f);
const char* to_string(DayRule r);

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
    int32_t adjust_pct = 100;  // program runs only, 0..200 %; multiplied with the other adjustments (ADR-048)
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
    DayRule day_rule = DayRule::Weekdays;
    uint8_t weekdays = 0;                // bit0 = Monday .. bit6 = Sunday (DayRule::Weekdays)
    uint8_t interval_days = kMinIntervalDays;  // DayRule::Interval
    int32_t interval_start = 0;          // first watering day, days since epoch (0 = not set)
    // Part of the year the schedule runs in, every year, both days included: month * 100 + day, 0 = whole year.
    // from > to spans the new year. Manual starts ignore it.
    uint16_t season_from = 0;
    uint16_t season_to = 0;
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

// Rain during a running scheduled program (ADR-053). Scheduled starts are skipped in the rain regardless of this.
// On by default, also for older configurations without the section.
struct RainCfg {
    bool interrupt = true;   // end the run when the rain input stays active for delay_s
    uint16_t delay_s = 60;   // shorter activations (a sprinkler splashing the sensor) are ignored
};

// Adjustment by calendar month (ADR-048), e.g. 60 % in April and 120 % in July. Off by default.
struct MonthlyAdjustCfg {
    bool enabled = false;
    std::array<uint8_t, 12> pct{{100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100}};  // 0..200 %
};

// RS485 field bus (ADR-052): the controller is the only Modbus RTU master and only reads the modules listed here.
// Informational: never part of the safety path, never blocks the engine. Off by default; missing in older
// configurations => these defaults.
enum class Rs485Parity : uint8_t { None, Even, Odd };
enum class Rs485ModuleType : uint8_t { Analog8 };  // Waveshare Modbus RTU Analog Input 8CH (SKU 25821)
const char* to_string(Rs485Parity p);
const char* to_string(Rs485ModuleType t);

struct Rs485ModuleCfg {
    uint8_t address = 0;  // Modbus address 1..247, unique on the bus
    std::string name;
    Rs485ModuleType type = Rs485ModuleType::Analog8;
    bool enabled = true;
};

struct Rs485Cfg {
    bool enabled = false;
    uint32_t baud = 9600;  // 8 data bits, 1 stop bit; every device on the bus uses the same settings
    Rs485Parity parity = Rs485Parity::None;
    std::vector<Rs485ModuleCfg> modules;
};
bool rs485_baud_supported(uint32_t baud);

// Linear 4-20 mA transmitter on an input of an RS485 module (ADR-054, ADR-057). Informational, like the bus: nothing in
// the irrigation logic reads it. None by default; missing in older configurations => none.
struct SensorCfg {
    uint16_t id = 0;
    std::string name;
    bool enabled = true;
    SensorType type = SensorType::Pressure;
    uint8_t module = 0;   // address of a module listed in rs485.modules
    uint8_t channel = 0;  // input of the module, 1-based
    // The scale, in counts of the profile (gc/sensor_profiles.hpp): millibars for the pressure, millionths of the unit
    // for the rest. The JSON has one notation per type: min_mbar, max_mbar and offset_mbar, or value_4ma, value_20ma and
    // offset in the presentation unit.
    int64_t v4 = 0;
    int64_t v20 = 16000;
    int64_t offset = 0;   // added to every reading
    std::string unit;     // GenericLinear only, the other types have a fixed unit
    uint8_t decimals = 2;  // presentation only, readings are never rounded to it
    uint16_t filter_s = 0;  // time constant of the smoothing, 0 = off
    uint16_t max_age_s = kDefaultSampleAgeS;  // an older sample is no measurement
    bool has_low = false, has_high = false;   // information alarms (warnings, they never block anything)
    int64_t alarm_low = 0, alarm_high = 0, hysteresis = 0;  // counts
    std::vector<uint16_t> zones;  // zones the sensor belongs to: a description for people, no effect on watering

    const char* unit_text() const {
        const char* u = sensor_profile(type).unit;
        return u ? u : unit.c_str();
    }
};
// Notation of `sensors` in the configuration JSON, sent as "sensor_schema". A client that returns it knows every field
// and type; without it a PUT may not drop what the client cannot know (merge_old_client_sensors).
constexpr int kSensorSchema = 2;

// Pulse flow meter on a digital input (ADR-063). Informational, like the sensors; off by default, missing in older
// configurations => these defaults. The pulse rate is F [Hz] = pulses_per_litre / 60 * Q [l/min] + offset_hz.
struct FlowCfg {
    bool enabled = false;
    uint8_t input = 0;              // digital input, 1-based; it must not have a function of its own
    double pulses_per_litre = 480;  // YF-B10, by its manufacturer: F = 8 * Q - 4
    double offset_hz = -4;
};

// Status display at the controller (ADR-061): 128x64 OLED on its own I2C bus. Informational only, off by default; missing
// in older configurations => these defaults.
enum class DisplayChip : uint8_t { Sh1106, Ssd1306 };
enum class DisplayWatering : uint8_t { Time, Queue, Alternate };
enum class DisplayPage : uint8_t { Next, Sensor, Upcoming, Clock, Info, Sensors, Zones, Last, Inputs, Adjust };
constexpr size_t kDisplayPages = 10;
const char* to_string(DisplayChip c);
const char* to_string(DisplayWatering w);
const char* to_string(DisplayPage p);

struct DisplayPageCfg {
    DisplayPage page = DisplayPage::Next;
    bool enabled = false;
};

struct DisplayCfg {
    bool enabled = false;
    DisplayChip chip = DisplayChip::Sh1106;
    uint8_t address = 0;          // 0x3C or 0x3D, 0 = find it
    bool rotate = false;          // turned by 180 degrees
    uint8_t brightness_pct = 60;  // 1..100
    uint8_t night_pct = 5;        // 0..100 in the quiet hours of `signals`
    bool night_dim = true;
    uint8_t page_s = 8;           // time of one screen, 3..60
    uint8_t off_min = 5;          // screen off when nothing happens (burn-in), 0 = never
    DisplayWatering watering = DisplayWatering::Time;
    bool soak = true;             // screens shown on events; an alarm cannot be switched off
    bool rain = true;
    bool disarmed = true;
    uint16_t sensor = 0;          // of the chart screen, 0 = the first enabled one
    // Idle screens in their order, every page exactly once.
    std::array<DisplayPageCfg, kDisplayPages> pages{{{DisplayPage::Next, true}, {DisplayPage::Sensor, true},
        {DisplayPage::Upcoming, true}, {DisplayPage::Clock, true}, {DisplayPage::Info, true}, {DisplayPage::Sensors, false},
        {DisplayPage::Zones, false}, {DisplayPage::Last, false}, {DisplayPage::Inputs, false}, {DisplayPage::Adjust, false}}};
};

struct Config {
    uint32_t schema_version = kSchemaVersion;
    uint32_t revision = 0;
    std::string device_name = "GardenControl";
    std::string language = "pl";
    int32_t adjust_pct = 100;  // global adjustment 0..200 %
    MonthlyAdjustCfg adjust_monthly;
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
    RainCfg rain;
    Rs485Cfg rs485;
    std::vector<SensorCfg> sensors;
    FlowCfg flow;
    DisplayCfg display;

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
// Combined adjustment (ADR-048) in millionths (1 000 000 = 100 %): global x month x zone. month = 1..12 local;
// 0 = clock unknown, the month then counts as 100 %.
uint32_t adjust_ppm(const Config& c, const Zone& z, int month);
// The month with the highest percentage (0 when the table is off): the budget below must hold in every month.
int highest_adjust_month(const Config& c);
// Step duration after the adjustment, clamped to the zone maximum (0 = step skipped).
uint32_t adjusted_step_seconds(const Config& c, const Zone& z, uint32_t duration_s, int month);
// Worst-case busy time of one program run from idle (steps adjusted for the highest month and split into their
// cycles, gaps between all of them, master lead/lag). Soak waits are not deducted: with interleaving the run may
// never pause.
uint64_t program_run_seconds(const Config& c, const Program& p);
// Cycle & Soak (ADR-042): cycles a step of `duration_s` (already adjusted) takes on zone z (1 = not split), and
// the length of cycle k (1-based) of n: equal parts, the first (duration_s % n) cycles one second longer.
uint32_t step_cycles(const Zone& z, uint32_t duration_s);
uint32_t cycle_seconds(uint32_t duration_s, uint32_t n, uint32_t k);
// Queue items one run of the program takes in the highest month (every cycle of every step that would run).
size_t program_run_items(const Config& c, const Program& p);

// Parse JSON text into a Config (structural checks). Returns false and fills errs on failure.
bool config_from_json(const cJSON* root, Config& out, Errors& errs);
bool config_from_text(const std::string& text, Config& out, Errors& errs);
// Semantic validation against hardware inventory and safety bounds.
bool validate_config(const Config& c, const Inventory& inv, Errors& errs);
// A configuration written by a client that may be older than the controller (PUT config): keeps from `current` the
// sections and sensor fields the client does not know. Returns false, with an error, when the request would drop or
// replace a sensor of a type such a client cannot show.
bool merge_old_client_sensors(const cJSON* root, const Config& current, Config& next, Errors& errs);
// Serialize (never contains secrets).
Json config_to_json(const Config& c);

// The inputs as switches: the one that counts the pulses of the flow meter is disabled, so that its pulses are no input
// changes (each of them would be an entry in the flash history).
std::vector<InputCfg> switch_inputs(const Config& c);

std::string weekdays_to_string(uint8_t mask);  // e.g. "1111100"

}  // namespace gc
