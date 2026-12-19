// Modbus RTU master (portable) and the Waveshare "Modbus RTU Relay" output driver (protocol V3).
//
// Register map source: https://www.waveshare.com/wiki/Modbus_RTU_Relay (V3), checked 2026-12-10:
//   FC05 coil 0x0000..0x0007 = relay 1..8 (FF00 on, 0000 off), FC05 coil 0x00FF = all relays,
//   FC01 start 0x0000 qty 8 = relay status (bit0 = relay 1), FC03 0x8000 = firmware version.
// Not used on purpose: "flash on/off" (0x02xx/0x04xx) — automatic switch-off is not documented.
//
// SAFETY: the documentation states no communication-loss timeout, and variant (C) uses latching relays
// that keep (and restore) their state without power. A Modbus relay can therefore stay ON when the bus,
// the controller or its power fails. Never use it for valves without an independent shut-off
// (docs/SAFETY.md, ADR-022). On the device the driver is not wired in this release.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>

#include "gc/hal.hpp"

namespace gc {

uint16_t modbus_crc16(const uint8_t* data, size_t len);

class IModbusTransport {
public:
    virtual ~IModbusTransport() = default;
    // Sends one complete RTU frame (CRC included) and collects the reply until the inter-frame gap or
    // timeout. Returns the number of reply bytes (0 = no reply). Must return within ~timeout_ms.
    virtual size_t transact(const uint8_t* req, size_t req_len, uint8_t* resp, size_t resp_cap,
                            uint32_t timeout_ms) = 0;
};

// Some RS485 transceivers return the master's own frame before the reply. A read request is never a valid reply
// to itself, so the first echoed read proves the echo. A reply to a write (FC05/06) does equal the request: there
// the copy is dropped only once reads have shown that this transceiver echoes.
class ModbusEchoFilter {
public:
    // Call when the line went idle after n received bytes. Returns the number of leading echo bytes to drop.
    size_t leading_echo(const uint8_t* req, size_t req_len, const uint8_t* buf, size_t n);
    bool seen() const { return seen_; }
    void reset() { seen_ = false; }

private:
    std::atomic<bool> seen_{false};
};

// Outcome of one exchange (after the retries).
enum class ModbusReply : uint8_t {
    Ok,
    Timeout,    // nobody answered
    Garbled,    // bytes arrived, but not a valid frame of the addressed slave (noise, line settings, two slaves)
    Exception,  // the slave answered and refused the request
    Invalid,    // bad arguments, nothing was sent
};

struct ModbusStats {
    uint32_t requests = 0;
    uint32_t ok = 0;
    uint32_t timeouts = 0;
    uint32_t crc_errors = 0;
    uint32_t bad_replies = 0;
    uint32_t exceptions = 0;
    uint32_t retries = 0;
    uint8_t last_exception = 0;
};

// Thread-safe (one transaction at a time on the bus). Timeouts are bounded: worst case per call is
// (1 + retries) * timeout_ms plus frame time, which the caller must budget for.
class ModbusMaster {
public:
    static constexpr uint32_t kMaxTimeoutMs = 500;
    static constexpr uint8_t kMaxRetries = 2;

    explicit ModbusMaster(IModbusTransport& t, uint32_t timeout_ms = 100, uint8_t retries = 1);

    HalStatus write_coil(uint8_t addr, uint16_t coil, uint16_t value);                // FC05
    HalStatus read_coils(uint8_t addr, uint16_t start, uint16_t qty, uint32_t& bits);  // FC01, qty 1..32
    HalStatus read_holding(uint8_t addr, uint16_t reg, uint16_t& value);               // FC03, one register
    // FC03 (holding) or FC04 (input): qty 1..kMaxRegisters registers into out; untouched unless Ok.
    static constexpr uint16_t kMaxRegisters = 16;
    ModbusReply read_registers(uint8_t addr, uint8_t fc, uint16_t start, uint16_t qty, uint16_t* out);
    // FC06, one holding register. Ok = the slave echoed the request.
    ModbusReply write_register(uint8_t addr, uint16_t reg, uint16_t value);
    ModbusStats stats() const;

private:
    // Sends req (6 bytes + CRC appended here), validates the reply and copies it to resp.
    ModbusReply exchange(uint8_t* req, size_t pdu_len, uint8_t* resp, size_t expect_len);
    ModbusReply bad_reply();
    IModbusTransport& t_;
    uint32_t timeout_ms_;
    uint8_t retries_;
    mutable std::mutex mu_;
    ModbusStats st_;
};

// Waveshare Modbus RTU Relay (8 channels), protocol V3.
class ModbusRelayDriver : public IOutputDriver {
public:
    ModbusRelayDriver(std::string id, ModbusMaster& bus, uint8_t slave_addr, uint8_t channels = 8,
                      bool simulated = false);
    const char* id() const override { return id_.c_str(); }
    uint8_t channel_count() const override { return n_; }
    bool simulated() const override { return sim_; }
    bool remote() const override { return true; }
    HalStatus set(uint8_t channel, bool on) override;
    HalStatus all_off() override;
    HalStatus read_back(uint32_t& mask) override;
    uint8_t address() const { return addr_; }
    // Reads the firmware version register (0x8000), e.g. 0x012C = V3.00.
    HalStatus version(uint16_t& v);

private:
    std::string id_;
    ModbusMaster& bus_;
    uint8_t addr_;
    uint8_t n_;
    bool sim_;
};

}  // namespace gc
