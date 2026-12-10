// Portable SHA-256, HMAC-SHA256, PBKDF2-HMAC-SHA256 and CRC32.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace gc {

class Sha256 {
public:
    Sha256();
    void update(const void* data, size_t len);
    void finish(uint8_t out[32]);

private:
    void block(const uint8_t* p);
    uint32_t h_[8];
    uint8_t buf_[64];
    uint64_t total_ = 0;
    size_t used_ = 0;
};

void sha256(const void* data, size_t len, uint8_t out[32]);
void hmac_sha256(const uint8_t* key, size_t key_len, const void* msg, size_t msg_len, uint8_t out[32]);
void pbkdf2_hmac_sha256(const uint8_t* pw, size_t pw_len, const uint8_t* salt, size_t salt_len, uint32_t iterations,
                        uint8_t* out, size_t out_len);
uint32_t crc32(const void* data, size_t len, uint32_t seed = 0);

std::string to_hex(const uint8_t* p, size_t n);
bool from_hex(const std::string& s, uint8_t* out, size_t n);
// Constant-time comparison (length is not secret).
bool ct_equal(const uint8_t* a, const uint8_t* b, size_t n);
bool ct_equal(const std::string& a, const std::string& b);

// Random source interface (hardware RNG on target, OS RNG on host).
class IRandom {
public:
    virtual ~IRandom() = default;
    virtual void fill(uint8_t* out, size_t n) = 0;
};

}  // namespace gc
