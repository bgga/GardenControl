#include "gc/common.hpp"

namespace gc {

const char* to_string(Mode m) {
    switch (m) {
        case Mode::Disarmed: return "disarmed";
        case Mode::Auto: return "auto";
        case Mode::Manual: return "manual";
        case Mode::Service: return "service";
        case Mode::Fault: return "fault";
    }
    return "unknown";
}

const char* to_string(Phase p) {
    switch (p) {
        case Phase::Idle: return "idle";
        case Phase::PreOpen: return "preopen";
        case Phase::Watering: return "watering";
        case Phase::Gap: return "gap";
        case Phase::PostClose: return "postclose";
        case Phase::Soak: return "soak";
    }
    return "unknown";
}

const char* to_string(OutState s) {
    switch (s) {
        case OutState::Off: return "off";
        case OutState::On: return "on";
        case OutState::Unknown: return "unknown";
    }
    return "unknown";
}

const char* to_string(Origin o) {
    switch (o) {
        case Origin::Web: return "web";
        case Origin::Mqtt: return "mqtt";
        case Origin::Schedule: return "schedule";
        case Origin::Input: return "input";
        case Origin::Console: return "console";
        case Origin::System: return "system";
    }
    return "unknown";
}

const char* to_string(HalStatus s) {
    switch (s) {
        case HalStatus::Ok: return "ok";
        case HalStatus::Error: return "error";
        case HalStatus::Timeout: return "timeout";
        case HalStatus::NotAvailable: return "not_available";
    }
    return "unknown";
}

const char* to_string(Severity s) {
    switch (s) {
        case Severity::Info: return "info";
        case Severity::Warning: return "warning";
        case Severity::Critical: return "critical";
    }
    return "unknown";
}

const char* to_string(Err e) {
    switch (e) {
        case Err::Ok: return "ok";
        case Err::Disarmed: return "disarmed";
        case Err::Fault: return "fault";
        case Err::Busy: return "busy";
        case Err::NotFound: return "not_found";
        case Err::ZoneDisabled: return "zone_disabled";
        case Err::ProgramDisabled: return "program_disabled";
        case Err::InvalidDuration: return "invalid_duration";
        case Err::AlreadyActive: return "already_active";
        case Err::QueueFull: return "queue_full";
        case Err::CycleLimit: return "cycle_limit";
        case Err::OutputUnavailable: return "output_unavailable";
        case Err::OutputUnknown: return "output_unknown";
        case Err::HalError: return "hal_error";
        case Err::InvalidMode: return "invalid_mode";
        case Err::AlarmsPending: return "alarms_pending";
        case Err::OutputsNotOff: return "outputs_not_off";
        case Err::InvalidConfig: return "invalid_config";
        case Err::RevisionConflict: return "revision_conflict";
        case Err::NotAllowed: return "not_allowed";
        case Err::Timeout: return "timeout";
        case Err::Internal: return "internal";
        case Err::ProgramEmpty: return "program_empty";
        case Err::StaleCommand: return "stale_command";
        case Err::RateLimited: return "rate_limited";
        case Err::Unauthorized: return "unauthorized";
        case Err::BadRequest: return "bad_request";
        case Err::StorageError: return "storage_error";
        case Err::ConfigInvalidState: return "config_invalid_state";
        case Err::StopInputActive: return "stop_input_active";
        case Err::CancelledByStop: return "cancelled_by_stop";
        case Err::MustDisarm: return "must_disarm";
        case Err::Maintenance: return "maintenance";
        case Err::ServiceModeRequired: return "service_mode_required";
        case Err::NoZones: return "no_zones";
    }
    return "unknown";
}

bool parse_mode(const std::string& s, Mode& out) {
    if (s == "disarmed") { out = Mode::Disarmed; return true; }
    if (s == "auto") { out = Mode::Auto; return true; }
    if (s == "manual") { out = Mode::Manual; return true; }
    if (s == "service") { out = Mode::Service; return true; }
    return false;  // "fault" cannot be requested
}

std::string OutputRef::str() const {
    return driver + ":" + std::to_string(channel);
}

}  // namespace gc
