#include "gc/commands.hpp"

#include <chrono>

namespace gc {

const char* to_string(CmdType t) {
    switch (t) {
        case CmdType::Noop: return "noop";
        case CmdType::StartZone: return "start_zone";
        case CmdType::StopZone: return "stop_zone";
        case CmdType::StartProgram: return "start_program";
        case CmdType::StopProgram: return "stop_program";
        case CmdType::SetMode: return "set_mode";
        case CmdType::AckAlarm: return "ack_alarm";
        case CmdType::AckAllAlarms: return "ack_all_alarms";
        case CmdType::ApplyConfig: return "apply_config";
        case CmdType::SetManualDuration: return "set_manual_duration";
        case CmdType::ReportAlarm: return "report_alarm";
        case CmdType::ClearAlarm: return "clear_alarm";
        case CmdType::SetMaintenance: return "set_maintenance";
        case CmdType::StartServiceTest: return "start_service_test";
        case CmdType::StopServiceTest: return "stop_service_test";
        case CmdType::ResetUsage: return "reset_usage";
    }
    return "unknown";
}

CommandResult CommandBus::call(const Command& c, uint32_t timeout_ms) {
    auto slot = std::make_shared<Pending>();
    std::unique_lock<std::mutex> lk(mu_);
    if (q_.size() >= cap_) {
        dropped_++;
        CommandResult r;
        r.err = Err::Busy;
        return r;
    }
    q_.push_back({c, slot, stop_req_.load()});
    work_cv_.notify_all();
    bool ok = done_cv_.wait_for(lk, std::chrono::milliseconds(timeout_ms), [&] { return slot->done; });
    if (!ok && !slot->started) {
        slot->cancelled = true;  // the engine skips it: a timeout never turns into a late action
        CommandResult r;
        r.err = Err::Timeout;
        return r;
    }
    if (!ok) ok = done_cv_.wait_for(lk, std::chrono::milliseconds(2000), [&] { return slot->done; });
    if (!ok) {
        CommandResult r;
        r.err = Err::Timeout;
        return r;
    }
    return slot->result;
}

bool CommandBus::begin(const std::shared_ptr<Pending>& slot) {
    if (!slot) return true;
    std::lock_guard<std::mutex> lk(mu_);
    if (slot->cancelled) return false;
    slot->started = true;
    return true;
}

bool CommandBus::post(const Command& c) {
    std::lock_guard<std::mutex> lk(mu_);
    if (q_.size() >= cap_) {
        dropped_++;
        return false;
    }
    q_.push_back({c, nullptr, stop_req_.load()});
    work_cv_.notify_all();
    return true;
}

uint32_t CommandBus::request_stop(Origin o, uint64_t now_ms) {
    stop_origin_.store(static_cast<uint8_t>(o));
    stop_req_ms_.store(now_ms);
    uint32_t gen = stop_req_.fetch_add(1) + 1;
    {
        // Lock only to avoid a missed wake-up; STOP itself never waits on the queue.
        std::lock_guard<std::mutex> lk(mu_);
        work_cv_.notify_all();
    }
    return gen;
}

bool CommandBus::wait_stop_done(uint32_t gen, uint32_t timeout_ms) {
    std::unique_lock<std::mutex> lk(mu_);
    return done_cv_.wait_for(lk, std::chrono::milliseconds(timeout_ms),
                             [&] { return static_cast<int32_t>(stop_done_.load() - gen) >= 0; });
}

void CommandBus::wait_for_work(uint32_t timeout_ms) {
    std::unique_lock<std::mutex> lk(mu_);
    work_cv_.wait_for(lk, std::chrono::milliseconds(timeout_ms),
                      [&] { return !q_.empty() || stop_req_.load() != stop_done_.load(); });
}

bool CommandBus::take_stop(uint32_t& gen, Origin& origin, uint64_t& requested_ms) {
    uint32_t req = stop_req_.load();
    if (req == stop_done_.load()) return false;
    gen = req;
    origin = static_cast<Origin>(stop_origin_.load());
    requested_ms = stop_req_ms_.load();
    return true;
}

void CommandBus::stop_processed(uint32_t gen) {
    std::lock_guard<std::mutex> lk(mu_);
    stop_done_.store(gen);
    done_cv_.notify_all();
}

bool CommandBus::pop(Command& c, std::shared_ptr<Pending>& slot, uint32_t& stop_gen) {
    std::lock_guard<std::mutex> lk(mu_);
    if (q_.empty()) return false;
    c = std::move(q_.front().cmd);
    slot = std::move(q_.front().slot);
    stop_gen = q_.front().stop_gen;
    q_.pop_front();
    return true;
}

void CommandBus::complete(const std::shared_ptr<Pending>& slot, const CommandResult& r) {
    if (!slot) return;
    std::lock_guard<std::mutex> lk(mu_);
    slot->result = r;
    slot->done = true;
    done_cv_.notify_all();
}

size_t CommandBus::depth() const {
    std::lock_guard<std::mutex> lk(mu_);
    return q_.size();
}

}  // namespace gc
