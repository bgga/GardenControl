#include "gc/engine.hpp"

namespace gc {

Engine::Engine(IClock& clock, SafeOutputs& outs, IInputDriver* inputs, EventLog& log, uint8_t input_channels)
    : clock_(clock), inputs_(inputs), ctl_(outs, log, input_channels), bus_(16) {
    snap_ = std::make_shared<StatusSnapshot>();
}

void Engine::boot(ConfigPtr cfg, const BootInfo& info) {
    uint64_t now = clock_.mono_ms();
    WallTime wt = clock_.wall();
    ctl_.boot(std::move(cfg), info, now, wt);
    publish(now, wt, true);
}

void Engine::process_stop(uint64_t now, const WallTime& wt) {
    uint32_t gen = 0;
    Origin origin = Origin::System;
    uint64_t req_ms = 0;
    if (bus_.take_stop(gen, origin, req_ms)) {
        ctl_.stop_all(origin, "stop_all", now, wt, req_ms);
        stopped_gen_ = gen;
        publish(now, wt, true);  // readers see the stopped state before the caller is released
        bus_.stop_processed(gen);
    }
}

void Engine::step(uint32_t max_wait_ms) {
    bus_.wait_for_work(max_wait_ms);
    uint64_t now = clock_.mono_ms();
    WallTime wt = clock_.wall();

    process_stop(now, wt);

    if (inputs_) {
        uint32_t mask = 0;
        HalStatus st = inputs_->read(mask);
        ctl_.update_inputs(mask, st == HalStatus::Ok, now, wt);
    }

    for (int i = 0; i < 8; ++i) {
        Command c;
        std::shared_ptr<CommandBus::Pending> slot;
        uint32_t gen = 0;
        if (!bus_.pop(c, slot, gen)) break;
        process_stop(now, wt);  // STOP keeps priority between queued commands
        if (!bus_.begin(slot)) continue;  // caller timed out before we got to it: never execute
        CommandResult r;
        // STOP clears the queue: anything that could arm or start watering and was enqueued before the
        // last processed STOP is cancelled (alarms, acks, stops and config still go through).
        const bool actuating = c.type == CmdType::StartZone || c.type == CmdType::StartProgram ||
                               c.type == CmdType::StartServiceTest ||
                               (c.type == CmdType::SetMode && c.mode != Mode::Disarmed);
        if (actuating && static_cast<int32_t>(gen - stopped_gen_) < 0) {
            r.err = Err::CancelledByStop;
        } else {
            r = ctl_.handle(c, now, wt);
        }
        publish(now, wt, false);  // snapshot reflects the command before the caller gets the result
        bus_.complete(slot, r);
    }

    ctl_.tick(now, wt);
    process_stop(now, wt);

    if (persist_ && ctl_.scheduler().fired_dirty()) {
        persist_(ctl_.scheduler().export_fired());
        ctl_.scheduler().clear_dirty();
    }
    if (power_persist_ && ctl_.power_state_due(now)) power_persist_(ctl_.export_power_state(now, wt));
    if (usage_persist_ && ctl_.usage().save_due(now)) usage_persist_(ctl_.usage().export_state(now));
    publish(now, wt, false);
}

void Engine::publish(uint64_t now, const WallTime& wt, bool force) {
    if (!force && ctl_.version() == published_version_ && now - published_ms_ < 1000) return;
    auto s = std::make_shared<StatusSnapshot>();
    ctl_.fill(*s, now, wt);
    published_version_ = ctl_.version();
    published_ms_ = now;
    std::lock_guard<std::mutex> lk(snap_mu_);
    snap_ = std::move(s);
}

std::shared_ptr<const StatusSnapshot> Engine::snapshot() const {
    std::lock_guard<std::mutex> lk(snap_mu_);
    return snap_;
}

}  // namespace gc
