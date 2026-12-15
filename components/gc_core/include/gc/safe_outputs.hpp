// SafeOutputs: the only path from the engine to output drivers.
// Enforces output invariants independently from engine logic (ADR-005):
//  * no output may be switched on unless explicitly assigned (zone or master) and the system is armed,
//  * at most one zone output on at a time; break-before-make (others must be confirmed OFF),
//  * hard on-time limit per output (supervisor), master may not stay open without a zone,
//  * any failed write turns the channel state to UNKNOWN (never assumed OFF).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "gc/common.hpp"
#include "gc/config.hpp"
#include "gc/hal.hpp"

namespace gc {

enum class OutRole : uint8_t { Unassigned, Zone, Master };

struct OutputChannelState {
    OutputRef ref;
    OutRole role = OutRole::Unassigned;
    uint16_t zone_id = 0;
    OutState state = OutState::Unknown;  // unknown until first successful write
    uint64_t on_since_ms = 0;
    uint32_t max_on_ms = 0;              // hard limit for this channel while on
    bool simulated = false;
};

// Told about every switching of a channel (usage counters, ADR-043). Called from the owner thread inside
// SafeOutputs calls; must not call back into SafeOutputs. `on_ms` = how long the channel was ON; the channel
// still carries the role and zone it was switched on with.
class OutputObserver {
public:
    virtual ~OutputObserver() = default;
    virtual void switched_on(const OutputChannelState& c, uint64_t now_ms) = 0;
    virtual void switched_off(const OutputChannelState& c, uint64_t on_ms, uint64_t now_ms) = 0;
};

struct SupervisorViolation {
    OutputRef ref;
    const char* code;  // "on_too_long", "master_without_zone", "unassigned_on", "readback_mismatch"
    bool forced_off_ok;
};

class SafeOutputs {
public:
    static constexpr uint32_t kOnMarginMs = 5000;           // tolerance beyond configured max
    static constexpr uint32_t kMasterIdleMaxMs = 15000;      // master open without zone (gap/lead/lag)

    explicit SafeOutputs(std::vector<IOutputDriver*> drivers);

    Inventory inventory(uint8_t input_count) const;

    // Rebuild role table from config. Must only be called while every output is OFF.
    void configure(const Config& cfg);

    // Switch every channel (assigned or not) off. Returns false if any write failed (states -> UNKNOWN).
    bool all_off(uint64_t now_ms);

    Err turn_on(const OutputRef& ref, bool armed, uint64_t now_ms);
    Err turn_off(const OutputRef& ref, uint64_t now_ms);

    // Periodic checks. Forces off violating channels and reports violations.
    void supervise(uint64_t now_ms, std::vector<SupervisorViolation>& out);
    // Compare commanded states with driver readback; mismatch -> UNKNOWN + violation.
    void verify_readback(uint64_t now_ms, std::vector<SupervisorViolation>& out);

    // False while the output's driver fails its periodic readback (bus/I2C fault, module offline):
    // starting a zone there would only open the master valve and then fault.
    bool output_healthy(const OutputRef& ref) const;
    OutState state(const OutputRef& ref) const;
    bool all_confirmed_off() const;
    // Some accepted command is not yet confirmed by an asynchronous driver.
    bool pending() const;
    bool any_unknown() const;
    bool any_zone_on() const;
    const std::vector<OutputChannelState>& channels() const { return ch_; }
    void set_observer(OutputObserver* o) { observer_ = o; }
    OutputObserver* observer() const { return observer_; }

private:
    // Every change of a channel's state goes through here, so leaving ON is always reported once.
    void set_state(OutputChannelState& c, OutState s, uint64_t now_ms);
    bool confirm_off(IOutputDriver* d, uint8_t channel, uint64_t now_ms);
    OutputChannelState* find(const OutputRef& ref);
    const OutputChannelState* find(const OutputRef& ref) const;
    IOutputDriver* driver(const std::string& id) const;

    std::vector<IOutputDriver*> drivers_;
    std::vector<uint32_t> reset_seen_;  // last reset_count() per driver
    std::vector<bool> readback_ok_;     // last read_back() per driver succeeded
    std::vector<OutputChannelState> ch_;
    uint64_t master_idle_since_ms_ = 0;
    uint32_t master_idle_max_ms_ = kMasterIdleMaxMs;
    OutputObserver* observer_ = nullptr;
};

}  // namespace gc
