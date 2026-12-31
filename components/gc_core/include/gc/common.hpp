// Common types, limits and stable string codes for the portable GardenControl core.
// This header must not depend on ESP-IDF.
#pragma once

#include <cstdint>
#include <cstddef>
#include <string>

namespace gc {

// ---- Capacity limits (compile-time, bounded memory) ----
constexpr int kMaxOutputs = 32;          // addressable outputs across all drivers
constexpr int kMaxInputs = 16;           // digital inputs
constexpr int kMaxZones = 32;
constexpr int kMaxPrograms = 16;
constexpr int kMinRainDelayS = 10;
constexpr int kMaxRainDelayS = 600;
constexpr int kMaxRs485Modules = 8;
constexpr int kMaxRs485Address = 247;    // highest Modbus slave address
constexpr int kRs485FactoryAddress = 1;  // new modules answer here: never given to a module, kept free (ADR-056)
constexpr int kRs485ModuleInputs = 8;    // inputs of an analog input module
constexpr int kMaxSensors = 16;          // analog sensors on RS485 modules: two full modules (ADR-057)
constexpr int kMinPressureMbar = -1000;  // vacuum
constexpr int kMaxPressureMbar = 100000;     // 100 bar
constexpr int kMinPressureSpanMbar = 100;
constexpr int kMaxPressureOffsetMbar = 1000;
constexpr int kMaxSensorValue = 1000000;  // scale ends, correction and alarm limits, in presentation units
constexpr int kMaxSensorDecimals = 4;
constexpr int kMaxUnitLen = 16;           // bytes (UTF-8), unit of a user-defined transmitter
constexpr uint32_t kMaxSensorFilterS = 600;
constexpr uint32_t kMinSampleAgeS = 2;
constexpr uint32_t kMaxSampleAgeS = 3600;
constexpr uint32_t kDefaultSampleAgeS = 15;
// Pulse flow meter (ADR-063).
constexpr double kMinPulsesPerLitre = 1;
constexpr double kMaxPulsesPerLitre = 100000;
constexpr double kMaxFlowOffsetHz = 100;
constexpr int kMaxStepsPerProgram = 32;
constexpr int kMaxStartTimes = 8;
constexpr int kMaxQueue = 32;            // queued run items (zone steps)
constexpr int kMaxNameLen = 32;          // bytes (UTF-8)
constexpr int kMaxDescLen = 96;          // bytes (UTF-8)
constexpr int kMaxConfigJson = 24 * 1024;
constexpr int kMaxId = 999;

// ---- Hard safety bounds for configurable limits (seconds) ----
constexpr uint32_t kHardZoneMaxS = 7200;      // no zone may ever exceed 2 h
constexpr uint32_t kHardCycleMaxS = 14400;    // no busy period may exceed 4 h
constexpr uint32_t kHardGapMaxS = 600;
constexpr uint32_t kHardServiceMaxS = 600;
constexpr uint32_t kHardMasterDelayMaxS = 30;

// Conservative defaults (SAFETY.md).
constexpr uint32_t kDefaultZoneS = 900;       // 15 min
constexpr uint32_t kDefaultZoneMaxS = 1800;   // 30 min
constexpr uint32_t kDefaultCycleMaxS = 7200;  // 120 min
constexpr uint32_t kDefaultGapS = 2;
constexpr uint32_t kDefaultServiceMaxS = 120;

// Power-loss policy (ADR-040): how late an interrupted run may still be resumed (minutes).
constexpr uint32_t kDefaultResumeWindowMin = 60;
constexpr uint32_t kMinResumeWindowMin = 5;
constexpr uint32_t kHardResumeWindowMaxMin = 240;

// Service-mode quick test (ADR-041): every enabled zone in turn, this long by default.
constexpr uint32_t kDefaultServiceTestS = 10;

// Cycle & Soak (ADR-042): a zone waters in cycles of at most cycle_s with at least soak_s between them.
constexpr uint32_t kMinCycleS = 60;
constexpr uint32_t kMinSoakS = 60;
constexpr uint32_t kHardSoakMaxS = 14400;  // 4 h

// Watering-day rules (ADR-047) and watering time adjustment (ADR-048).
constexpr int kMinIntervalDays = 2;
constexpr int kMaxIntervalDays = 30;
constexpr int kMaxAdjustPct = 200;

enum class Mode : uint8_t { Disarmed, Auto, Manual, Service, Fault };
// Soak: a program run waits for the soak time of its zones (Cycle & Soak, ADR-042); everything is closed.
enum class Phase : uint8_t { Idle, PreOpen, Watering, Gap, PostClose, Soak };
enum class OutState : uint8_t { Off, On, Unknown };
enum class Origin : uint8_t { Web, Mqtt, Schedule, Input, Console, System };
enum class HalStatus : uint8_t { Ok, Error, Timeout, NotAvailable };
enum class Severity : uint8_t { Info, Warning, Critical };

// Stable error codes used by API/MQTT/UI (UI translates the string code).
enum class Err : uint8_t {
    Ok,
    Disarmed,
    Fault,
    Busy,
    NotFound,
    ZoneDisabled,
    ProgramDisabled,
    InvalidDuration,
    AlreadyActive,
    QueueFull,
    CycleLimit,
    OutputUnavailable,
    OutputUnknown,
    HalError,
    InvalidMode,
    AlarmsPending,
    OutputsNotOff,
    InvalidConfig,
    RevisionConflict,
    NotAllowed,
    Timeout,
    Internal,
    ProgramEmpty,
    StaleCommand,
    RateLimited,
    Unauthorized,
    BadRequest,
    StorageError,
    StopInputActive,
    CancelledByStop,
    MustDisarm,   // the operation needs a disarmed controller (firmware update)
    Maintenance,  // firmware update in progress (docs/API.md "Aktualizacja firmware")
    ServiceModeRequired,  // the quick test runs only in service mode (ADR-041)
    NoZones,              // nothing to test: no enabled zone
};

const char* to_string(Mode m);
const char* to_string(Phase p);
const char* to_string(OutState s);
const char* to_string(Origin o);
const char* to_string(HalStatus s);
const char* to_string(Severity s);
const char* to_string(Err e);
bool parse_mode(const std::string& s, Mode& out);

inline bool is_armed(Mode m) { return m == Mode::Auto || m == Mode::Manual || m == Mode::Service; }

// Wall-clock (calendar) time. Only used for scheduling and history, never for deadlines.
struct WallTime {
    bool valid = false;
    int64_t utc = 0;  // unix seconds
};

// Reference to a physical or simulated output channel. Channel is 1-based (matches labels).
struct OutputRef {
    std::string driver;
    uint8_t channel = 0;
    bool empty() const { return driver.empty() || channel == 0; }
    bool operator==(const OutputRef& o) const { return driver == o.driver && channel == o.channel; }
    bool operator!=(const OutputRef& o) const { return !(*this == o); }
    std::string str() const;
};

}  // namespace gc
