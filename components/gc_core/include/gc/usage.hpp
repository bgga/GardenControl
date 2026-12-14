// Usage counters (ADR-043): switch-ons and ON time per output (relay), per zone (valve) and for the master valve.
// Fed by SafeOutputs in the owner thread; the platform saves export_state() outside the engine thread whenever
// save_due() is true and hands the saved record back through import_state() before boot.
// These count what the firmware commanded. They are not a measurement of relay contacts or water flow.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "gc/common.hpp"
#include "gc/safe_outputs.hpp"

namespace gc {

struct UsageCounter {
    uint32_t count = 0;     // switch-ons (output) or openings (zone, master valve)
    uint64_t on_ms = 0;     // ON time of completed switchings (a channel that is ON now is not included)
    int64_t since_utc = 0;  // counting since (0 = started before the clock was known)
};

struct UsageSnapshot {
    std::vector<std::pair<std::string, UsageCounter>> outputs;  // by output reference ("relay:3"), sorted
    std::vector<std::pair<uint16_t, UsageCounter>> zones;       // by zone id, sorted
    bool has_master = false;
    UsageCounter master;
    bool restored = false;  // the saved record was loaded at boot
};

enum class UsageTarget : uint8_t { All, Output, Zone, Master };
bool parse_usage_target(const std::string& s, UsageTarget& out);

class UsageCounters : public OutputObserver {
public:
    static constexpr uint32_t kSaveIntervalMs = 60000;  // flash writes: at most one a minute
    static constexpr size_t kMaxOutputEntries = 64;
    static constexpr size_t kMaxZoneEntries = 64;

    void switched_on(const OutputChannelState& c, uint64_t now_ms) override;
    void switched_off(const OutputChannelState& c, uint64_t on_ms, uint64_t now_ms) override;
    // Latest valid wall time: new counters are dated with it; counters started without a clock get it once known.
    void set_time(const WallTime& wt);
    // Zeroes the counter (or all of them) and dates it now. False when there is no such counter.
    bool reset(UsageTarget t, const std::string& ref, uint16_t zone_id, const WallTime& wt);
    // Deleted zones keep their counters (a zone may come back); once more than half the entry limit is used,
    // counters of zones that are not configured are dropped.
    void prune(const std::vector<uint16_t>& configured_zones);

    bool import_state(const std::string& text);
    bool save_due(uint64_t now_ms) const { return dirty_ && now_ms - saved_ms_ >= kSaveIntervalMs; }
    std::string export_state(uint64_t now_ms);

    // Immutable copy for readers (StatusSnapshot); rebuilt after a change.
    std::shared_ptr<const UsageSnapshot> snapshot() const;

private:
    void touched();
    UsageCounter& fresh(UsageCounter& c);

    std::map<std::string, UsageCounter> outputs_;
    std::map<uint16_t, UsageCounter> zones_;
    bool has_master_ = false;
    UsageCounter master_;
    bool restored_ = false;
    bool dirty_ = false;     // changed since the last export
    bool undated_ = false;   // some counter has since_utc == 0
    uint64_t saved_ms_ = 0;
    int64_t now_utc_ = 0;    // 0 = no valid wall time seen yet
    mutable bool snap_stale_ = true;
    mutable std::shared_ptr<const UsageSnapshot> snap_;
};

}  // namespace gc
