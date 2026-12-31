// Pulse flow meter on a digital input (ADR-063): pulse rate, flow and volume.
//
// The hardware counts the pulses, step() only reads the count, so neither the engine nor the network can lose any.
// Informational: no irrigation decision depends on it. Without pulses the water may stand still or the sensor may be
// disconnected; the two cannot be told apart, so the state says "no pulses" and never "no flow".
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "gc/config.hpp"
#include "gc/hal.hpp"
#include "gc/json.hpp"

namespace gc {

enum class FlowState : uint8_t {
    Off,       // not configured
    Starting,  // the first measuring window is not complete yet
    Flowing,
    NoPulses,  // still water, a disconnected sensor or one without supply
    Error,     // the pulse counter does not work
};
const char* to_string(FlowState s);

struct FlowStatus {
    FlowState state = FlowState::Off;
    uint8_t input = 0;
    bool has_rate = false;  // hz and lpm are a measurement
    double hz = 0;          // average of the last kWindowMs
    double lpm = 0;
    double total_l = 0;
    int64_t total_since_utc = 0;  // 0 = the clock was not known yet
    // Measurement for the calibration, since start_measurement() or the last restart.
    uint32_t pulses = 0;
    uint64_t flow_ms = 0;     // time with pulses
    uint64_t elapsed_ms = 0;
    double litres = 0;        // by the present calibration
};

// Manufacturers of turbine sensors give the pulse rate as F = K * Q + offset (YF-B10: F = 8 * Q - 4, Hz and l/min).
double flow_lpm(const FlowCfg& c, double hz);  // 0 without pulses, never negative
double flow_litres(const FlowCfg& c, uint64_t pulses, uint64_t flow_ms);

class FlowMeter {
public:
    static constexpr uint32_t kPeriodMs = 500;       // step() period
    static constexpr uint32_t kWindowMs = 2000;      // averaging: 0.5 Hz of resolution, about 0.06 l/min for a YF-B10
    static constexpr uint32_t kSavePeriodMs = 60000;  // the total is saved at most this often
    static constexpr uint32_t kRetryMs = 10000;      // a counter that failed is tried again

    explicit FlowMeter(IPulseCounter& counter) : counter_(counter) {}

    // Any thread.
    void configure(const FlowCfg& cfg);
    FlowStatus status() const;
    void start_measurement();
    void reset_total();
    void restart();  // simulated reboot: only the total survives

    // Before the first step().
    bool import_total(const std::string& s);
    void set_persist(std::function<void(const std::string&)> fn) { persist_ = std::move(fn); }

    // Flow task only.
    void step(uint64_t now_ms, const WallTime& wall);

private:
    struct Point {
        uint64_t ms;
        uint64_t pulses;
    };
    void select(uint64_t now_ms);
    void sample(uint64_t now_ms);
    void clear_measurement();

    IPulseCounter& counter_;
    std::function<void(const std::string&)> persist_;
    mutable std::mutex mu_;
    FlowCfg cfg_;
    FlowState state_ = FlowState::Off;
    uint8_t selected_ = 0;       // input the counter was told to count
    bool select_ok_ = false;
    uint64_t select_ms_ = 0;
    bool has_last_ = false;
    uint32_t last_count_ = 0;
    uint64_t last_ms_ = 0;
    uint64_t seen_ = 0;          // pulses since the counter was selected
    std::vector<Point> window_;
    bool flowing_ = false;
    uint64_t gap_ms_ = 0;        // since the last sample with a pulse
    uint32_t m_pulses_ = 0;
    uint64_t m_flow_ms_ = 0;
    uint64_t m_elapsed_ms_ = 0;
    double total_l_ = 0;
    int64_t total_since_ = 0;
    bool unsaved_ = false;
    bool save_now_ = false;
    uint64_t saved_ms_ = 0;
};

Json flow_json(const FlowStatus& s);  // GET status "flow" (docs/API.md)

}  // namespace gc
