// Simulated Waveshare Modbus RTU Relay slave (protocol V3 subset) behind an in-process transport.
// SIMULATOR/TEST ONLY. Models latching relays: coil state survives "bus loss".
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

#include "gc/modbus.hpp"

namespace gc {

class FakeModbusRelaySlave : public IModbusTransport {
public:
    explicit FakeModbusRelaySlave(uint8_t address = 1, uint8_t channels = 8) : addr_(address), n_(channels) {}
    size_t transact(const uint8_t* req, size_t req_len, uint8_t* resp, size_t resp_cap, uint32_t timeout_ms) override;

    uint32_t coils() const;  // physical relay state (bit0 = relay 1)
    uint32_t frames() const { return frames_; }
    // Fault injection
    void set_offline(bool v) { offline_ = v; }          // no reply at all (cable cut / power loss)
    void corrupt_replies(uint32_t n) { corrupt_ = n; }  // next n replies with a broken CRC
    void exception_next(uint8_t code) { exc_ = code; }  // next request answered with an exception
    void ignore_writes(bool v) { ignore_writes_ = v; }  // ACKs writes without switching (readback mismatch)
    void force_coils(uint32_t m);                       // manual operation / power restore of the module

private:
    uint8_t addr_;
    uint8_t n_;
    mutable std::mutex mu_;
    uint32_t coils_ = 0;
    std::atomic<uint32_t> frames_{0};
    std::atomic<bool> offline_{false};
    std::atomic<uint32_t> corrupt_{0};
    std::atomic<uint8_t> exc_{0};
    std::atomic<bool> ignore_writes_{false};
};

// Simulated Waveshare Modbus RTU Analog Input 8CH (SKU 25821, protocol V2 subset). Writes are counted; only the device
// address can be written (ADR-056), everything else is answered with an exception.
class FakeAnalog8Slave : public IModbusTransport {
public:
    explicit FakeAnalog8Slave(uint8_t address = 1) : addr_(address) {}
    size_t transact(const uint8_t* req, size_t req_len, uint8_t* resp, size_t resp_cap, uint32_t timeout_ms) override;

    void set_value(uint8_t channel, uint16_t v) { values_[(channel - 1) & 7] = v; }  // 1..8, unit by range
    void set_range(uint8_t channel, uint16_t code) { ranges_[(channel - 1) & 7] = code; }
    void set_offline(bool v) { offline_ = v; }
    void corrupt_replies(uint32_t n) { corrupt_ = n; }
    uint32_t writes() const { return writes_; }
    uint8_t address() const { return addr_; }
    void set_address(uint8_t a) { addr_ = a; }
    void ignore_writes(bool v) { ignore_writes_ = v; }  // acknowledges a new address without taking it

private:
    std::atomic<uint8_t> addr_;
    std::atomic<bool> ignore_writes_{false};
    std::atomic<uint16_t> values_[8] = {};
    std::atomic<uint16_t> ranges_[8] = {{2}, {2}, {2}, {2}, {2}, {2}, {2}, {2}};  // 0-20 mA, as in the vendor's example
    std::atomic<bool> offline_{false};
    std::atomic<uint32_t> corrupt_{0};
    std::atomic<uint32_t> writes_{0};
};

}  // namespace gc
