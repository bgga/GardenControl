#include "gc/history_store.hpp"

#include <algorithm>
#include <cstring>

#include "gc/crypto.hpp"

namespace gc {

namespace {

constexpr uint32_t kMagic = 0x31484347;  // "GCH1"
constexpr uint32_t kFormat = 1;
constexpr uint8_t kRecVersion = 1;
constexpr size_t kCodeOff = 32, kCodeLen = 32;
constexpr size_t kDetailOff = 64, kDetailLen = 64;
constexpr size_t kCrcOff = 128;

void put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
}
void put64(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
}
uint32_t get32(const uint8_t* p) {
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(p[i]) << (8 * i);
    return v;
}
uint64_t get64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= static_cast<uint64_t>(p[i]) << (8 * i);
    return v;
}

bool all_ff(const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; ++i)
        if (p[i] != 0xFF) return false;
    return true;
}

void encode(const Event& e, uint8_t* r) {
    std::memset(r, 0, HistoryStore::kRecordSize);
    r[0] = kRecVersion;
    r[1] = static_cast<uint8_t>(e.type);
    r[2] = static_cast<uint8_t>(e.origin);
    put32(r + 4, e.seq);
    put64(r + 8, static_cast<uint64_t>(e.utc));
    put64(r + 16, e.mono_ms);
    r[24] = static_cast<uint8_t>(e.zone_id);
    r[25] = static_cast<uint8_t>(e.zone_id >> 8);
    r[26] = static_cast<uint8_t>(e.program_id);
    r[27] = static_cast<uint8_t>(e.program_id >> 8);
    put32(r + 28, e.value);
    std::memcpy(r + kCodeOff, e.code.data(), std::min(e.code.size(), kCodeLen));  // NOLINT(bugprone-not-null-terminated-result): zeroed fixed-width field, read back with strnlen
    std::memcpy(r + kDetailOff, e.detail.data(), std::min(e.detail.size(), kDetailLen));  // NOLINT(bugprone-not-null-terminated-result): as above
    put32(r + kCrcOff, crc32(r, kCrcOff));
}

bool decode(const uint8_t* r, Event& e) {
    if (r[0] != kRecVersion || get32(r + kCrcOff) != crc32(r, kCrcOff)) return false;
    if (r[1] > static_cast<uint8_t>(EventType::Info) || r[2] > static_cast<uint8_t>(Origin::System)) return false;
    e.type = static_cast<EventType>(r[1]);
    e.origin = static_cast<Origin>(r[2]);
    e.seq = get32(r + 4);
    e.utc = static_cast<int64_t>(get64(r + 8));
    e.mono_ms = get64(r + 16);
    e.zone_id = static_cast<uint16_t>(r[24] | (r[25] << 8));
    e.program_id = static_cast<uint16_t>(r[26] | (r[27] << 8));
    e.value = get32(r + 28);
    const char* c = reinterpret_cast<const char*>(r + kCodeOff);
    e.code.assign(c, strnlen(c, kCodeLen));
    const char* d = reinterpret_cast<const char*>(r + kDetailOff);
    e.detail.assign(d, strnlen(d, kDetailLen));
    return e.seq != 0;
}

}  // namespace

HistoryStore::HistoryStore(IFlashRegion& region) : r_(region) {}

size_t HistoryStore::per_sector() const { return (r_.sector_size() - kHeaderSize) / kRecordSize; }

bool HistoryStore::mounted() const {
    std::lock_guard<std::mutex> lk(mu_);
    return mounted_;
}

uint32_t HistoryStore::max_seq() const {
    std::lock_guard<std::mutex> lk(mu_);
    return newest_seq_;
}

bool HistoryStore::read_sector_records(size_t index, std::vector<Event>& out, uint32_t* skipped) {
    const size_t ss = r_.sector_size();
    std::vector<uint8_t> buf(ss);
    if (!r_.read(index * ss, buf.data(), ss)) return false;
    for (size_t s = 0; s < per_sector(); ++s) {
        const uint8_t* rec = buf.data() + kHeaderSize + s * kRecordSize;
        if (all_ff(rec, kRecordSize)) continue;
        Event e;
        if (decode(rec, e))
            out.push_back(std::move(e));
        else if (skipped)
            ++*skipped;
    }
    return true;
}

bool HistoryStore::mount() {
    std::lock_guard<std::mutex> lk(mu_);
    mounted_ = false;
    order_.clear();
    cur_slot_ = 0;
    newest_seq_ = 0;
    st_ = HistoryStats();
    const size_t ss = r_.sector_size();
    if (ss < kHeaderSize + kRecordSize || r_.size() / ss < 2) return false;
    nsec_ = r_.size() / ss;
    std::vector<Sector> found;
    for (size_t i = 0; i < nsec_; ++i) {
        uint8_t h[kHeaderSize];
        if (!r_.read(i * ss, h, sizeof h)) return false;
        if (get32(h) != kMagic || get32(h + 4) != kFormat || get32(h + 12) != kRecordSize ||
            get32(h + 28) != crc32(h, 28))
            continue;
        found.push_back({i, get32(h + 8), 0});
    }
    std::sort(found.begin(), found.end(), [](const Sector& a, const Sector& b) { return a.generation < b.generation; });
    std::vector<uint8_t> buf(ss);
    for (size_t k = 0; k < found.size(); ++k) {
        Sector& s = found[k];
        if (!r_.read(s.index * ss, buf.data(), ss)) return false;
        size_t last_used = 0;
        bool any = false;
        for (size_t slot = 0; slot < per_sector(); ++slot) {
            const uint8_t* rec = buf.data() + kHeaderSize + slot * kRecordSize;
            if (all_ff(rec, kRecordSize)) continue;
            any = true;
            last_used = slot;
            Event e;
            if (!decode(rec, e)) {
                ++st_.skipped_records;
                continue;
            }
            if (s.first_seq == 0) s.first_seq = e.seq;
            newest_seq_ = std::max(newest_seq_, e.seq);
        }
        if (k + 1 == found.size()) cur_slot_ = any ? last_used + 1 : 0;
        order_.push_back(s);
    }
    mounted_ = true;
    return true;
}

