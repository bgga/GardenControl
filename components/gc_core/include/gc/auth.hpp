// Local authentication: one admin password (PBKDF2-HMAC-SHA256), bearer session tokens in RAM,
// time-limited setup code for first provisioning, global login backoff (ADR-007).
#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "gc/common.hpp"
#include "gc/crypto.hpp"
#include "gc/storage.hpp"

namespace gc {

class Auth {
public:
    static constexpr uint32_t kIterations = 10000;
    static constexpr size_t kMaxSessions = 8;
    static constexpr uint64_t kIdleMs = 30ull * 60 * 1000;
    static constexpr uint64_t kAbsoluteMs = 12ull * 3600 * 1000;
    static constexpr uint64_t kSetupWindowMs = 30ull * 60 * 1000;
    static constexpr uint32_t kSetupMaxAttempts = 5;
    static constexpr size_t kPwMin = 10;
    static constexpr size_t kPwMax = 64;
    static constexpr uint32_t kFreeFailures = 5;
    static constexpr uint64_t kMaxBackoffMs = 300000;

    Auth(IKvStore& kv, IRandom& rng, uint32_t iterations = kIterations);

    // Loads the credential. If none exists, generates a setup code valid for 30 min from now_ms.
    void init(uint64_t now_ms);
    bool has_password() const;
    // Empty when a password exists, expired or exhausted. Only for the local console/stdout.
    std::string setup_code() const;
    bool setup_active(uint64_t now_ms) const;

    Err setup(const std::string& code, const std::string& password, uint64_t now_ms, std::string& token);
    Err login(const std::string& password, uint64_t now_ms, std::string& token, uint32_t& retry_after_s);
    bool check(const std::string& token, uint64_t now_ms);
    void logout(const std::string& token);
    // Requires the current password; invalidates every session and returns a fresh token.
    Err change_password(const std::string& current, const std::string& next, uint64_t now_ms, std::string& token);
    size_t session_count() const;

    static bool password_ok(const std::string& pw);

private:
    struct Session {
        uint8_t hash[32];
        uint64_t created_ms;
        uint64_t last_ms;
    };
    bool verify(const std::string& pw) const;
    bool store_password(const std::string& pw);
    std::string new_session(uint64_t now_ms);
    void expire(uint64_t now_ms);
    static void token_hash(const std::string& token, uint8_t out[32]);

    IKvStore& kv_;
    IRandom& rng_;
    uint32_t iterations_;
    mutable std::mutex mu_;
    bool has_pw_ = false;
    uint32_t pw_iter_ = 0;
    std::vector<uint8_t> salt_;
    std::vector<uint8_t> hash_;
    std::string setup_code_;
    uint64_t setup_until_ms_ = 0;
    uint32_t setup_attempts_ = 0;
    std::vector<Session> sessions_;
    uint32_t failures_ = 0;
    uint64_t blocked_until_ms_ = 0;
};

}  // namespace gc
