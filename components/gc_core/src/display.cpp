#include "gc/display.hpp"

#include <algorithm>
#include <cstring>

#include "gc/crypto.hpp"
#include "gc/signals.hpp"

namespace gc {

const char* to_string(DisplayState s) {
    switch (s) {
        case DisplayState::Off: return "off";
        case DisplayState::Ok: return "ok";
        case DisplayState::Error: return "error";
    }
    return "?";
}

Json display_json(const DisplayStatus& s, bool simulated) {
    Json o = Json::object();
    jadd_bool(o.get(), "simulated", simulated);
    jadd_str(o.get(), "state", to_string(s.state));
    jadd_str(o.get(), "chip", to_string(s.chip));
    jadd_int(o.get(), "address", s.address);
    jadd_str(o.get(), "screen", to_string(s.screen));
    jadd_bool(o.get(), "asleep", s.asleep);
    jadd_int(o.get(), "brightness_pct", s.brightness_pct);
    jadd_int(o.get(), "errors", s.errors);
    jadd_int(o.get(), "starts", s.starts);
    jadd_int(o.get(), "width", Canvas::kWidth);
    jadd_int(o.get(), "height", Canvas::kHeight);
    jadd_str(o.get(), "frame", to_hex(s.frame.data(), s.frame.size()));
    return o;
}

DisplayStatus DisplayRunner::status() const {
    std::lock_guard<std::mutex> lk(mu_);
    return status_;
}

void DisplayRunner::read_events(const EventLog& log) {
    constexpr size_t kBatch = 16;
    for (;;) {
        const std::vector<Event> ev = log.since(event_seq_, kBatch);
        for (const Event& e : ev) {
            event_seq_ = e.seq;
            const bool running = open_run_.valid;
            if (e.type == EventType::ProgramStarted) {
                open_run_ = LastRun{};
                open_run_.valid = true;
                open_run_.program_id = e.program_id;
                open_run_.start_utc = e.utc;
                open_zones_.clear();
            } else if (e.type == EventType::ZoneStopped && e.program_id == 0) {
                last_ = LastRun{};
                last_.valid = true;
                last_.zone_id = e.zone_id;
                last_.start_utc = e.utc ? e.utc - static_cast<int64_t>(e.value) : 0;
                last_.end_utc = e.utc;
                last_.code = e.code;
            } else if (e.type == EventType::ZoneStopped && running && e.program_id == open_run_.program_id && e.value > 0) {
                open_zones_.insert(e.zone_id);
                if (e.code == "stop_all" || e.code == "fault") open_run_.code = e.code;  // no ProgramFinished follows
            }
            if (!running || !open_run_.valid || e.type == EventType::ProgramStarted) continue;
            const bool finished = e.type == EventType::ProgramFinished && e.program_id == open_run_.program_id;
            if (!finished && e.type != EventType::StopAll && open_run_.code != "fault") continue;
            if (finished) open_run_.code = e.code;
            else if (open_run_.code.empty()) open_run_.code = "stop_all";
            open_run_.end_utc = e.utc;
            open_run_.zones_done = open_zones_.size();
            last_ = open_run_;
            open_run_ = LastRun{};
        }
        if (ev.size() < kBatch) return;
    }
}

// Position in the running program. The controller does not keep the number of steps, so the longest queue seen counts.
void DisplayRunner::track_run(const StatusSnapshot& s) {
    const RunItem* it = s.has_current ? &s.current : s.queue.empty() ? nullptr : &s.queue.front();
    if (!it || it->program_run == 0) {
        run_id_ = 0;
        run_pos_ = run_total_ = 0;
        return;
    }
    size_t left = s.has_current ? 1 : 0;
    for (const RunItem& q : s.queue) left += q.program_run == it->program_run ? 1 : 0;
    if (it->program_run != run_id_) {
        run_id_ = it->program_run;
        run_total_ = 0;
    }
    run_total_ = std::max(run_total_, left);
    run_pos_ = run_total_ - left + 1;
}

void DisplayRunner::track_trend(uint64_t now, const DisplayCfg& c) {
    const SensorView* v = trend_sensor(c, sensors_);
    const uint16_t id = v ? v->cfg.id : 0;
    if (id != trend_.sensor) {
        trend_ = SensorTrend{};
        trend_.sensor = id;
        trend_ms_ = 0;
    }
    if (!v || (!trend_.points.empty() && now - trend_ms_ < SensorTrend::kStepMs)) return;
    if (v->reading.state == SensorState::Waiting && trend_.points.empty()) return;  // the bus has just started
    trend_ms_ = now;
    if (trend_.points.size() >= SensorTrend::kPoints) trend_.points.erase(trend_.points.begin());
    trend_.points.push_back({v->reading.has_value, v->reading.value});
}

bool DisplayRunner::activity(const StatusSnapshot& s) {
    uint32_t newest = 0;
    for (const Alarm* a : display_alarms(s)) newest = std::max(newest, a->id);
    bool arm = false;
    for (const InputState& i : s.inputs) arm = arm || (i.function == InputFunction::Arm && i.enabled && i.valid && i.active);
    const bool busy = s.phase != Phase::Idle;
    const bool act = !started_ || newest > prev_alarm_ || (arm && !prev_arm_) || busy || busy != prev_busy_ || s.mode != prev_mode_;
    prev_alarm_ = std::max(newest, prev_alarm_);
    prev_arm_ = arm;
    prev_busy_ = busy;
    prev_mode_ = s.mode;
    return act;
}

std::vector<DisplayScreen> DisplayRunner::candidates(uint64_t now, const DisplayModel& m) const {
    const StatusSnapshot& s = *m.snap;
    const DisplayCfg& c = s.config->display;
    if (now < test_until_) return {DisplayScreen::Test};
    const auto alarms = display_alarms(s);
    if (!alarms.empty() && alarms.front()->severity == Severity::Critical) return {DisplayScreen::Alarm};
    std::vector<DisplayScreen> v;
    if (s.phase != Phase::Idle) {
        if (c.rain && s.rain_interrupt_in_s >= 0) return {DisplayScreen::Rain};
        if (s.phase == Phase::Soak && c.soak) {
            v = {DisplayScreen::Soak};
        } else {
            if (c.watering != DisplayWatering::Queue) v.push_back(DisplayScreen::Watering);
            if (c.watering != DisplayWatering::Time) v.push_back(DisplayScreen::Queue);
        }
    } else {
        if (c.disarmed && (s.mode == Mode::Disarmed || s.mode == Mode::Fault)) v.push_back(DisplayScreen::Disarmed);
        for (const DisplayPageCfg& p : c.pages)
            if (p.enabled && screen_available(idle_screen(p.page), m)) v.push_back(idle_screen(p.page));
        if (v.empty()) v.push_back(DisplayScreen::Info);
    }
    if (alarms.empty()) return v;
    std::vector<DisplayScreen> mixed;  // a warning takes every other turn and does not hide the watering
    for (DisplayScreen x : v) {
        mixed.push_back(DisplayScreen::Alarm);
        mixed.push_back(x);
    }
    return mixed;
}

void DisplayRunner::stop_panel() {
    if (panel_up_) panel_.set_power(false);
    panel_.end();
    panel_up_ = powered_ = sent_valid_ = false;
    contrast_ = -1;
    failures_ = 0;
    address_ = 0;
}

void DisplayRunner::fail(uint64_t now, bool at_once) {
    std::lock_guard<std::mutex> lk(mu_);
    ++status_.errors;
    sent_valid_ = false;  // unknown content: the next image goes out whole
    if (++failures_ < kMaxFailures && !at_once) return;
    panel_.end();
    panel_up_ = powered_ = false;
    contrast_ = -1;
    failures_ = 0;
    address_ = 0;
    retry_ms_ = now + kRetryMs;
}

void DisplayRunner::output(uint64_t now, const DisplayCfg& c, bool awake, uint8_t pct) {
    if (!awake) {
        if (panel_up_ && powered_) {
            if (!panel_.set_power(false)) return fail(now, false);
            powered_ = false;
        }
        return;
    }
    // Every wake-up starts the panel anew: one that lost its supply meanwhile would answer, but stay dark.
    if (!panel_up_ || !powered_) {
        if (!panel_up_ && now < retry_ms_) return;
        uint8_t found = 0;
        if (!panel_.begin(c.chip, c.address, c.rotate, found)) return fail(now, true);
        panel_up_ = true;
        address_ = found;
        sent_valid_ = false;
        contrast_ = -1;
        std::lock_guard<std::mutex> lk(mu_);
        ++status_.starts;
    }
    const int contrast = pct * 255 / 100;
    if (contrast != contrast_) {
        if (!panel_.set_contrast(static_cast<uint8_t>(contrast))) return fail(now, false);
        contrast_ = contrast;
    }
    const Canvas::Frame& f = canvas_.frame();
    for (size_t p = 0; p < Canvas::kPages; ++p) {
        const size_t at = p * Canvas::kWidth;
        if (sent_valid_ && std::memcmp(&f[at], &sent_[at], Canvas::kWidth) == 0) continue;
        if (!panel_.write_page(static_cast<uint8_t>(p), &f[at])) return fail(now, false);
    }
    sent_ = f;
    sent_valid_ = true;
    if (!powered_) {  // the image is complete: no flash of old content
        if (!panel_.set_power(true)) return fail(now, false);
        powered_ = true;
    }
    failures_ = 0;
}

void DisplayRunner::step(uint64_t now, const std::shared_ptr<const StatusSnapshot>& snap, const EventLog& log) {
    if (!snap || !snap->config) return;
    if (restart_req_.exchange(false)) {
        last_ = open_run_ = LastRun{};
        trend_ = SensorTrend{};
        prev_alarm_ = 0;
        started_ = false;
    }
    const DisplayCfg& c = snap->config->display;
    if (snap->config != cfg_seen_) {
        cfg_seen_ = snap->config;
        if (!parse_posix_tz(cfg_seen_->time.tz_posix, tz_)) tz_ = PosixTz{};
        const Json all = config_to_json(*cfg_seen_);
        std::string mine = json_dump(cJSON_GetObjectItemCaseSensitive(all.get(), "display"));
        if (mine != cfg_json_) {  // apply at once, also a new address during the pause after a failure
            cfg_json_ = std::move(mine);
            stop_panel();
            retry_ms_ = 0;
            wake_ms_ = now;
            slot_ms_ = now;
            pos_ = 0;
        }
    }
    read_events(log);  // also while switched off: the last watering is known when the display is switched on
    track_run(*snap);
    const bool next = next_req_.exchange(false);
    const bool test = test_req_.exchange(false);
    if (activity(*snap) || next || test) wake_ms_ = now;
    started_ = true;
    if (!c.enabled) {
        std::lock_guard<std::mutex> lk(mu_);
        const uint32_t errors = status_.errors, starts = status_.starts;
        status_ = DisplayStatus{};
        status_.chip = c.chip;
        status_.errors = errors;
        status_.starts = starts;
        return;
    }
    if (test) test_until_ = now + kTestMs;

    if (!have_sources_ || now - sources_ms_ >= kSourcePeriodMs) {
        have_sources_ = true;
        sources_ms_ = now;
        sensors_ = src_.sensors ? src_.sensors() : std::vector<SensorView>{};
        net_ = src_.net ? src_.net() : DisplayNet{};
        track_trend(now, c);
    }

    const bool awake = c.off_min == 0 || now - wake_ms_ < c.off_min * 60000ull;
    DisplayScreen screen = DisplayScreen::None;
    canvas_.clear();
    uint8_t pct = c.brightness_pct;
    if (awake) {
        DisplayModel m;
        m.snap = snap.get();
        m.tz = tz_;
        if (snap->wall.valid) m.local = to_local(tz_, snap->wall.utc);
        m.sensors = sensors_;
        m.trend = &trend_;
        m.last = last_;
        m.net = net_;
        m.version = src_.version;
        m.run_pos = run_pos_;
        m.run_total = run_total_;

        std::vector<DisplayScreen> list = candidates(now, m);
        if (list != list_) {  // something changed: stay on the screen when it is still due, otherwise start over
            const DisplayScreen shown = pos_ < list_.size() ? list_[pos_] : DisplayScreen::None;
            const auto it = std::find(list.begin(), list.end(), shown);
            const bool keep = it != list.end() && list.front() == list_.front();
            pos_ = keep ? static_cast<size_t>(it - list.begin()) : 0;
            if (!keep) slot_ms_ = now;
            list_ = std::move(list);
        }
        if (next || now - slot_ms_ >= c.page_s * 1000ull) {
            pos_ = (pos_ + 1) % list_.size();
            slot_ms_ = now;
            ++turn_;
        }
        screen = list_[pos_];
        m.alarm = list_.size() > 1 ? turn_ / 2 : turn_;
        draw_screen(canvas_, screen, m);

        const SignalsCfg& q = snap->config->signals;
        if (c.night_dim && q.quiet_enabled && snap->wall.valid &&
            in_quiet_window(m.local.hour * 60 + m.local.minute, q.quiet_start_min, q.quiet_end_min))
            pct = c.night_pct;
    }
    output(now, c, awake, pct);

    std::lock_guard<std::mutex> lk(mu_);
    status_.state = panel_up_ ? DisplayState::Ok : now < retry_ms_ ? DisplayState::Error : status_.state;
    status_.chip = c.chip;
    status_.address = address_;
    status_.screen = screen;
    status_.asleep = !awake;
    status_.brightness_pct = awake ? pct : 0;
    status_.frame = canvas_.frame();
}

}  // namespace gc
