#include "gc/tz.hpp"

#include <cctype>
#include <cstdio>

namespace gc {

int64_t floor_div(int64_t a, int64_t b) {
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

// Howard Hinnant's civil date algorithms (public domain).
int64_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    const int64_t era = floor_div(y, 400);
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

void civil_from_days(int64_t z, int& y, int& m, int& d) {
    z += 719468;
    const int64_t era = floor_div(z, 146097);
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    y = static_cast<int>(yoe + era * 400 + (m <= 2));
}

int iso_weekday(int64_t days) {
    // 1970-01-01 was a Thursday (ISO 4).
    int64_t w = (days % 7 + 7) % 7;  // 0 = Thursday
    return static_cast<int>((w + 3) % 7) + 1;
}

CivilTime civil_from_unix(int64_t t) {
    CivilTime c;
    int64_t days = floor_div(t, 86400);
    int64_t secs = t - days * 86400;
    civil_from_days(days, c.year, c.month, c.day);
    c.hour = static_cast<int>(secs / 3600);
    c.minute = static_cast<int>((secs % 3600) / 60);
    c.second = static_cast<int>(secs % 60);
    c.wday = iso_weekday(days);
    return c;
}

namespace {

bool parse_name(const char*& p, std::string& out) {
    out.clear();
    if (*p == '<') {
        ++p;
        while (*p && *p != '>') out.push_back(*p++);
        if (*p != '>') return false;
        ++p;
    } else {
        while (*p && std::isalpha(static_cast<unsigned char>(*p))) out.push_back(*p++);
    }
    return out.size() >= 3 && out.size() <= 16;
}

// Parses [+|-]hh[:mm[:ss]]; returns seconds (sign as written).
bool parse_hms(const char*& p, int32_t& out, int max_hours) {
    int sign = 1;
    if (*p == '+') { ++p; } else if (*p == '-') { sign = -1; ++p; }
    if (!std::isdigit(static_cast<unsigned char>(*p))) return false;
    int h = 0;
    while (std::isdigit(static_cast<unsigned char>(*p))) { h = h * 10 + (*p - '0'); ++p; if (h > 999) return false; }
    if (h > max_hours) return false;
    int m = 0, s = 0;
    if (*p == ':') {
        ++p;
        if (!std::isdigit(static_cast<unsigned char>(p[0])) || !std::isdigit(static_cast<unsigned char>(p[1]))) return false;
        m = (p[0] - '0') * 10 + (p[1] - '0');
        p += 2;
        if (*p == ':') {
            ++p;
            if (!std::isdigit(static_cast<unsigned char>(p[0])) || !std::isdigit(static_cast<unsigned char>(p[1]))) return false;
            s = (p[0] - '0') * 10 + (p[1] - '0');
            p += 2;
        }
    }
    if (m > 59 || s > 59) return false;
    out = sign * (h * 3600 + m * 60 + s);
    return true;
}

bool parse_rule(const char*& p, TzRule& r) {
    if (*p != 'M') return false;  // only Mm.w.d supported (Jn / n not needed for EU/US zones)
    ++p;
    int vals[3] = {0, 0, 0};
    for (int i = 0; i < 3; ++i) {
        if (!std::isdigit(static_cast<unsigned char>(*p))) return false;
        int v = 0;
        while (std::isdigit(static_cast<unsigned char>(*p))) { v = v * 10 + (*p - '0'); ++p; if (v > 99) return false; }
        vals[i] = v;
        if (i < 2) {
            if (*p != '.') return false;
            ++p;
        }
    }
    if (vals[0] < 1 || vals[0] > 12 || vals[1] < 1 || vals[1] > 5 || vals[2] > 6) return false;
    r.month = vals[0];
    r.week = vals[1];
    r.wday = vals[2];
    r.time_s = 7200;
    if (*p == '/') {
        ++p;
        if (!parse_hms(p, r.time_s, 167)) return false;
    }
    return true;
}

// Local date (days since epoch) of rule transition in given year.
int64_t rule_day(const TzRule& r, int year) {
    int64_t first = days_from_civil(year, r.month, 1);
    int wd_first = iso_weekday(first) % 7;  // 0=Sun..6=Sat
    int delta = (r.wday - wd_first + 7) % 7;
    int64_t day = first + delta + 7 * (r.week - 1);
    if (r.week == 5) {
        int ny = r.month == 12 ? year + 1 : year;
        int nm = r.month == 12 ? 1 : r.month + 1;
        int64_t next_first = days_from_civil(ny, nm, 1);
        while (day >= next_first) day -= 7;
    }
    return day;
}

}  // namespace

bool parse_posix_tz(const std::string& s, PosixTz& out) {
    PosixTz tz;
    const char* p = s.c_str();
    if (s.empty() || s.size() > 64) return false;
    if (!parse_name(p, tz.std_name)) return false;
    int32_t off = 0;
    if (!parse_hms(p, off, 24)) return false;
    tz.std_offset_s = -off;  // POSIX offsets are west-positive
    if (*p == '\0') {
        tz.has_dst = false;
        out = tz;
        return true;
    }
    if (!parse_name(p, tz.dst_name)) return false;
    tz.dst_offset_s = tz.std_offset_s + 3600;
    if (*p != ',' && *p != '\0') {
        int32_t doff = 0;
        if (!parse_hms(p, doff, 24)) return false;
        tz.dst_offset_s = -doff;
    }
    if (*p != ',') return false;  // rules are mandatory (no implicit US default)
    ++p;
    if (!parse_rule(p, tz.start)) return false;
    if (*p != ',') return false;
    ++p;
    if (!parse_rule(p, tz.end)) return false;
    if (*p != '\0') return false;
    tz.has_dst = true;
    out = tz;
    return true;
}

bool is_dst_at(const PosixTz& tz, int64_t utc) {
    if (!tz.has_dst) return false;
    int year = civil_from_unix(utc + tz.std_offset_s).year;
    // The state is set by the latest transition at or before `utc`. Rules may place a transition of
    // year y outside year y (e.g. "M12.5.4/26"), so the neighbouring years are considered as well.
    int64_t best = INT64_MIN;
    bool dst = false;
    for (int y = year - 1; y <= year + 1; ++y) {
        int64_t start_utc = rule_day(tz.start, y) * 86400 + tz.start.time_s - tz.std_offset_s;
        int64_t end_utc = rule_day(tz.end, y) * 86400 + tz.end.time_s - tz.dst_offset_s;
        if (start_utc <= utc && start_utc > best) {
            best = start_utc;
            dst = true;
        }
        if (end_utc <= utc && end_utc > best) {
            best = end_utc;
            dst = false;
        }
    }
    return dst;
}

int32_t utc_offset_at(const PosixTz& tz, int64_t utc) {
    return is_dst_at(tz, utc) ? tz.dst_offset_s : tz.std_offset_s;
}

CivilTime to_local(const PosixTz& tz, int64_t utc) {
    return civil_from_unix(utc + utc_offset_at(tz, utc));
}

int local_to_utc(const PosixTz& tz, int y, int m, int d, int32_t secs_of_day, int64_t out[2]) {
    int64_t local = days_from_civil(y, m, d) * 86400 + secs_of_day;
    int n = 0;
    int32_t offsets[2] = {tz.std_offset_s, tz.dst_offset_s};
    int count = tz.has_dst ? 2 : 1;
    for (int i = 0; i < count; ++i) {
        int64_t cand = local - offsets[i];
        if (utc_offset_at(tz, cand) == offsets[i]) {
            bool dup = false;
            for (int j = 0; j < n; ++j) dup = dup || out[j] == cand;
            if (!dup) out[n++] = cand;
        }
    }
    if (n == 2 && out[0] > out[1]) {
        int64_t t = out[0];
        out[0] = out[1];
        out[1] = t;
    }
    return n;
}

std::string format_local_iso(const PosixTz& tz, int64_t utc) {
    int32_t off = utc_offset_at(tz, utc);
    CivilTime c = civil_from_unix(utc + off);
    char sign = off < 0 ? '-' : '+';
    int32_t a = off < 0 ? -off : off;
    char buf[40];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02dT%02d:%02d:%02d%c%02d:%02d", c.year, c.month, c.day, c.hour,
                  c.minute, c.second, sign, static_cast<int>(a / 3600), static_cast<int>((a % 3600) / 60));
    return buf;
}

std::string format_utc_iso(int64_t utc) {
    CivilTime c = civil_from_unix(utc);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02dT%02d:%02d:%02dZ", c.year, c.month, c.day, c.hour, c.minute,
                  c.second);
    return buf;
}

}  // namespace gc
