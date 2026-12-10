// Minimal POSIX TZ rule support (e.g. "CET-1CEST,M3.5.0,M10.5.0/3" = Europe/Warsaw)
// and proleptic Gregorian civil-time helpers. Deterministic, no libc TZ state.
#pragma once

#include <cstdint>
#include <string>

namespace gc {

struct CivilTime {
    int year = 1970;
    int month = 1;   // 1..12
    int day = 1;     // 1..31
    int hour = 0;
    int minute = 0;
    int second = 0;
    int wday = 4;    // ISO weekday 1=Mon..7=Sun
};

// Days since 1970-01-01 for a civil date.
int64_t days_from_civil(int y, int m, int d);
void civil_from_days(int64_t z, int& y, int& m, int& d);
// ISO weekday (1=Mon..7=Sun) for days since epoch.
int iso_weekday(int64_t days);
CivilTime civil_from_unix(int64_t t);   // interpreted as UTC
int64_t floor_div(int64_t a, int64_t b);

struct TzRule {
    int month = 0;   // 1..12
    int week = 0;    // 1..5 (5 = last)
    int wday = 0;    // 0=Sun..6=Sat (POSIX)
    int32_t time_s = 7200;  // local time of transition, seconds
};

struct PosixTz {
    std::string std_name = "UTC";
    std::string dst_name;
    int32_t std_offset_s = 0;  // seconds EAST of UTC (CET = +3600)
    int32_t dst_offset_s = 0;
    bool has_dst = false;
    TzRule start;  // DST start, expressed in local standard time
    TzRule end;    // DST end, expressed in local daylight time
};

// Parses POSIX TZ strings with "Mm.w.d[/time]" rules or fixed offsets. Returns false on error.
bool parse_posix_tz(const std::string& s, PosixTz& out);

// UTC offset (seconds east) in effect at UTC instant t.
int32_t utc_offset_at(const PosixTz& tz, int64_t utc);
bool is_dst_at(const PosixTz& tz, int64_t utc);
CivilTime to_local(const PosixTz& tz, int64_t utc);

// Converts a local wall time (date + seconds of day) to UTC instants.
// Returns 0 when the local time does not exist (spring-forward gap),
// 1 for a unique mapping, 2 for an ambiguous time (fall-back overlap; out[0] < out[1]).
int local_to_utc(const PosixTz& tz, int y, int m, int d, int32_t secs_of_day, int64_t out[2]);

// Formats a UTC instant as ISO-8601 with local offset, e.g. "2026-03-29T03:00:00+02:00".
std::string format_local_iso(const PosixTz& tz, int64_t utc);
std::string format_utc_iso(int64_t utc);

}  // namespace gc
