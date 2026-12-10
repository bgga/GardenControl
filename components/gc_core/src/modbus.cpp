#include "gc/modbus.hpp"

#include <cstring>

namespace gc {

uint16_t modbus_crc16(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) crc = (crc & 1) ? static_cast<uint16_t>((crc >> 1) ^ 0xA001) : static_cast<uint16_t>(crc >> 1);
    }
    return crc;
}

namespace {
void put16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v >> 8);
    p[1] = static_cast<uint8_t>(v);
}
uint16_t get16(const uint8_t* p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }
}  // namespace

ModbusMaster::ModbusMaster(IModbusTransport& t, uint32_t timeout_ms, uint8_t retries)
    : t_(t),
      timeout_ms_(timeout_ms == 0 ? 1 : (timeout_ms > kMaxTimeoutMs ? kMaxTimeoutMs : timeout_ms)),
      retries_(retries > kMaxRetries ? kMaxRetries : retries) {}

ModbusStats ModbusMaster::stats() const {
    std::lock_guard<std::mutex> lk(mu_);
    return st_;
}

HalStatus ModbusMaster::exchange(uint8_t* req, size_t pdu_len, uint8_t* resp, size_t expect_len) {
    const uint8_t addr = req[0], fc = req[1];
    if (addr == 0 || addr > 247) return HalStatus::Error;  // broadcast gets no reply: never used
    uint16_t crc = modbus_crc16(req, pdu_len);
    req[pdu_len] = static_cast<uint8_t>(crc);  // CRC low byte first
    req[pdu_len + 1] = static_cast<uint8_t>(crc >> 8);
    const size_t req_len = pdu_len + 2;
    std::lock_guard<std::mutex> lk(mu_);
    HalStatus last = HalStatus::Timeout;
    for (uint8_t attempt = 0; attempt <= retries_; ++attempt) {
        if (attempt) ++st_.retries;
        ++st_.requests;
        uint8_t buf[64];
        size_t n = t_.transact(req, req_len, buf, sizeof buf, timeout_ms_);
        if (n == 0) {
            ++st_.timeouts;
            last = HalStatus::Timeout;
            continue;
        }
        if (n < 5 || modbus_crc16(buf, n - 2) != static_cast<uint16_t>(buf[n - 2] | (buf[n - 1] << 8))) {
            ++st_.crc_errors;  // noise / truncated frame: retry
            last = HalStatus::Error;
            continue;
        }
        if (buf[0] != addr) {
            ++st_.bad_replies;
            last = HalStatus::Error;
            continue;
        }
        if (buf[1] == (fc | 0x80) && n == 5) {
            // Exception: a definitive answer from the slave, retrying would not change it.
            ++st_.exceptions;
            st_.last_exception = buf[2];
            return HalStatus::Error;
        }
        if (buf[1] != fc || n != expect_len) {
            ++st_.bad_replies;
            last = HalStatus::Error;
            continue;
        }
        std::memcpy(resp, buf, n);
        ++st_.ok;
        return HalStatus::Ok;
    }
    return last;
}

HalStatus ModbusMaster::write_coil(uint8_t addr, uint16_t coil, uint16_t value) {
    uint8_t req[8] = {addr, 0x05};
    put16(req + 2, coil);
    put16(req + 4, value);
    uint8_t resp[8];
    HalStatus s = exchange(req, 6, resp, 8);
    if (s != HalStatus::Ok) return s;
    // FC05 reply echoes the request.
    if (std::memcmp(resp, req, 8) != 0) {
        std::lock_guard<std::mutex> lk(mu_);
        ++st_.bad_replies;
        return HalStatus::Error;
    }
    return HalStatus::Ok;
}

HalStatus ModbusMaster::read_coils(uint8_t addr, uint16_t start, uint16_t qty, uint32_t& bits) {
    if (qty == 0 || qty > 32) return HalStatus::Error;
    uint8_t req[8] = {addr, 0x01};
    put16(req + 2, start);
    put16(req + 4, qty);
    const size_t bytes = (qty + 7u) / 8u;
    uint8_t resp[16];
    HalStatus s = exchange(req, 6, resp, 5 + bytes);
    if (s != HalStatus::Ok) return s;
    if (resp[2] != bytes) {
        std::lock_guard<std::mutex> lk(mu_);
        ++st_.bad_replies;
        return HalStatus::Error;
    }
    bits = 0;
    for (size_t i = 0; i < bytes; ++i) bits |= static_cast<uint32_t>(resp[3 + i]) << (8 * i);
    if (qty < 32) bits &= (1u << qty) - 1u;
    return HalStatus::Ok;
}

HalStatus ModbusMaster::read_holding(uint8_t addr, uint16_t reg, uint16_t& value) {
    uint8_t req[8] = {addr, 0x03};
    put16(req + 2, reg);
    put16(req + 4, 1);
    uint8_t resp[7];
    HalStatus s = exchange(req, 6, resp, 7);
    if (s != HalStatus::Ok) return s;
    if (resp[2] != 2) {
        std::lock_guard<std::mutex> lk(mu_);
        ++st_.bad_replies;
        return HalStatus::Error;
    }
    value = get16(resp + 3);
    return HalStatus::Ok;
}

ModbusRelayDriver::ModbusRelayDriver(std::string id, ModbusMaster& bus, uint8_t slave_addr, uint8_t channels,
                                     bool simulated)
    : id_(std::move(id)), bus_(bus), addr_(slave_addr), n_(channels > 8 ? 8 : channels), sim_(simulated) {}

HalStatus ModbusRelayDriver::set(uint8_t channel, bool on) {
    if (channel < 1 || channel > n_) return HalStatus::Error;
    return bus_.write_coil(addr_, static_cast<uint16_t>(channel - 1), on ? 0xFF00 : 0x0000);
}

HalStatus ModbusRelayDriver::all_off() { return bus_.write_coil(addr_, 0x00FF, 0x0000); }

HalStatus ModbusRelayDriver::read_back(uint32_t& mask) { return bus_.read_coils(addr_, 0x0000, n_, mask); }

HalStatus ModbusRelayDriver::version(uint16_t& v) { return bus_.read_holding(addr_, 0x8000, v); }

}  // namespace gc
