#include "gc/modbus_async.hpp"

#include <chrono>

namespace gc {

AsyncModbusRelayDriver::AsyncModbusRelayDriver(std::string id, ModbusWorker& worker, IClock& clock,
                                               uint8_t slave_addr, uint8_t channels, bool simulated)
    : id_(std::move(id)), w_(worker), clock_(clock), addr_(slave_addr), n_(channels > 8 ? 8 : channels),
      sim_(simulated) {}

void AsyncModbusRelayDriver::wake() { w_.wake(); }

HalStatus AsyncModbusRelayDriver::set(uint8_t channel, bool on) {
    if (channel < 1 || channel > n_) return HalStatus::Error;
    if (w_.outputs_locked()) return HalStatus::NotAvailable;
    const uint32_t bit = 1u << (channel - 1);
    HalStatus st;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (!online_) {
            // Unreachable module: an ON is never queued for later; an OFF is kept so the worker applies it
            // as soon as the bus is back. Either way the caller must treat the output as not confirmed.
            if (!on && (desired_ & bit)) {
                desired_ &= ~bit;
                ++seq_;
                if (!pending_since_) pending_since_ = clock_.mono_ms();
            }
            return HalStatus::Timeout;
        }
        uint32_t next = on ? (desired_ | bit) : (desired_ & ~bit);
        if (next != desired_) {
            desired_ = next;
            ++seq_;
            if (!pending_since_) pending_since_ = clock_.mono_ms();
        }
        st = HalStatus::Ok;
    }
    wake();
    return st;
}

HalStatus AsyncModbusRelayDriver::all_off() {
    if (w_.outputs_locked()) return HalStatus::NotAvailable;
    bool online;
    {
        std::lock_guard<std::mutex> lk(mu_);
        // Always (re)issue: also clears coils that are on without being desired.
        desired_ = 0;
        ++seq_;
        if (!pending_since_) pending_since_ = clock_.mono_ms();
        online = online_;
    }
    wake();
    return online ? HalStatus::Ok : HalStatus::Timeout;
}

HalStatus AsyncModbusRelayDriver::read_back(uint32_t& mask) {
    if (w_.outputs_locked()) return HalStatus::NotAvailable;
    const uint64_t now = clock_.mono_ms();
    std::lock_guard<std::mutex> lk(mu_);
    if (!ever_) return HalStatus::Timeout;
    const bool settled = desired_ == confirmed_ && applied_seq_ == seq_;
    if (!settled && pending_since_ && now - pending_since_ < kSettleMs) {
        mask = desired_;  // command in flight
        return HalStatus::Ok;
    }
    if (!settled) {
        mask = confirmed_;  // not applied in time: report the last known physical state
        return HalStatus::Ok;
    }
    if (!online_ || now - confirmed_ms_ > kStaleMs) return HalStatus::Timeout;
    mask = confirmed_;
    return HalStatus::Ok;
}

bool AsyncModbusRelayDriver::pending() {
    std::lock_guard<std::mutex> lk(mu_);
    return !(desired_ == confirmed_ && applied_seq_ == seq_);
}

ModbusModuleStatus AsyncModbusRelayDriver::status() const {
    const uint64_t now = clock_.mono_ms();
    std::lock_guard<std::mutex> lk(mu_);
    ModbusModuleStatus s;
    s.id = id_;
    s.address = addr_;
    s.online = online_;
    s.ever_confirmed = ever_;
    s.locked = w_.outputs_locked();
    s.desired = desired_;
    s.confirmed = confirmed_;
    s.confirmed_age_ms = ever_ ? now - confirmed_ms_ : UINT64_MAX;
    s.pending = !(desired_ == confirmed_ && applied_seq_ == seq_);
    s.version = version_;
    s.failed_cycles = failed_cycles_;
    s.unsolicited_off = unsolicited_off_;
    return s;
}

namespace {

// Switches off `bits` (OFF before anything else). One "all relays off" frame when nothing may stay on.
bool write_off(ModbusMaster& bus, uint8_t addr, uint8_t n, uint32_t bits, uint32_t keep_on) {
    if (!bits) return true;
    if (keep_on == 0) return bus.write_coil(addr, 0x00FF, 0x0000) == HalStatus::Ok;
    for (uint8_t ch = 0; ch < n; ++ch)
        if ((bits & (1u << ch)) && bus.write_coil(addr, ch, 0x0000) != HalStatus::Ok) return false;
    return true;
}

}  // namespace

