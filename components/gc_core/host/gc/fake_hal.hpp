// Host-only fake drivers and clock with fault injection (tests + simulator). Never linked into firmware.
#pragma once

#include <atomic>
#include <mutex>
#include <string>

#include "gc/crypto.hpp"
#include "gc/hal.hpp"

namespace gc {

class FakeOutputDriver : public IOutputDriver {
public:
    FakeOutputDriver(std::string id, uint8_t channels, bool simulated = true)
        : id_(std::move(id)), n_(channels), sim_(simulated) {}
    const char* id() const override { return id_.c_str(); }
    uint8_t channel_count() const override { return n_; }
    bool simulated() const override { return sim_; }
    HalStatus set(uint8_t channel, bool on) override;
    HalStatus all_off() override;
    HalStatus read_back(uint32_t& mask) override;

    // Physical (simulated) relay state, including injected faults.
    uint32_t physical() const;
    // Fault injection
    void fail_writes(bool f) { fail_writes_ = f; }
    void fail_reads(bool f) { fail_reads_ = f; }
    // Channel stuck ON physically (contact welded) – register readback still follows writes.
    void stick_on(uint8_t channel, bool stuck);
    // Register silently loses writes for a channel (readback mismatch).
    void corrupt_register(uint8_t channel, bool on);
    uint32_t writes() const { return writes_; }
    // Expander power-on reset: register cleared, the driver notices and re-initialises.
    void power_on_reset() {
        std::lock_guard<std::mutex> lk(mu_);
        reg_ = 0;
        ++resets_;
    }
    uint32_t reset_count() const override { return resets_; }
    // Number of times more than one channel was simultaneously on (test observation).
    uint32_t max_simultaneous() const { return max_sim_; }

private:
    void observe();
    std::string id_;
    uint8_t n_;
    bool sim_;
    mutable std::mutex mu_;
    uint32_t reg_ = 0;
    uint32_t resets_ = 0;
    uint32_t stuck_ = 0;
    std::atomic<bool> fail_writes_{false};
    std::atomic<bool> fail_reads_{false};
    uint32_t writes_ = 0;
    uint32_t max_sim_ = 0;
};

class FakeInputDriver : public IInputDriver {
public:
    explicit FakeInputDriver(uint8_t channels) : n_(channels) {}
    uint8_t channel_count() const override { return n_; }
    HalStatus read(uint32_t& mask) override;
    void set(uint8_t channel, bool active);
    void fail(bool f) { fail_ = f; }

private:
    uint8_t n_;
    std::atomic<uint32_t> mask_{0};
    std::atomic<bool> fail_{false};
};

// Pulses are added by the test or the simulator; like the hardware it counts only while an input is selected.
class FakePulseCounter : public IPulseCounter {
public:
    bool select(uint8_t channel) override {
        channel_ = channel;
        count_ = 0;
        ++selects_;
        return !fail_;
    }
    bool read(uint32_t& pulses) override {
        pulses = count_;
        return !fail_;
    }
    void add(uint32_t n) {
        if (channel_) count_ += n;
    }
    void fail(bool f) { fail_ = f; }
    uint8_t channel() const { return channel_; }
    uint32_t selects() const { return selects_; }

private:
    std::atomic<uint8_t> channel_{0};
    std::atomic<uint32_t> count_{0};
    std::atomic<uint32_t> selects_{0};
    std::atomic<bool> fail_{false};
};

// Manually driven clock for deterministic tests.
class FakeClock : public IClock {
public:
    uint64_t mono_ms() override { return mono_.load(); }
    WallTime wall() override {
        std::lock_guard<std::mutex> lk(mu_);
        return wall_;
    }
    void advance_ms(uint64_t ms) {
        mono_ += ms;
        std::lock_guard<std::mutex> lk(mu_);
        if (wall_.valid) wall_.utc = base_utc_ + static_cast<int64_t>((mono_.load() - base_mono_) / 1000);
    }
    void set_wall(int64_t utc) {
        std::lock_guard<std::mutex> lk(mu_);
        wall_.valid = true;
        wall_.utc = utc;
        base_utc_ = utc;
        base_mono_ = mono_.load();
    }
    void invalidate_wall() {
        std::lock_guard<std::mutex> lk(mu_);
        wall_.valid = false;
    }

private:
    std::atomic<uint64_t> mono_{1000};
    std::mutex mu_;
    WallTime wall_;
    int64_t base_utc_ = 0;
    uint64_t base_mono_ = 0;
};

// Real host clock: steady_clock + system_clock, optionally offset (simulator time travel).
class HostClock : public IClock {
public:
    uint64_t mono_ms() override;
    WallTime wall() override;
    void set_offset_s(int64_t off) { offset_s_ = off; }
    int64_t offset_s() const { return offset_s_.load(); }
    void set_valid(bool v) { valid_ = v; }

private:
    std::atomic<int64_t> offset_s_{0};
    std::atomic<bool> valid_{true};
};

// OS randomness (getrandom). Aborts if the OS RNG is unavailable rather than returning weak data.
class HostRandom : public IRandom {
public:
    void fill(uint8_t* out, size_t n) override;
};

// Deterministic generator for tests only.
class SeqRandom : public IRandom {
public:
    void fill(uint8_t* out, size_t n) override {
        for (size_t i = 0; i < n; ++i) out[i] = static_cast<uint8_t>(next_++ * 37 + 11);
    }

private:
    uint32_t next_ = 0;
};

}  // namespace gc
