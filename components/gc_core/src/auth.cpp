#include "gc/auth.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "gc/json.hpp"

namespace gc {

static const char kCodeAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";  // no 0/O/1/I

Auth::Auth(IKvStore& kv, IRandom& rng, uint32_t iterations) : kv_(kv), rng_(rng), iterations_(iterations) {}

bool Auth::password_ok(const std::string& pw) {
    if (!utf8_valid(pw) || has_control_chars(pw)) return false;
    // Count code points, not bytes.
    size_t cps = 0;
    for (unsigned char c : pw) {
        if ((c & 0xC0) != 0x80) ++cps;
    }
    return cps >= kPwMin && cps <= kPwMax && pw.size() <= kPwMax * 4;
}

void Auth::init(uint64_t now_ms) {
    std::lock_guard<std::mutex> lk(mu_);
    has_pw_ = false;
    std::string rec;
    // Format: v1:<iterations>:<salt hex>:<hash hex>
    if (kv_.get("auth", rec) && rec.compare(0, 3, "v1:") == 0) {
        size_t a = rec.find(':', 3), b = a == std::string::npos ? a : rec.find(':', a + 1);
        if (b != std::string::npos) {
            uint32_t it = static_cast<uint32_t>(std::strtoul(rec.substr(3, a - 3).c_str(), nullptr, 10));
            std::vector<uint8_t> salt(16), hash(32);
            std::string sh = rec.substr(a + 1, b - a - 1), hh = rec.substr(b + 1);
            if (it >= 1000 && sh.size() == 32 && hh.size() == 64 && from_hex(sh, salt.data(), 16) &&
                from_hex(hh, hash.data(), 32)) {
                pw_iter_ = it;
                salt_ = salt;
                hash_ = hash;
                has_pw_ = true;
            }
        }
    }
    setup_code_.clear();
    setup_attempts_ = 0;
    if (!has_pw_) {
        uint8_t r[10];
        rng_.fill(r, sizeof r);
        for (int i = 0; i < 10; ++i) {
            if (i == 5) setup_code_.push_back('-');
            setup_code_.push_back(kCodeAlphabet[r[i] % 32]);
        }
        setup_until_ms_ = now_ms + kSetupWindowMs;
    }
}

bool Auth::has_password() const {
    std::lock_guard<std::mutex> lk(mu_);
    return has_pw_;
}

std::string Auth::setup_code() const {
    std::lock_guard<std::mutex> lk(mu_);
    return has_pw_ ? std::string() : setup_code_;
}

bool Auth::setup_active(uint64_t now_ms) const {
    std::lock_guard<std::mutex> lk(mu_);
    return !has_pw_ && !setup_code_.empty() && now_ms < setup_until_ms_ && setup_attempts_ < kSetupMaxAttempts;
}

bool Auth::store_password(const std::string& pw) {
    std::vector<uint8_t> salt(16), hash(32);
    rng_.fill(salt.data(), salt.size());
    pbkdf2_hmac_sha256(reinterpret_cast<const uint8_t*>(pw.data()), pw.size(), salt.data(), salt.size(), iterations_,
                       hash.data(), hash.size());
    char it[16];
    snprintf(it, sizeof it, "%u", static_cast<unsigned>(iterations_));
    std::string rec = std::string("v1:") + it + ":" + to_hex(salt.data(), salt.size()) + ":" +
                      to_hex(hash.data(), hash.size());
    if (!kv_.set("auth", rec)) return false;
    pw_iter_ = iterations_;
    salt_ = salt;
    hash_ = hash;
    has_pw_ = true;
    return true;
}

bool Auth::verify(const std::string& pw) const {
    if (!has_pw_) return false;
    uint8_t h[32];
    pbkdf2_hmac_sha256(reinterpret_cast<const uint8_t*>(pw.data()), pw.size(), salt_.data(), salt_.size(), pw_iter_, h,
                       sizeof h);
    return ct_equal(h, hash_.data(), sizeof h);
}

void Auth::token_hash(const std::string& token, uint8_t out[32]) { sha256(token.data(), token.size(), out); }

std::string Auth::new_session(uint64_t now_ms) {
    expire(now_ms);
    if (sessions_.size() >= kMaxSessions) {
        auto oldest = std::min_element(sessions_.begin(), sessions_.end(),
                                       [](const Session& a, const Session& b) { return a.last_ms < b.last_ms; });
        sessions_.erase(oldest);
    }
    uint8_t raw[32];
    rng_.fill(raw, sizeof raw);
    std::string token = to_hex(raw, sizeof raw);
    Session s;
    token_hash(token, s.hash);
    s.created_ms = now_ms;
    s.last_ms = now_ms;
    sessions_.push_back(s);
    return token;
}

void Auth::expire(uint64_t now_ms) {
    sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
                                   [&](const Session& s) {
                                       // `now_ms` may be older than a concurrent request's: never underflow.
                                       uint64_t idle = now_ms > s.last_ms ? now_ms - s.last_ms : 0;
                                       uint64_t age = now_ms > s.created_ms ? now_ms - s.created_ms : 0;
                                       return idle > kIdleMs || age > kAbsoluteMs;
                                   }),
                    sessions_.end());
}

