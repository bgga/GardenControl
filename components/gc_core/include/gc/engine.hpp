// Engine: owner-thread loop wrapping the Controller. Platform code calls step() from one task/thread.
// Other threads interact only through bus() and snapshot().
#pragma once

#include <functional>
#include <memory>
#include <mutex>

#include "gc/commands.hpp"
#include "gc/controller.hpp"
#include "gc/hal.hpp"

namespace gc {

class Engine {
public:
    Engine(IClock& clock, SafeOutputs& outs, IInputDriver* inputs, EventLog& log, uint8_t input_channels);

    // Owner thread ------------------------------------------------------------
    void boot(ConfigPtr cfg, const BootInfo& info = BootInfo{});
    // Waits up to max_wait_ms for work, then processes STOP, inputs, commands and timers.
    void step(uint32_t max_wait_ms);
    Controller& controller() { return ctl_; }
    // Persist scheduler dedupe state (called from owner thread; must not block for long).
    void set_schedule_persist(std::function<void(const std::string&)> fn) { persist_ = std::move(fn); }
    // Persist the power-loss record (ADR-040): mode and watering progress. Same rules as above.
    void set_power_persist(std::function<void(const std::string&)> fn) { power_persist_ = std::move(fn); }
    // Persist the usage counters (ADR-043), at most once a minute after a change. Same rules as above.
    void set_usage_persist(std::function<void(const std::string&)> fn) { usage_persist_ = std::move(fn); }
    bool usage_persistent() const { return static_cast<bool>(usage_persist_); }  // set before the engine runs

    // Any thread ----------------------------------------------------------------
    CommandBus& bus() { return bus_; }
    std::shared_ptr<const StatusSnapshot> snapshot() const;
    IClock& clock() { return clock_; }

private:
    void publish(uint64_t now, const WallTime& wt, bool force);
    void process_stop(uint64_t now, const WallTime& wt);

    IClock& clock_;
    IInputDriver* inputs_;
    Controller ctl_;
    CommandBus bus_;
    mutable std::mutex snap_mu_;
    std::shared_ptr<const StatusSnapshot> snap_;
    uint32_t published_version_ = 0;
    uint32_t stopped_gen_ = 0;  // last STOP generation processed
    uint64_t published_ms_ = 0;
    std::function<void(const std::string&)> persist_;
    std::function<void(const std::string&)> power_persist_;
    std::function<void(const std::string&)> usage_persist_;
};

}  // namespace gc
