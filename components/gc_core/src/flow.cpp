#include "gc/flow.hpp"

#include <algorithm>
#include <cmath>

namespace gc {

namespace {

double rounded(double v, double steps) { return std::round(v * steps) / steps; }

constexpr double kMaxTotalL = 1e12;  // a stored total beyond this is damaged

}  // namespace

const char* to_string(FlowState s) {
    switch (s) {
        case FlowState::Off: return "off";
        case FlowState::Starting: return "starting";
        case FlowState::Flowing: return "flowing";
        case FlowState::NoPulses: return "no_pulses";
        case FlowState::Error: return "error";
    }
    return "off";
}

double flow_lpm(const FlowCfg& c, double hz) {
    if (hz <= 0 || c.pulses_per_litre <= 0) return 0;
    return std::max(0.0, (hz - c.offset_hz) * 60.0 / c.pulses_per_litre);
}

double flow_litres(const FlowCfg& c, uint64_t pulses, uint64_t flow_ms) {
    if (pulses == 0 || c.pulses_per_litre <= 0) return 0;
    const double n = static_cast<double>(pulses) - c.offset_hz * static_cast<double>(flow_ms) / 1000.0;
    return std::max(0.0, n / c.pulses_per_litre);
}

void FlowMeter::configure(const FlowCfg& cfg) {
    std::lock_guard<std::mutex> lk(mu_);
    cfg_ = cfg;  // another input is selected by the next step(), the counter belongs to that thread
}

void FlowMeter::clear_measurement() {
    m_pulses_ = 0;
    m_flow_ms_ = 0;
    m_elapsed_ms_ = 0;
}

void FlowMeter::start_measurement() {
    std::lock_guard<std::mutex> lk(mu_);
    clear_measurement();
}

void FlowMeter::reset_total() {
    std::lock_guard<std::mutex> lk(mu_);
    total_l_ = 0;
    total_since_ = 0;
    save_now_ = true;
}

void FlowMeter::restart() {
    std::lock_guard<std::mutex> lk(mu_);
    selected_ = 0;
    select_ok_ = false;
    state_ = FlowState::Off;
    clear_measurement();
}

bool FlowMeter::import_total(const std::string& s) {
    const Json j = Json::parse(s);
    const cJSON* ml = j ? cJSON_GetObjectItemCaseSensitive(j.get(), "ml") : nullptr;
    const cJSON* since = j ? cJSON_GetObjectItemCaseSensitive(j.get(), "since") : nullptr;
    if (!ml || !cJSON_IsNumber(ml) || !(ml->valuedouble >= 0 && ml->valuedouble <= kMaxTotalL * 1000)) return false;
    std::lock_guard<std::mutex> lk(mu_);
    total_l_ = ml->valuedouble / 1000.0;
    total_since_ = since && cJSON_IsNumber(since) && since->valuedouble > 0 ? static_cast<int64_t>(since->valuedouble) : 0;
    return true;
}

void FlowMeter::select(uint64_t now_ms) {
    const uint8_t want = cfg_.enabled ? cfg_.input : 0;
    const bool retry = want != 0 && !select_ok_ && now_ms - select_ms_ >= kRetryMs;
    if (want == selected_ && !retry) return;
    if (want != selected_) clear_measurement();
    selected_ = want;
    select_ms_ = now_ms;
    select_ok_ = counter_.select(want);
    has_last_ = false;
    seen_ = 0;
    window_.clear();
    flowing_ = false;
    gap_ms_ = 0;
    state_ = want == 0 ? FlowState::Off : select_ok_ ? FlowState::Starting : FlowState::Error;
}

void FlowMeter::sample(uint64_t now_ms) {
    uint32_t count = 0;
    if (!counter_.read(count)) {
        state_ = FlowState::Error;
        select_ok_ = false;  // select() starts over after kRetryMs
        select_ms_ = now_ms;
        return;
    }
    if (!has_last_) {
        has_last_ = true;
        last_count_ = count;
        last_ms_ = now_ms;
        window_.assign(1, {now_ms, 0});
        return;
    }
    const uint64_t dt = now_ms - last_ms_;
    if (dt == 0) return;
    const uint32_t fresh = count - last_count_;  // modulo 2^32
    last_count_ = count;
    last_ms_ = now_ms;
    seen_ += fresh;
    m_elapsed_ms_ += dt;

    // The offset of the formula counts for the time with flow only. Slow pulses leave samples without one: that time is
    // added with the next pulse, or never when none comes within the window.
    gap_ms_ = flowing_ ? gap_ms_ + dt : dt;
    if (fresh) {
        total_l_ += flow_litres(cfg_, fresh, gap_ms_);
        m_pulses_ += fresh;
        m_flow_ms_ += gap_ms_;
        flowing_ = true;
        unsaved_ = true;
        gap_ms_ = 0;
    } else if (gap_ms_ >= kWindowMs) {
        flowing_ = false;
    }

    window_.push_back({now_ms, seen_});
    while (window_.size() > 2 && now_ms - window_[1].ms >= kWindowMs) window_.erase(window_.begin());
    if (window_.back().pulses != window_.front().pulses) state_ = FlowState::Flowing;
    else if (now_ms - window_.front().ms >= kWindowMs) state_ = FlowState::NoPulses;
}

void FlowMeter::step(uint64_t now_ms, const WallTime& wall) {
    std::string save;
    {
        std::lock_guard<std::mutex> lk(mu_);
        select(now_ms);
        if (selected_ != 0 && select_ok_) sample(now_ms);
        if (selected_ != 0 && total_since_ == 0 && wall.valid) {
            total_since_ = wall.utc;
            unsaved_ = true;
        }
        if (persist_ && (save_now_ || (unsaved_ && now_ms - saved_ms_ >= kSavePeriodMs))) {
            Json o = Json::object();
            jadd_int(o.get(), "ml", std::llround(total_l_ * 1000));
            jadd_int(o.get(), "since", total_since_);
            save = o.dump();
            save_now_ = unsaved_ = false;
            saved_ms_ = now_ms;
        }
    }
    if (!save.empty()) persist_(save);
}

FlowStatus FlowMeter::status() const {
    std::lock_guard<std::mutex> lk(mu_);
    FlowStatus s;
    s.state = cfg_.enabled ? state_ : FlowState::Off;
    s.input = cfg_.input;
    s.total_l = total_l_;
    s.total_since_utc = total_since_;
    s.pulses = m_pulses_;
    s.flow_ms = m_flow_ms_;
    s.elapsed_ms = m_elapsed_ms_;
    s.litres = flow_litres(cfg_, m_pulses_, m_flow_ms_);
    if (cfg_.enabled && cfg_.input != selected_) s.state = FlowState::Starting;  // the next step() takes the input over
    s.has_rate = s.state == FlowState::Flowing || s.state == FlowState::NoPulses;
    if (s.state == FlowState::Flowing && window_.size() >= 2) {
        const Point &a = window_.front(), &b = window_.back();
        s.hz = static_cast<double>(b.pulses - a.pulses) * 1000.0 / static_cast<double>(b.ms - a.ms);
        s.lpm = flow_lpm(cfg_, s.hz);
    }
    return s;
}

Json flow_json(const FlowStatus& s) {
    Json o = Json::object();
    jadd_int(o.get(), "input", s.input);
    jadd_str(o.get(), "state", to_string(s.state));
    if (s.has_rate) {
        jadd_num(o.get(), "hz", rounded(s.hz, 10));
        jadd_num(o.get(), "lpm", rounded(s.lpm, 100));
    }
    jadd_num(o.get(), "total_l", rounded(s.total_l, 1000));
    if (s.total_since_utc) jadd_int(o.get(), "total_since_utc", s.total_since_utc);
    else jadd_null(o.get(), "total_since_utc");
    cJSON* m = cJSON_AddObjectToObject(o.get(), "measurement");
    jadd_int(m, "pulses", s.pulses);
    jadd_num(m, "flow_s", static_cast<double>(s.flow_ms) / 1000.0);
    jadd_num(m, "elapsed_s", static_cast<double>(s.elapsed_ms) / 1000.0);
    jadd_num(m, "litres", rounded(s.litres, 1000));
    return o;
}

}  // namespace gc
