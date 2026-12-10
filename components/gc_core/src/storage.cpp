#include "gc/storage.hpp"

#include "gc/crypto.hpp"

namespace gc {

bool MemKv::get(const std::string& key, std::string& out) {
    std::lock_guard<std::mutex> lk(mu_);
    auto it = m_.find(key);
    if (it == m_.end()) return false;
    out = it->second;
    return true;
}

bool MemKv::set(const std::string& key, const std::string& data) {
    std::lock_guard<std::mutex> lk(mu_);
    if (fail_) return false;
    if (tear_) {
        tear_ = false;
        m_[key] = data.substr(0, data.size() / 2);
        return false;
    }
    m_[key] = data;
    return true;
}

bool MemKv::erase(const std::string& key) {
    std::lock_guard<std::mutex> lk(mu_);
    m_.erase(key);
    return true;
}

const char* to_string(ConfigStore::Load l) {
    switch (l) {
        case ConfigStore::Load::Ok: return "ok";
        case ConfigStore::Load::Empty: return "empty";
        case ConfigStore::Load::Recovered: return "recovered";
        case ConfigStore::Load::Corrupt: return "corrupt";
    }
    return "unknown";
}

static void put32(std::string& s, uint32_t v) {
    for (int i = 0; i < 4; ++i) s.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
}

static uint32_t get32(const std::string& s, size_t off) {
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(static_cast<uint8_t>(s[off + i])) << (8 * i);
    return v;
}

std::string ConfigStore::encode(const std::string& payload, uint32_t revision) {
    std::string r;
    r.reserve(payload.size() + 16);
    put32(r, kMagic);
    put32(r, revision);
    put32(r, static_cast<uint32_t>(payload.size()));
    put32(r, crc32(payload.data(), payload.size(), revision));
    r += payload;
    return r;
}

bool ConfigStore::decode(const std::string& rec, std::string& payload, uint32_t& revision) {
    if (rec.size() < 16) return false;
    if (get32(rec, 0) != kMagic) return false;
    uint32_t rev = get32(rec, 4);
    uint32_t len = get32(rec, 8);
    uint32_t crc = get32(rec, 12);
    if (len > kMaxPayload || rec.size() != 16 + static_cast<size_t>(len)) return false;
    if (crc32(rec.data() + 16, len, rev) != crc) return false;
    payload.assign(rec, 16, len);
    revision = rev;
    return true;
}

ConfigStore::Load ConfigStore::load(std::string& payload, uint32_t& revision) {
    std::string raw[2];
    bool exists[2], valid[2];
    std::string pl[2];
    uint32_t rev[2] = {0, 0};
    for (int i = 0; i < 2; ++i) {
        exists[i] = kv_.get(prefix_ + (i ? "_b" : "_a"), raw[i]);
        valid[i] = exists[i] && decode(raw[i], pl[i], rev[i]);
        valid_[i] = valid[i];
        rev_[i] = valid[i] ? rev[i] : 0;
    }
    scanned_ = true;
    if (!exists[0] && !exists[1]) return Load::Empty;
    if (!valid[0] && !valid[1]) return Load::Corrupt;
    int pick;
    if (valid[0] && valid[1]) pick = rev[1] > rev[0] ? 1 : 0;
    else pick = valid[0] ? 0 : 1;
    payload = pl[pick];
    revision = rev[pick];
    // A damaged slot that is newer or absent-but-expected means an interrupted write happened.
    bool other_bad = exists[1 - pick] && !valid[1 - pick];
    return other_bad ? Load::Recovered : Load::Ok;
}

void ConfigStore::scan() {
    for (int i = 0; i < 2; ++i) {
        std::string raw, pl;
        valid_[i] = kv_.get(prefix_ + (i ? "_b" : "_a"), raw) && decode(raw, pl, rev_[i]);
        if (!valid_[i]) rev_[i] = 0;
    }
    scanned_ = true;
}

uint32_t ConfigStore::max_revision() {
    if (!scanned_) scan();
    uint32_t best = 0;
    for (int i = 0; i < 2; ++i)
        if (valid_[i] && rev_[i] > best) best = rev_[i];
    return best;
}

bool ConfigStore::save(const std::string& payload, uint32_t revision) {
    if (payload.size() > kMaxPayload) return false;
    // Slot metadata comes from RAM after the first scan: saving does not read 2 x 24 KB back (heap).
    if (!scanned_) scan();
    // Overwrite the invalid or older slot; never the newest valid copy.
    int target;
    if (!valid_[0]) target = 0;
    else if (!valid_[1]) target = 1;
    else target = rev_[0] <= rev_[1] ? 0 : 1;
    if (!kv_.set(prefix_ + (target ? "_b" : "_a"), encode(payload, revision))) {
        scanned_ = false;  // unknown slot state after a failed write: rescan next time
        return false;
    }
    valid_[target] = true;
    rev_[target] = revision;
    return true;
}

}  // namespace gc
