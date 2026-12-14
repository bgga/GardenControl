// State kept across resets for the power-loss policy (ADR-040): the mode to restore and the watering run that a
// reset interrupted. The engine exports it; the platform writes it outside the engine thread (key "pl_state") and
// hands it back to the controller before the next boot.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "gc/common.hpp"

namespace gc {

struct RunItem {
    uint32_t run_id = 0;
    Origin origin = Origin::System;
    uint16_t zone_id = 0;
    uint16_t program_id = 0;     // 0 = manual zone run
    uint32_t program_run = 0;    // groups steps of one program execution
    uint32_t duration_s = 0;
    // Cycle & Soak (ADR-042): this item is cycle `cycle` of `cycles` of its program step; it may start only
    // `soak_s` after the previous cycle of its zone ended. `interleave`: other zones of the run may water meanwhile.
    uint8_t cycle = 0;           // 0 = not split
    uint8_t cycles = 0;
    uint32_t soak_s = 0;
    bool interleave = false;
    bool test = false;           // service-mode quick test (ADR-041): no pause before the next test item
};

struct PowerState {
    Mode mode = Mode::Disarmed;   // mode when the record was written
    uint32_t config_revision = 0;
    int64_t utc = 0;              // wall time of the record (0 = time was unknown)
    uint8_t resumes = 0;          // how often this run was already resumed after a reset
    bool pending = false;         // the run was waiting for a resume decision, not watering
    bool has_current = false;     // a zone was opening (master valve lead) or watering
    bool watering = false;        // ... and its start is in the history
    RunItem current;              // duration_s = planned duration of that zone
    uint32_t elapsed_s = 0;       // seconds the current zone had watered when the record was written
    uint16_t open_program = 0;    // program whose start is in the history and whose end is not (0 = none)
    std::vector<RunItem> queue;   // steps that had not started

    bool has_run() const { return has_current || !queue.empty(); }
};

// Compact JSON, without run ids (new ones are assigned when a run is resumed).
std::string encode_power_state(const PowerState& s);
// False on anything malformed or out of range; out is then unspecified.
bool decode_power_state(const std::string& text, PowerState& out);

// Resets after which the power-loss policy applies: "poweron" and "brownout". The ESP32-S3 reports the RESET (EN)
// button as "poweron" too, so the button counts as a power loss. Software restarts, updates, panics, watchdogs and
// USB resets do not.
bool is_power_loss_reset(const std::string& reset_reason);

}  // namespace gc
