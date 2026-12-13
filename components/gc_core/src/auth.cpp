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
    // Without a password record (first start, or a lost/corrupt one) old API tokens grant nothing: re-provisioning
    // must not inherit them (audit A-5). setup() also erases them from storage.
    if (has_pw_) load_api_tokens();
    else api_.clear();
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
    if (!store_api_tokens({})) return Err::StorageError;  // tokens from before the password was lost (A-5)
    api_.clear();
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

static const char kApiPrefix[] = "gct_";
static constexpr size_t kApiPrefixLen = sizeof kApiPrefix - 1;

Principal Auth::authenticate(const std::string& token, uint64_t now_ms, bool* firmware) {
    if (firmware) *firmware = false;
    const bool api = token.size() == kApiPrefixLen + 64 && token.compare(0, kApiPrefixLen, kApiPrefix) == 0;
    if (token.size() != 64 && !api) return Principal::None;
    uint8_t h[32];
    token_hash(token, h);
    std::lock_guard<std::mutex> lk(mu_);
    if (api) {
        const ApiToken* hit = nullptr;
        for (const ApiToken& t : api_) {
            if (ct_equal(t.hash, h, sizeof h)) hit = &t;
        }
        if (hit && firmware) *firmware = hit->info.firmware;
        return hit ? Principal::ApiToken : Principal::None;
    }
    expire(now_ms);
    for (Session& s : sessions_) {
        if (ct_equal(s.hash, h, sizeof h)) {
            if (now_ms > s.last_ms) s.last_ms = now_ms;
            if (firmware) *firmware = true;
            return Principal::Session;
        }
    }
    return Principal::None;
}

bool Auth::api_token_name_ok(const std::string& n) {
    if (n.empty() || n.size() > kApiTokenNameMax) return false;
    for (char c : n) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' ||
                  c == '_' || c == '.' || c == '-';
        if (!ok) return false;
    }
    return true;
}

// Record format, one token per line: "t1:<id>:<created_utc>:<sha256 hex>:<name>". Unparsable data loads
// as no tokens (fail closed: a corrupt record never grants access).
void Auth::load_api_tokens() {
    api_.clear();
    next_api_id_ = 1;
    std::string rec;
    if (!kv_.get("api_tokens", rec)) return;
    size_t pos = 0;
    while (pos < rec.size() && api_.size() < kMaxApiTokens) {
        size_t nl = rec.find('\n', pos);
        if (nl == std::string::npos) nl = rec.size();
        std::string line = rec.substr(pos, nl - pos);
        pos = nl + 1;
        // t1:<id>:<created>:<hash>:<name>  (no permissions; readable by every version since 0.3.0)
        // t2:<id>:<created>:<flags hex>:<hash>:<name>  (bit 0 = firmware update, from 0.4.0)
        ApiToken t;
        const bool v2 = line.compare(0, 3, "t2:") == 0;
        if (v2) {
            size_t f1 = line.find(':', 3), f2 = f1 == std::string::npos ? f1 : line.find(':', f1 + 1),
                   f3 = f2 == std::string::npos ? f2 : line.find(':', f2 + 1);
            if (f3 == std::string::npos) continue;
            unsigned long flags = std::strtoul(line.substr(f2 + 1, f3 - f2 - 1).c_str(), nullptr, 16);
            t.info.firmware = (flags & 1u) != 0;
            line = "t1:" + line.substr(3, f2 - 3) + line.substr(f3);  // same layout as t1 from here on
        }
        size_t a = line.find(':', 3), b = a == std::string::npos ? a : line.find(':', a + 1),
               c = b == std::string::npos ? b : line.find(':', b + 1);
        if (line.compare(0, 3, "t1:") != 0 || c == std::string::npos) continue;
        t.info.id = static_cast<uint32_t>(std::strtoul(line.substr(3, a - 3).c_str(), nullptr, 10));
        t.info.created_utc = std::strtoll(line.substr(a + 1, b - a - 1).c_str(), nullptr, 10);
        std::string hh = line.substr(b + 1, c - b - 1);
        t.info.name = line.substr(c + 1);
        if (t.info.id == 0 || hh.size() != 64 || !from_hex(hh, t.hash, 32) || !api_token_name_ok(t.info.name)) continue;
        api_.push_back(t);
        next_api_id_ = std::max(next_api_id_, t.info.id + 1);
    }
}

bool Auth::store_api_tokens(const std::vector<ApiToken>& list) {
    if (list.empty()) {
        std::string tmp;
        return !kv_.get("api_tokens", tmp) || kv_.erase("api_tokens");
    }
    std::string rec;
    for (const ApiToken& t : list) {
        char head[56];
        if (t.info.firmware)
            snprintf(head, sizeof head, "t2:%u:%lld:1:", static_cast<unsigned>(t.info.id),
                     static_cast<long long>(t.info.created_utc));
        else
            snprintf(head, sizeof head, "t1:%u:%lld:", static_cast<unsigned>(t.info.id),
                     static_cast<long long>(t.info.created_utc));
        rec += head + to_hex(t.hash, 32) + ":" + t.info.name + "\n";
    }
    return kv_.set("api_tokens", rec);
}

Err Auth::create_api_token(const std::string& name, int64_t now_utc, ApiTokenInfo& info, std::string& token,
                           bool firmware) {
    if (!api_token_name_ok(name)) return Err::BadRequest;
    std::lock_guard<std::mutex> lk(mu_);
    if (api_.size() >= kMaxApiTokens) return Err::NotAllowed;
    uint8_t raw[32];
    rng_.fill(raw, sizeof raw);
    std::string plain = std::string(kApiPrefix) + to_hex(raw, sizeof raw);
    ApiToken t;
    t.info.id = next_api_id_;
    t.info.name = name;
    t.info.created_utc = now_utc;
    t.info.firmware = firmware;
    token_hash(plain, t.hash);
    std::vector<ApiToken> next = api_;
    next.push_back(t);
    if (!store_api_tokens(next)) return Err::StorageError;
    api_.swap(next);
    ++next_api_id_;
    info = t.info;
    token = plain;
    return Err::Ok;
}

std::vector<ApiTokenInfo> Auth::api_tokens() const {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<ApiTokenInfo> out;
    for (const ApiToken& t : api_) out.push_back(t.info);
    return out;
}

Err Auth::revoke_api_token(uint32_t id) {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<ApiToken> next;
    for (const ApiToken& t : api_) {
        if (t.info.id != id) next.push_back(t);
    }
    if (next.size() == api_.size()) return Err::NotFound;
    if (!store_api_tokens(next)) return Err::StorageError;
    api_.swap(next);
    return Err::Ok;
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
    // Tokens go first: if they cannot be removed, the password stays unchanged (no stale token survives a
    // password change, even across a reboot).
    if (!store_api_tokens({})) return Err::StorageError;
    api_.clear();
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