void AsyncModbusRelayDriver::service(ModbusMaster& bus, bool locked, uint64_t now) {
    uint32_t want, seq, conf;
    bool ever, poll_due, need_version, new_command;
    {
        std::lock_guard<std::mutex> lk(mu_);
        want = desired_;
        seq = seq_;
        conf = confirmed_;
        ever = ever_;
        new_command = seq_ != applied_seq_;
        // An unreachable module is polled less often (it costs 2 x timeout per poll); commands are
        // still sent immediately.
        poll_due = !ever_ || now - last_poll_ms_ >= (online_ ? ModbusWorker::kPollMs : ModbusWorker::kOfflinePollMs);
        need_version = !version_tried_;
    }
    if (!(poll_due || (new_command && !locked))) return;  // nothing to do this cycle

    bool ok = true;
    bool acted = false;
    // 1. A fresh engine command: apply the difference to the last confirmed state, OFF before ON.
    //    ON bits are written only here, i.e. only for a command that has not been applied yet.
    if (!locked && ever && new_command) {
        ok = write_off(bus, addr_, n_, conf & ~want, want);
        for (uint8_t ch = 0; ch < n_ && ok; ++ch) {
            if (!((want & ~conf) & (1u << ch))) continue;
            {
                // A newer command (e.g. STOP) arrived meanwhile: do not switch anything on, start over.
                std::lock_guard<std::mutex> lk(mu_);
                if (seq_ != seq) {
                    ok = false;
                    break;
                }
            }
            ok = bus.write_coil(addr_, ch, 0xFF00) == HalStatus::Ok;
        }
        acted = ok;
        if (!ok) {
            std::lock_guard<std::mutex> lk(mu_);
            if (seq_ != seq) ok = true;  // superseded, not a bus failure: verify below, apply next cycle
        }
    }
    // 2. Verify / poll.
    uint32_t coils = 0;
    bool read_ok = ok && bus.read_coils(addr_, 0x0000, n_, coils) == HalStatus::Ok;
    // 3. Relays that are on without being desired (manual switch, module power restore, lost frame):
    //    switch them off at once. The safe direction only; a missing ON is reported, never re-applied.
    uint32_t unsolicited = 0;
    if (read_ok && !locked && ever) {
        unsolicited = coils & ~want;
        if (unsolicited) {
            uint32_t c2 = 0;
            read_ok = write_off(bus, addr_, n_, unsolicited, want & coils) &&
                      bus.read_coils(addr_, 0x0000, n_, c2) == HalStatus::Ok;
            coils = c2;
        }
    }
    uint16_t ver = 0;
    if (read_ok && need_version) bus.read_holding(addr_, 0x8000, ver);  // informational, tried once

    std::lock_guard<std::mutex> lk(mu_);
    last_poll_ms_ = now;
    if (!read_ok) {
        ++failed_cycles_;
        if (++consecutive_fail_ >= kOfflineAfter) online_ = false;
        return;
    }
    confirmed_ = coils;
    confirmed_ms_ = now;
    online_ = true;
    consecutive_fail_ = 0;
    if (need_version) version_tried_ = true;
    if (ver) version_ = ver;
    if (unsolicited && !(new_command && acted)) ++unsolicited_off_;
    if (locked) {
        applied_seq_ = seq_;  // nothing is ever applied; keep the in-flight logic idle
    } else if (!ever) {
        // First contact: no command could be applied before (set() refuses while offline); anything
        // desired since is applied in the next cycle.
        ever_ = true;
    } else if (acted || !new_command) {
        applied_seq_ = seq;  // the sequence we acted on (a newer command stays pending)
    }
    ever_ = true;
    if (desired_ == confirmed_ && applied_seq_ == seq_) pending_since_ = 0;
}

ModbusWorker::ModbusWorker(ModbusMaster& bus, IClock& clock, bool outputs_locked)
    : bus_(bus), clock_(clock), locked_(outputs_locked) {}

void ModbusWorker::add(AsyncModbusRelayDriver* d) { drivers_.push_back(d); }

void ModbusWorker::run_once() {
    for (AsyncModbusRelayDriver* d : drivers_) d->service(bus_, locked_, clock_.mono_ms());
}

bool ModbusWorker::wait(uint32_t max_ms) {
    std::unique_lock<std::mutex> lk(mu_);
    cv_.wait_for(lk, std::chrono::milliseconds(max_ms), [this] { return work_ || stop_; });
    work_ = false;
    return !stop_;
}

void ModbusWorker::wake() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        work_ = true;
    }
    cv_.notify_one();
}

void ModbusWorker::stop() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        stop_ = true;
    }
    cv_.notify_all();
}

std::vector<ModbusModuleStatus> ModbusWorker::status() const {
    std::vector<ModbusModuleStatus> out;
    for (const AsyncModbusRelayDriver* d : drivers_) out.push_back(d->status());
    return out;
}

}  // namespace gc
