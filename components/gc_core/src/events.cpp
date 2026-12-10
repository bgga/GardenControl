#include "gc/events.hpp"

#include <algorithm>

namespace gc {

const char* to_string(EventType t) {
    switch (t) {
        case EventType::Boot: return "boot";
        case EventType::ModeChanged: return "mode_changed";
        case EventType::ZoneStarted: return "zone_started";
        case EventType::ZoneStopped: return "zone_stopped";
        case EventType::ProgramQueued: return "program_queued";
        case EventType::ProgramStarted: return "program_started";
        case EventType::ProgramFinished: return "program_finished";
        case EventType::ProgramSkipped: return "program_skipped";
        case EventType::CommandRejected: return "command_rejected";
        case EventType::AlarmRaised: return "alarm_raised";
        case EventType::AlarmCleared: return "alarm_cleared";
        case EventType::AlarmAcked: return "alarm_acked";
        case EventType::ConfigApplied: return "config_applied";
        case EventType::ConfigRejected: return "config_rejected";
        case EventType::Time: return "time";
        case EventType::InputChanged: return "input_changed";
        case EventType::StopAll: return "stop_all";
        case EventType::Auth: return "auth";
        case EventType::Mqtt: return "mqtt";
        case EventType::Info: return "info";
    }
    return "info";
}

void EventLog::add(Event e) {
    std::lock_guard<std::mutex> lk(mu_);
    e.seq = next_seq_++;
    if (e.code.size() > 32) e.code.resize(32);
    if (e.detail.size() > 64) e.detail.resize(64);
    if (listener_) listener_(e);
    if (buf_.size() < cap_) {
        buf_.push_back(std::move(e));
    } else {
        buf_[head_] = std::move(e);
        head_ = (head_ + 1) % cap_;
    }
}

std::vector<Event> EventLog::range(uint32_t after, uint32_t before, size_t limit, bool tail) const {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<Event> out;
    size_t n = buf_.size();
    if (tail) {
        for (size_t i = n; i-- > 0 && out.size() < limit;) {
            const Event& e = buf_[(head_ + i) % n];
            if (e.seq > after && e.seq < before) out.push_back(e);
        }
        std::reverse(out.begin(), out.end());
    } else {
        for (size_t i = 0; i < n && out.size() < limit; ++i) {
            const Event& e = buf_[(head_ + i) % n];
            if (e.seq > after && e.seq < before) out.push_back(e);
        }
    }
    return out;
}

std::vector<Event> EventLog::since(uint32_t since_seq, size_t limit) const {
    return range(since_seq, 0xFFFFFFFFu, limit, false);
}

uint32_t EventLog::last_seq() const {
    std::lock_guard<std::mutex> lk(mu_);
    return next_seq_ - 1;
}

uint32_t EventLog::first_seq() const {
    std::lock_guard<std::mutex> lk(mu_);
    if (buf_.empty()) return 0;
    return buf_[buf_.size() < cap_ ? 0 : head_].seq;
}

void EventLog::set_next_seq(uint32_t next) {
    std::lock_guard<std::mutex> lk(mu_);
    if (next > next_seq_) next_seq_ = next;
}

void EventLog::set_listener(std::function<void(const Event&)> fn) {
    std::lock_guard<std::mutex> lk(mu_);
    listener_ = std::move(fn);
}

uint32_t AlarmTable::raise(const std::string& code, Severity sev, const std::string& detail, uint64_t now_ms,
                           int64_t utc, bool latch, bool* is_new) {
    for (auto& a : a_) {
        if (a.code == code && a.detail == detail) {
            bool was_quiet = !a.active || a.acked;
            a.active = true;
            a.count++;
            if (sev > a.severity) a.severity = sev;
            if (a.severity == Severity::Critical || latch) a.latched = true;
            if (was_quiet) {
                a.acked = false;
                a.raised_ms = now_ms;
                a.raised_utc = utc;
            }
            if (is_new) *is_new = was_quiet;
            return a.id;
        }
    }
    prune();
    if (a_.size() >= kMax) {
        // Drop the oldest non-critical alarm to keep the table bounded. Only a table holding nothing but
        // criticals loses its oldest critical entry; the remaining criticals keep the system blocked, and
        // every critical alarm is also recorded in the event history.
        auto it = std::find_if(a_.begin(), a_.end(), [](const Alarm& x) { return x.severity != Severity::Critical; });
        if (it != a_.end()) a_.erase(it);
        else a_.erase(a_.begin());
    }
    Alarm a;
    a.id = next_id_++;
    a.code = code;
    a.detail = detail.size() > 64 ? detail.substr(0, 64) : detail;
    a.severity = sev;
    a.latched = sev == Severity::Critical || latch;
    a.raised_ms = now_ms;
    a.raised_utc = utc;
    a_.push_back(a);
    if (is_new) *is_new = true;
    return a.id;
}

bool AlarmTable::clear(const std::string& code, const std::string& detail) {
    bool changed = false;
    for (auto& a : a_) {
        if (a.code == code && (detail.empty() || a.detail == detail) && a.active) {
            a.active = false;
            changed = true;
        }
    }
    prune();
    return changed;
}

bool AlarmTable::ack(uint32_t id) {
    for (auto& a : a_) {
        if (a.id == id) {
            a.acked = true;
            prune();
            return true;
        }
    }
    return false;
}

size_t AlarmTable::ack_all() {
    size_t n = 0;
    for (auto& a : a_) {
        if (!a.acked) {
            a.acked = true;
            ++n;
        }
    }
    prune();
    return n;
}

void AlarmTable::prune() {
    a_.erase(std::remove_if(a_.begin(), a_.end(),
                            [](const Alarm& a) { return !a.active && (!a.latched || a.acked); }),
             a_.end());
}

bool AlarmTable::blocking() const {
    return std::any_of(a_.begin(), a_.end(),
                       [](const Alarm& a) { return a.severity == Severity::Critical && (a.active || !a.acked); });
}

bool AlarmTable::any_active_critical() const {
    return std::any_of(a_.begin(), a_.end(),
                       [](const Alarm& a) { return a.severity == Severity::Critical && a.active; });
}

bool AlarmTable::has(const std::string& code) const {
    return std::any_of(a_.begin(), a_.end(), [&](const Alarm& a) { return a.code == code; });
}

}  // namespace gc
