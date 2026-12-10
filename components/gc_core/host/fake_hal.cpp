#include "gc/fake_hal.hpp"

#include <sys/random.h>

#include <cerrno>
#include <cstdlib>

#include <chrono>

namespace gc {

static int popcount32(uint32_t v) {
    int n = 0;
    while (v) {
        v &= v - 1;
        ++n;
    }
    return n;
}

void FakeOutputDriver::observe() {
    uint32_t phys = reg_ | stuck_;
    uint32_t n = static_cast<uint32_t>(popcount32(phys));
    if (n > max_sim_) max_sim_ = n;
}

HalStatus FakeOutputDriver::set(uint8_t channel, bool on) {
    if (channel < 1 || channel > n_) return HalStatus::NotAvailable;
    if (fail_writes_) return HalStatus::Error;
    std::lock_guard<std::mutex> lk(mu_);
    ++writes_;
    uint32_t bit = 1u << (channel - 1);
    reg_ = on ? (reg_ | bit) : (reg_ & ~bit);
    observe();
    return HalStatus::Ok;
}

HalStatus FakeOutputDriver::all_off() {
    if (fail_writes_) return HalStatus::Error;
    std::lock_guard<std::mutex> lk(mu_);
    ++writes_;
    reg_ = 0;
    return HalStatus::Ok;
}

HalStatus FakeOutputDriver::read_back(uint32_t& mask) {
    if (fail_reads_) return HalStatus::Error;
    std::lock_guard<std::mutex> lk(mu_);
    mask = reg_;
    return HalStatus::Ok;
}

uint32_t FakeOutputDriver::physical() const {
    std::lock_guard<std::mutex> lk(mu_);
    return reg_ | stuck_;
}

void FakeOutputDriver::stick_on(uint8_t channel, bool stuck) {
    std::lock_guard<std::mutex> lk(mu_);
    uint32_t bit = 1u << (channel - 1);
    stuck_ = stuck ? (stuck_ | bit) : (stuck_ & ~bit);
    observe();
}

void FakeOutputDriver::corrupt_register(uint8_t channel, bool on) {
    std::lock_guard<std::mutex> lk(mu_);
    uint32_t bit = 1u << (channel - 1);
    reg_ = on ? (reg_ | bit) : (reg_ & ~bit);
    observe();
}

HalStatus FakeInputDriver::read(uint32_t& mask) {
    if (fail_) return HalStatus::Error;
    mask = mask_.load();
    return HalStatus::Ok;
}

void FakeInputDriver::set(uint8_t channel, bool active) {
    if (channel < 1 || channel > n_) return;
    uint32_t bit = 1u << (channel - 1);
    uint32_t m = mask_.load();
    mask_.store(active ? (m | bit) : (m & ~bit));
}

uint64_t HostClock::mono_ms() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

WallTime HostClock::wall() {
    using namespace std::chrono;
    WallTime w;
    w.valid = valid_.load();
    w.utc = static_cast<int64_t>(duration_cast<seconds>(system_clock::now().time_since_epoch()).count()) +
            offset_s_.load();
    return w;
}

void HostRandom::fill(uint8_t* out, size_t n) {
    size_t done = 0;
    while (done < n) {
        ssize_t r = getrandom(out + done, n - done, 0);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            abort();
        }
        done += static_cast<size_t>(r);
    }
}

}  // namespace gc
