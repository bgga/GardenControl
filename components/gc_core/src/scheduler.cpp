#include "gc/scheduler.hpp"

#include <cstdio>
#include <cstdlib>

namespace gc {

bool Scheduler::is_fired(const Key& k) const {
    for (const auto& f : fired_)
        if (f.program_id == k.program_id && f.day == k.day && f.minute == k.minute) return true;
    return false;
}

void Scheduler::mark(const Key& k) {
    if (is_fired(k)) return;
    if (fired_.size() < kFiredCapacity) {
        fired_.push_back(k);
    } else {
        fired_[fired_head_] = k;
        fired_head_ = (fired_head_ + 1) % kFiredCapacity;
    }
    dirty_ = true;
}

bool Scheduler::in_season(const Program& p, int month, int dom) {
    if (p.season_from == 0 || p.season_to == 0) return true;
    const int md = month * 100 + dom;
    if (p.season_from <= p.season_to) return md >= p.season_from && md <= p.season_to;
    return md >= p.season_from || md <= p.season_to;  // spans the new year
}

bool Scheduler::runs_on(const Program& p, int64_t day, int month, int dom) {
    if (!in_season(p, month, dom)) return false;
    switch (p.day_rule) {
        case DayRule::Weekdays: return (p.weekdays >> (iso_weekday(day) - 1)) & 1;
        case DayRule::Interval:
            return p.interval_days > 0 && day >= p.interval_start && (day - p.interval_start) % p.interval_days == 0;
        case DayRule::Odd: return dom % 2 == 1;
        case DayRule::Even: return dom % 2 == 0;
    }
    return false;
}

void Scheduler::evaluate(const Config& cfg, const PosixTz& tz, const WallTime& now, std::vector<DueOccurrence>& due,
                         std::vector<ScheduleNote>& notes) {
    if (!now.valid) {
        if (was_valid_) notes.push_back({ScheduleNote::Kind::BecameInvalid, 0, 0});
        was_valid_ = false;
        have_last_ = false;  // no catch-up once time returns
        return;
    }
    if (!was_valid_) {
        notes.push_back({ScheduleNote::Kind::BecameValid, 0, 0});
        was_valid_ = true;
    }
    if (!have_last_) {
        have_last_ = true;
        last_utc_ = now.utc;
        return;
    }
    int64_t last = last_utc_;
    if (now.utc < last) {
        if (last - now.utc > 2) notes.push_back({ScheduleNote::Kind::JumpBackward, 0, last - now.utc});
        last_utc_ = now.utc;
        return;
    }
    if (now.utc - last > kMaxWindowS) {
        notes.push_back({ScheduleNote::Kind::JumpForward, 0, now.utc - last});
        last_utc_ = now.utc;
        return;
    }
    if (now.utc == last) return;

    CivilTime lc_last = to_local(tz, last);
    CivilTime lc_now = to_local(tz, now.utc);
    int64_t days[2];
    int nd = 0;
    days[nd++] = days_from_civil(lc_last.year, lc_last.month, lc_last.day);
    int64_t dn = days_from_civil(lc_now.year, lc_now.month, lc_now.day);
    if (dn != days[0]) days[nd++] = dn;

    for (const Program& p : cfg.programs) {
        if (!p.enabled || p.start_minutes.empty()) continue;
        for (int di = 0; di < nd; ++di) {
            const int64_t day = days[di];
            const int y = di ? lc_now.year : lc_last.year;
            const int m = di ? lc_now.month : lc_last.month;
            const int d = di ? lc_now.day : lc_last.day;
            if (!runs_on(p, day, m, d)) continue;
            for (uint16_t minute : p.start_minutes) {
                Key key{p.id, static_cast<int32_t>(day), minute};
                int64_t inst[2];
                int n = local_to_utc(tz, y, m, d, minute * 60, inst);
                if (n == 0) {
                    // Nonexistent local time: report once when the would-be instant passes.
                    int64_t guess = day * 86400 + minute * 60 - tz.std_offset_s;
                    if (guess > last && guess <= now.utc && !is_fired(key)) {
                        notes.push_back({ScheduleNote::Kind::Nonexistent, p.id, minute});
                        mark(key);
                    }
                    continue;
                }
                int64_t t = inst[0];
                if (t > last && t <= now.utc && !is_fired(key)) {
                    due.push_back({p.id, t, static_cast<int32_t>(day), minute});
                    mark(key);
                }
            }
        }
    }
    last_utc_ = now.utc;
}

bool Scheduler::next_run(const Program& p, const PosixTz& tz, int64_t now_utc, int64_t& out) {
    if (!p.enabled || p.start_minutes.empty()) return false;
    if (p.day_rule == DayRule::Weekdays && p.weekdays == 0) return false;
    CivilTime lc = to_local(tz, now_utc);
    const int64_t today = days_from_civil(lc.year, lc.month, lc.day);
    int64_t day = today;
    if (p.day_rule == DayRule::Interval && p.interval_start > day) day = p.interval_start;
    for (; day <= today + kNextRunDays; ++day) {
        int y, m, d;
        civil_from_days(day, y, m, d);
        if (!in_season(p, m, d)) {
            // Jump to the next start of the season instead of walking through the rest of the year (runs every 30 s).
            int64_t s = days_from_civil(y, p.season_from / 100, p.season_from % 100);
            if (s <= day) s = days_from_civil(y + 1, p.season_from / 100, p.season_from % 100);
            day = s - 1;
            continue;
        }
        if (!runs_on(p, day, m, d)) continue;
        for (uint16_t minute : p.start_minutes) {
            int64_t inst[2];
            int n = local_to_utc(tz, y, m, d, minute * 60, inst);
            if (n == 0) continue;
            if (inst[0] > now_utc) {
                out = inst[0];
                return true;
            }
        }
    }
    return false;
}

std::string Scheduler::export_fired() const {
    std::string s;
    char buf[40];
    // Oldest first: when the ring is full the oldest entry is at fired_head_, so the imported ring
    // (head 0) overwrites the oldest key next, as before the restart.
    const size_t n = fired_.size();
    const size_t start = n == kFiredCapacity ? fired_head_ : 0;
    for (size_t i = 0; i < n; ++i) {
        const Key& k = fired_[(start + i) % n];
        std::snprintf(buf, sizeof buf, "%u:%ld:%u;", static_cast<unsigned>(k.program_id), static_cast<long>(k.day),
                      static_cast<unsigned>(k.minute));
        s += buf;
    }
    return s;
}

void Scheduler::import_fired(const std::string& s) {
    fired_.clear();
    fired_head_ = 0;
    size_t i = 0;
    while (i < s.size() && fired_.size() < kFiredCapacity) {
        size_t end = s.find(';', i);
        if (end == std::string::npos) break;
        std::string item = s.substr(i, end - i);
        unsigned pid = 0, minute = 0;
        long day = 0;
        if (std::sscanf(item.c_str(), "%u:%ld:%u", &pid, &day, &minute) == 3 && pid <= kMaxId && minute < 1440) {  // NOLINT(bugprone-unchecked-string-to-number-conversion): self-written record, range-checked; backlog SA-1
            fired_.push_back({static_cast<uint16_t>(pid), static_cast<int32_t>(day), static_cast<uint16_t>(minute)});
        }
        i = end + 1;
    }
    dirty_ = false;
}

}  // namespace gc