bool HistoryStore::start_sector_locked(size_t index, uint32_t generation) {
    // The erased sector's previous content (oldest data) disappears from the index first.
    for (auto it = order_.begin(); it != order_.end(); ++it) {
        if (it->index == index) {
            order_.erase(it);
            break;
        }
    }
    if (!r_.erase_sector(index)) return false;
    ++st_.erase_count;
    uint8_t h[kHeaderSize];
    std::memset(h, 0xFF, sizeof h);
    put32(h, kMagic);
    put32(h + 4, kFormat);
    put32(h + 8, generation);
    put32(h + 12, kRecordSize);
    put32(h + 28, crc32(h, 28));
    if (!r_.write(index * r_.sector_size(), h, sizeof h)) return false;
    order_.push_back({index, generation, 0});
    cur_slot_ = 0;
    return true;
}

bool HistoryStore::append_locked(const Event& e) {
    if (!mounted_) return false;
    if (order_.empty()) {
        if (!start_sector_locked(0, 1)) return false;
    } else if (cur_slot_ >= per_sector()) {
        const Sector& cur = order_.back();
        if (!start_sector_locked((cur.index + 1) % nsec_, cur.generation + 1)) return false;
    }
    Sector& cur = order_.back();
    uint8_t rec[kRecordSize];
    encode(e, rec);
    size_t off = cur.index * r_.sector_size() + kHeaderSize + cur_slot_ * kRecordSize;
    ++cur_slot_;  // a failed/torn slot is never reused (NOR)
    if (!r_.write(off, rec, sizeof rec)) return false;
    if (cur.first_seq == 0) cur.first_seq = e.seq;
    newest_seq_ = std::max(newest_seq_, e.seq);
    return true;
}

void HistoryStore::enqueue(const Event& e) {
    std::lock_guard<std::mutex> lk(qmu_);
    if (q_.size() >= kQueueMax) {
        ++dropped_;
        return;
    }
    q_.push_back(e);
}

size_t HistoryStore::pump(size_t max_records) {
    size_t n = 0;
    while (n < max_records) {
        Event e;
        {
            std::lock_guard<std::mutex> lk(qmu_);
            if (q_.empty()) break;
            e = std::move(q_.front());
            q_.pop_front();
        }
        std::lock_guard<std::mutex> lk(mu_);
        if (append_locked(e))
            ++n;
        else
            ++st_.write_errors;
    }
    return n;
}

std::vector<Event> HistoryStore::query(uint32_t after, uint32_t before, size_t limit, bool tail) {
    std::vector<Event> out;
    std::lock_guard<std::mutex> lk(mu_);
    if (!mounted_ || limit == 0 || before <= after + 1) return out;
    std::vector<Event> sec;
    if (tail) {
        for (size_t k = order_.size(); k-- > 0 && out.size() < limit;) {
            const Sector& s = order_[k];
            if (s.first_seq == 0) continue;
            if (s.first_seq >= before) continue;  // whole sector newer than the window
            sec.clear();
            if (!read_sector_records(s.index, sec, nullptr)) break;
            for (size_t i = sec.size(); i-- > 0 && out.size() < limit;)
                if (sec[i].seq > after && sec[i].seq < before) out.push_back(std::move(sec[i]));
            if (s.first_seq <= after + 1) break;  // older sectors are entirely outside the window
        }
        std::reverse(out.begin(), out.end());
    } else {
        for (size_t k = 0; k < order_.size() && out.size() < limit; ++k) {
            const Sector& s = order_[k];
            if (s.first_seq == 0) continue;
            if (k + 1 < order_.size() && order_[k + 1].first_seq != 0 && order_[k + 1].first_seq <= after + 1)
                continue;  // everything here is <= after
            if (s.first_seq >= before) break;
            sec.clear();
            if (!read_sector_records(s.index, sec, nullptr)) break;
            for (Event& e : sec) {
                if (out.size() >= limit) break;
                if (e.seq > after && e.seq < before) out.push_back(std::move(e));
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const Event& a, const Event& b) { return a.seq < b.seq; });
    return out;
}

HistoryStats HistoryStore::stats() const {
    HistoryStats s;
    {
        std::lock_guard<std::mutex> lk(mu_);
        s = st_;
        s.mounted = mounted_;
        s.sectors = nsec_;
        s.records_per_sector = mounted_ ? per_sector() : 0;
        s.capacity_records = nsec_ > 0 ? (nsec_ - 1) * s.records_per_sector : 0;
        s.newest_seq = newest_seq_;
        s.oldest_seq = 0;
        for (const Sector& x : order_)
            if (x.first_seq) {
                s.oldest_seq = x.first_seq;
                break;
            }
    }
    std::lock_guard<std::mutex> lk(qmu_);
    s.queued = static_cast<uint32_t>(q_.size());
    s.dropped = dropped_;
    return s;
}

}  // namespace gc
