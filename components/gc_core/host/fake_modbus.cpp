#include "gc/fake_modbus.hpp"

#include <cstring>

namespace gc {

namespace {
size_t finish(uint8_t* r, size_t n) {
    uint16_t crc = modbus_crc16(r, n);
    r[n] = static_cast<uint8_t>(crc);
    r[n + 1] = static_cast<uint8_t>(crc >> 8);
    return n + 2;
}
}  // namespace

void FakeModbusRelaySlave::force_coils(uint32_t m) {
    std::lock_guard<std::mutex> lk(mu_);
    coils_ = m;
}

uint32_t FakeModbusRelaySlave::coils() const {
    std::lock_guard<std::mutex> lk(mu_);
    return coils_;
}

size_t FakeModbusRelaySlave::transact(const uint8_t* q, size_t len, uint8_t* r, size_t cap, uint32_t) {
    ++frames_;
    if (offline_ || len < 8 || cap < 16) return 0;
    if (modbus_crc16(q, len - 2) != static_cast<uint16_t>(q[len - 2] | (q[len - 1] << 8))) return 0;  // ignored
    if (q[0] != addr_ && q[0] != 0) return 0;  // other slave
    const bool broadcast = q[0] == 0;
    const uint8_t fc = q[1];
    const uint16_t a = static_cast<uint16_t>((q[2] << 8) | q[3]);
    const uint16_t v = static_cast<uint16_t>((q[4] << 8) | q[5]);
    auto exception = [&](uint8_t code) -> size_t {
        if (broadcast) return 0;
        r[0] = addr_;
        r[1] = static_cast<uint8_t>(fc | 0x80);
        r[2] = code;
        size_t n = finish(r, 3);
        if (corrupt_ > 0) {
            --corrupt_;
            r[n - 1] ^= 0x55;
        }
        return n;
    };
    if (uint8_t e = exc_.exchange(0)) return exception(e);
    size_t n = 0;
    {
        std::lock_guard<std::mutex> lk(mu_);
        const uint32_t all = (n_ >= 32) ? 0xFFFFFFFFu : ((1u << n_) - 1u);
        if (fc == 0x05 && len == 8) {
            if (v != 0xFF00 && v != 0x0000 && v != 0x5500) return exception(0x03);
            uint32_t next = coils_;
            if (a < n_) {
                uint32_t bit = 1u << a;
                next = v == 0xFF00 ? (coils_ | bit) : v == 0x0000 ? (coils_ & ~bit) : (coils_ ^ bit);
            } else if (a == 0x00FF) {
                next = v == 0xFF00 ? all : v == 0x0000 ? 0 : (coils_ ^ all);
            } else if (a >= 0x0100 && a < 0x0100 + n_) {
                if (v == 0xFF00) next = coils_ ^ (1u << (a - 0x0100));
            } else {
                return exception(0x02);
            }
            if (!ignore_writes_) coils_ = next;
            if (broadcast) return 0;
            std::memcpy(r, q, 6);  // echo
            n = finish(r, 6);
        } else if (fc == 0x01 && len == 8) {
            if (a != 0 || v == 0 || v > n_) return exception(0x02);
            if (broadcast) return 0;
            const size_t bytes = (v + 7u) / 8u;
            r[0] = addr_;
            r[1] = 0x01;
            r[2] = static_cast<uint8_t>(bytes);
            uint32_t bits = coils_ & ((v >= 32) ? 0xFFFFFFFFu : ((1u << v) - 1u));
            for (size_t i = 0; i < bytes; ++i) r[3 + i] = static_cast<uint8_t>(bits >> (8 * i));
            n = finish(r, 3 + bytes);
        } else if (fc == 0x03 && len == 8) {
            if (v != 1) return exception(0x03);
            uint16_t val;
            if (a == 0x8000) val = 0x012C;  // V3.00
            else if (a == 0x4000) val = addr_;
            else return exception(0x02);
            if (broadcast) return 0;
            r[0] = addr_;
            r[1] = 0x03;
            r[2] = 2;
            r[3] = static_cast<uint8_t>(val >> 8);
            r[4] = static_cast<uint8_t>(val);
            n = finish(r, 5);
        } else {
            return exception(0x01);
        }
    }
    if (corrupt_ > 0) {
        --corrupt_;
        r[n - 1] ^= 0x55;
    }
    return n;
}

}  // namespace gc