Err Auth::setup(const std::string& code, const std::string& password, uint64_t now_ms, std::string& token) {
    std::lock_guard<std::mutex> lk(mu_);
    if (has_pw_) return Err::NotAllowed;
    if (setup_code_.empty() || now_ms >= setup_until_ms_ || setup_attempts_ >= kSetupMaxAttempts) return Err::StaleCommand;
    ++setup_attempts_;
    std::string norm;
    for (char c : code) {
        if (c == '-' || c == ' ') continue;
        norm.push_back(static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c));
    }
    std::string expect;
    for (char c : setup_code_) {
        if (c != '-') expect.push_back(c);
    }
    if (!ct_equal(norm, expect)) return Err::Unauthorized;
    if (!password_ok(password)) return Err::BadRequest;
    if (!store_password(password)) return Err::StorageError;
    setup_code_.clear();
    token = new_session(now_ms);
    return Err::Ok;
}

Err Auth::login(const std::string& password, uint64_t now_ms, std::string& token, uint32_t& retry_after_s) {
    std::lock_guard<std::mutex> lk(mu_);
    retry_after_s = 0;
    if (!has_pw_) return Err::NotAllowed;
    if (now_ms < blocked_until_ms_) {
        retry_after_s = static_cast<uint32_t>((blocked_until_ms_ - now_ms + 999) / 1000);
        return Err::RateLimited;
    }
    if (password.size() > kPwMax * 4 || !verify(password)) {
        ++failures_;
        if (failures_ >= kFreeFailures) {
            uint32_t exp = std::min<uint32_t>(failures_ - kFreeFailures, 8);
            uint64_t backoff = std::min<uint64_t>(1000ull << exp, kMaxBackoffMs);
            blocked_until_ms_ = now_ms + backoff;
            retry_after_s = static_cast<uint32_t>((backoff + 999) / 1000);
        }
        return Err::Unauthorized;
    }
    failures_ = 0;
    blocked_until_ms_ = 0;
    token = new_session(now_ms);
    return Err::Ok;
}

bool Auth::check(const std::string& token, uint64_t now_ms) {
    if (token.size() != 64) return false;
    uint8_t h[32];
    token_hash(token, h);
    std::lock_guard<std::mutex> lk(mu_);
    expire(now_ms);
    for (Session& s : sessions_) {
        if (ct_equal(s.hash, h, sizeof h)) {
            if (now_ms > s.last_ms) s.last_ms = now_ms;
            return true;
        }
    }
    return false;
}

void Auth::logout(const std::string& token) {
    uint8_t h[32];
    token_hash(token, h);
    std::lock_guard<std::mutex> lk(mu_);
    sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
                                   [&](const Session& s) { return ct_equal(s.hash, h, sizeof h); }),
                    sessions_.end());
}

Err Auth::change_password(const std::string& current, const std::string& next, uint64_t now_ms, std::string& token) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!has_pw_) return Err::NotAllowed;
    if (now_ms < blocked_until_ms_) return Err::RateLimited;
    if (!verify(current)) {
        ++failures_;
        if (failures_ >= kFreeFailures) blocked_until_ms_ = now_ms + std::min<uint64_t>(1000ull << std::min<uint32_t>(failures_ - kFreeFailures, 8), kMaxBackoffMs);
        return Err::Unauthorized;
    }
    if (!password_ok(next)) return Err::BadRequest;
    if (!store_password(next)) return Err::StorageError;
    sessions_.clear();
    token = new_session(now_ms);
    return Err::Ok;
}

size_t Auth::session_count() const {
    std::lock_guard<std::mutex> lk(mu_);
    return sessions_.size();
}

}  // namespace gc
