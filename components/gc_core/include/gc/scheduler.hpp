// Calendar scheduler: turns program start times into due occurrences.
// Rules (ADR-009): evaluation window (last_utc, now_utc]; no catch-up after restart, invalid time or
// jumps larger than kMaxWindowS; nonexistent local times (DST spring) are skipped and reported;
// ambiguous local times (DST autumn) fire once (first instant); dedupe by (program, local day, minute).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "gc/config.hpp"
#include "gc/tz.hpp"

namespace gc {

struct DueOccurrence {
    uint16_t program_id = 0;
    int64_t utc = 0;
    int32_t local_day = 0;  // days since epoch (local date)
    uint16_t minute = 0;
};

struct ScheduleNote {
    enum class Kind : uint8_t { JumpForward, JumpBackward, Nonexistent, BecameValid, BecameInvalid };
    Kind kind;
    uint16_t program_id = 0;
    int64_t value = 0;  // seconds of jump / minute of skipped slot
};

class Scheduler {
public:
    static constexpr int64_t kMaxWindowS = 120;
    static constexpr size_t kFiredCapacity = 128;

    void evaluate(const Config& cfg, const PosixTz& tz, const WallTime& now, std::vector<DueOccurrence>& due,
                  std::vector<ScheduleNote>& notes);
    // How far next_run() looks ahead: a season that starts later this year or next year is still found.
    static constexpr int64_t kNextRunDays = 366;

    // Watering-day rule and season of a program (ADR-047) for a local date (day = days since epoch of y-m-d).
    static bool in_season(const Program& p, int month, int dom);
    static bool runs_on(const Program& p, int64_t day, int month, int dom);
    // Earliest future start of a program (strictly after now). False if none within kNextRunDays.
    static bool next_run(const Program& p, const PosixTz& tz, int64_t now_utc, int64_t& out);

    // Dedupe persistence (opaque text, bounded).
    std::string export_fired() const;
    void import_fired(const std::string& s);
    bool fired_dirty() const { return dirty_; }
    void clear_dirty() { dirty_ = false; }

private:
    struct Key {
        uint16_t program_id;
        int32_t day;
        uint16_t minute;
    };
    bool is_fired(const Key& k) const;
    void mark(const Key& k);

    bool have_last_ = false;
    bool was_valid_ = false;
    int64_t last_utc_ = 0;
    std::vector<Key> fired_;
    size_t fired_head_ = 0;
    bool dirty_ = false;
};

}  // namespace gc
