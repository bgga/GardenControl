#include "gc/sensor_monitor.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gc {

namespace {

bool same_signal(const SensorCfg& a, const SensorCfg& b) {
    return a.enabled == b.enabled && a.type == b.type && a.unit == b.unit && a.module == b.module && a.channel == b.channel &&
           a.v4 == b.v4 && a.v20 == b.v20 && a.offset == b.offset;
}

// `bound`: the value is only the end of the range. It can raise an alarm, but a saturated input (possibly a short
// circuit) does not prove a return to normal.
SensorAlarm judge(const SensorCfg& s, int64_t v, SensorAlarm before, bool bound) {
    if (s.has_high && v > s.alarm_high) return SensorAlarm::High;
    if (s.has_low && v < s.alarm_low) return SensorAlarm::Low;
    if (bound) return before;
    if (before == SensorAlarm::High && s.has_high && v > s.alarm_high - s.hysteresis) return before;
    if (before == SensorAlarm::Low && s.has_low && v < s.alarm_low + s.hysteresis) return before;
    return SensorAlarm::None;
}

}  // namespace

void SensorMonitor::configure(const std::vector<SensorCfg>& sensors) {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<Track> next;
    next.reserve(sensors.size());
    for (const SensorCfg& s : sensors) {
        Track t;
        const auto old = std::find_if(tracks_.begin(), tracks_.end(), [&s](const Track& x) { return x.cfg.id == s.id; });
        if (old != tracks_.end()) {
            if (same_signal(old->cfg, s)) {
                t = *old;
                if (old->cfg.filter_s != s.filter_s) t.has_avg = false;
                if ((t.alarm == SensorAlarm::Low && !s.has_low) || (t.alarm == SensorAlarm::High && !s.has_high))
                    t.alarm = SensorAlarm::None;
                t.sample = 0;  // look at the present sample again: the limits may have changed
            } else {
                t.reported = old->reported;  // cleared by deliver(), because t.alarm is None
                t.detail = old->detail;
            }
            old->reported = SensorAlarm::None;  // taken over
        }
        t.cfg = s;
        next.push_back(std::move(t));
    }
    for (Track& t : tracks_)
        if (t.reported != SensorAlarm::None) retired_.emplace_back(t.reported, std::move(t.detail));
    tracks_ = std::move(next);
    dirty_ = true;
}

void SensorMonitor::restart() {
    std::lock_guard<std::mutex> lk(mu_);
    tracks_.clear();
    retired_.clear();
}

std::vector<SensorView> SensorMonitor::read(const Rs485Status& bus) const {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<SensorView> out;
    out.reserve(tracks_.size());
    for (const Track& t : tracks_) {
        SensorView v{t.cfg, read_sensor(t.cfg, bus)};
        if (v.reading.state == SensorState::Ok && t.cfg.filter_s && t.has_avg) v.reading.value = std::llround(t.avg);
        v.reading.alarm = t.alarm;
        out.push_back(std::move(v));
    }
    return out;
}

void SensorMonitor::tick() {
    const uint32_t polls = bus_.polls();
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (polls == polls_ && !dirty_) return;
    }
    const Rs485Status bus = bus_.status();
    std::lock_guard<std::mutex> lk(mu_);
    polls_ = polls;
    for (Track& t : tracks_) update(t, bus);
    dirty_ = deliver();
}

void SensorMonitor::update(Track& t, const Rs485Status& bus) {
    const SensorReading r = read_sensor(t.cfg, bus);
    // Switched off on purpose: nothing is watched any more. Every other interruption keeps the alarm.
    if (r.state == SensorState::Off) t.alarm = SensorAlarm::None;
    const bool bound = quality(r.state) == SensorQuality::Limit;
    if (r.state != SensorState::Ok && !bound) {
        t.has_avg = false;  // after an interruption the smoothing starts from the first good sample
        return;
    }
    if (r.sample == t.sample) return;
    const uint64_t gap = t.has_avg ? r.sample_ms - t.sample_ms : 0;
    if (gap > t.cfg.max_age_s * 1000ull) t.has_avg = false;
    const auto v = static_cast<double>(r.value);
    if (!t.cfg.filter_s || !t.has_avg || bound) t.avg = v;
    else t.avg += (v - t.avg) * static_cast<double>(gap) / (t.cfg.filter_s * 1000.0 + static_cast<double>(gap));
    t.has_avg = true;
    t.sample = r.sample;
    t.sample_ms = r.sample_ms;
    t.alarm = judge(t.cfg, std::llround(t.avg), t.alarm, bound);
}

bool SensorMonitor::send(CmdType type, SensorAlarm alarm, const std::string& detail) {
    Command c;
    c.type = type;
    c.severity = Severity::Warning;
    c.code = alarm == SensorAlarm::Low ? "sensor_low" : "sensor_high";
    c.detail = detail;
    return commands_.post(c);
}

bool SensorMonitor::deliver() {
    if (!retired_.empty()) {
        if (send(CmdType::ClearAlarm, retired_.back().first, retired_.back().second)) retired_.pop_back();
        return true;
    }
    for (Track& t : tracks_) {
        if (t.alarm == t.reported) continue;
        if (t.reported != SensorAlarm::None) {
            if (send(CmdType::ClearAlarm, t.reported, t.detail)) t.reported = SensorAlarm::None;
            return true;
        }
        const std::string detail = "#" + std::to_string(t.cfg.id) + " " + t.cfg.name;
        if (send(CmdType::ReportAlarm, t.alarm, detail)) {
            t.reported = t.alarm;
            t.detail = detail;
        }
        return true;
    }
    return false;
}

}  // namespace gc
