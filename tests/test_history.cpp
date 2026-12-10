// Persistent history on simulated NOR flash: wrap-around, torn writes, interrupted erase, API merge.
#include <cstring>
#include <vector>

#include "engine_rig.hpp"
#include "gc/history_store.hpp"
#include "testing.hpp"

using namespace gc;

namespace {

// NOR flash model: erase -> 0xFF, programming ANDs bits. Fault injection for power-loss scenarios.
class MemFlash : public IFlashRegion {
public:
    MemFlash(size_t sectors, size_t sector_size) : ss_(sector_size), mem_(sectors * sector_size, 0x00) {}
    size_t size() const override { return mem_.size(); }
    size_t sector_size() const override { return ss_; }
    bool read(size_t off, void* buf, size_t len) override {
        if (off + len > mem_.size()) return false;
        std::memcpy(buf, &mem_[off], len);
        return true;
    }
    bool write(size_t off, const void* buf, size_t len) override {
        if (off + len > mem_.size()) return false;
        if (fail_writes) return false;
        const uint8_t* p = static_cast<const uint8_t*>(buf);
        size_t n = len;
        if (tear_after >= 0) {
            n = std::min(len, static_cast<size_t>(tear_after));
            tear_after = -1;
            for (size_t i = 0; i < n; ++i) mem_[off + i] &= p[i];
            return false;  // power lost mid-write
        }
        for (size_t i = 0; i < n; ++i) mem_[off + i] &= p[i];
        return true;
    }
    bool erase_sector(size_t idx) override {
        if (idx * ss_ >= mem_.size()) return false;
        ++erases;
        if (fail_erase) return false;
        std::memset(&mem_[idx * ss_], 0xFF, ss_);
        return true;
    }
    long tear_after = -1;
    bool fail_writes = false;
    bool fail_erase = false;
    int erases = 0;

private:
    size_t ss_;
    std::vector<uint8_t> mem_;
};

Event ev(uint32_t seq) {
    Event e;
    e.seq = seq;
    e.type = EventType::ZoneStarted;
    e.origin = Origin::Web;
    e.zone_id = static_cast<uint16_t>(seq % 7 + 1);
    e.value = seq * 10;
    e.utc = 1765000000 + seq;
    e.mono_ms = seq * 1000ull;
    e.code = "manual";
    e.detail = "event " + std::to_string(seq);
    return e;
}

void add(HistoryStore& h, uint32_t from, uint32_t to) {
    for (uint32_t s = from; s <= to; ++s) h.enqueue(ev(s));
    while (h.pump(16)) {
    }
}

bool contiguous(const std::vector<Event>& v, uint32_t first, uint32_t last) {
    if (v.size() != last - first + 1) return false;
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].seq != first + i) return false;
    return true;
}

}  // namespace

TEST("history: empty region mounts, round trip, survives remount") {
    MemFlash f(8, 1024);
    HistoryStore h(f);
    CHECK(h.mount());
    CHECK_EQ(h.max_seq(), 0u);
    CHECK(h.query(0, 0xFFFFFFFF, 10, true).empty());
    add(h, 1, 10);
    auto v = h.query(0, 0xFFFFFFFF, 100, false);
    CHECK(contiguous(v, 1, 10));
    CHECK_EQ(v[3].detail, std::string("event 4"));
    CHECK_EQ(v[3].code, std::string("manual"));
    CHECK_EQ(v[3].value, 40u);
    CHECK_EQ(v[3].utc, static_cast<int64_t>(1765000004));
    CHECK(v[3].type == EventType::ZoneStarted && v[3].origin == Origin::Web);
    HistoryStore h2(f);
    CHECK(h2.mount());
    CHECK_EQ(h2.max_seq(), 10u);
    CHECK(contiguous(h2.query(0, 0xFFFFFFFF, 100, false), 1, 10));
    add(h2, 11, 12);
    CHECK(contiguous(h2.query(0, 0xFFFFFFFF, 100, false), 1, 12));
}

TEST("history: ring wraps, keeps newest, windows and tail queries") {
    MemFlash f(4, 512);  // 3 records per sector, 12 slots
    HistoryStore h(f);
    CHECK(h.mount());
    add(h, 1, 50);
    HistoryStats st = h.stats();
    CHECK_EQ(st.records_per_sector, 3u);
    CHECK_EQ(st.newest_seq, 50u);
    CHECK(st.oldest_seq >= 50 - 12 + 1 && st.oldest_seq <= 50 - 9 + 1);
    auto all = h.query(0, 0xFFFFFFFF, 100, false);
    CHECK(contiguous(all, st.oldest_seq, 50));
    CHECK(contiguous(h.query(0, 0xFFFFFFFF, 3, true), 48, 50));
    CHECK(contiguous(h.query(0, 49, 2, true), 47, 48));
    CHECK(contiguous(h.query(44, 0xFFFFFFFF, 2, false), 45, 46));
    CHECK(contiguous(h.query(44, 47, 10, false), 45, 46));
    CHECK(h.query(50, 0xFFFFFFFF, 10, false).empty());
    CHECK(h.query(10, 11, 10, true).empty());
    HistoryStore h2(f);
    CHECK(h2.mount());
    CHECK_EQ(h2.max_seq(), 50u);
    CHECK(contiguous(h2.query(0, 0xFFFFFFFF, 100, false), st.oldest_seq, 50));
    add(h2, 51, 60);
    auto after = h2.query(0, 0xFFFFFFFF, 100, true);
    CHECK_EQ(after.back().seq, 60u);
    CHECK(contiguous(after, after.front().seq, 60));
}

TEST("history: torn record is skipped and never reused") {
    MemFlash f(4, 1024);
    HistoryStore h(f);
    CHECK(h.mount());
    add(h, 1, 3);
    f.tear_after = 40;  // power lost while writing record 4
    h.enqueue(ev(4));
    CHECK_EQ(h.pump(1), 0u);
    CHECK_EQ(h.stats().write_errors, 1u);
    HistoryStore h2(f);  // "reboot"
    CHECK(h2.mount());
    CHECK_EQ(h2.stats().skipped_records, 1u);
    CHECK_EQ(h2.max_seq(), 3u);
    add(h2, 5, 6);
    auto v = h2.query(0, 0xFFFFFFFF, 100, false);
    CHECK_EQ(v.size(), 5u);
    CHECK_EQ(v[3].seq, 5u);
    CHECK_EQ(v[4].seq, 6u);
}

TEST("history: interrupted sector start keeps old data") {
    MemFlash f(3, 512);  // 3 per sector
    HistoryStore h(f);
    CHECK(h.mount());
    add(h, 1, 6);  // sectors 0 and 1 full
    f.fail_erase = true;
    h.enqueue(ev(7));
    CHECK_EQ(h.pump(1), 0u);
    f.fail_erase = false;
    HistoryStore h2(f);
    CHECK(h2.mount());
    CHECK(contiguous(h2.query(0, 0xFFFFFFFF, 100, false), 1, 6));
    // Header write lost after a successful erase: sector looks empty, next start erases it again.
    f.tear_after = 4;
    h2.enqueue(ev(7));
    CHECK_EQ(h2.pump(1), 0u);
    HistoryStore h3(f);
    CHECK(h3.mount());
    CHECK_EQ(h3.max_seq(), 6u);
    add(h3, 8, 10);
    CHECK_EQ(h3.query(0, 0xFFFFFFFF, 100, true).back().seq, 10u);
}

TEST("history: bounded queue drops instead of blocking; unusable region refused") {
    MemFlash f(4, 1024);
    HistoryStore h(f);
    CHECK(h.mount());
    for (uint32_t s = 1; s <= HistoryStore::kQueueMax + 20; ++s) h.enqueue(ev(s));
    CHECK_EQ(h.stats().dropped, 20u);
    CHECK_EQ(h.stats().queued, static_cast<uint32_t>(HistoryStore::kQueueMax));
    while (h.pump(32)) {
    }
    CHECK_EQ(h.max_seq(), static_cast<uint32_t>(HistoryStore::kQueueMax));
    MemFlash tiny(1, 4096);
    HistoryStore t(tiny);
    CHECK(!t.mount());
    t.enqueue(ev(1));
    CHECK_EQ(t.pump(1), 0u);
}

TEST("history api: merges flash and RAM without duplicates, paging back") {
    MemFlash f(16, 1024);
    HistoryStore store(f);
    CHECK(store.mount());
    add(store, 1, 40);  // previous boots
    // Device wiring: numbering continues after persisted history (with a safety gap), every event is persisted.
    gctest::EngineRig r(gctest::base_config(), true, 8, [&store](gctest::EngineRig& rig, ApiHooks& hk) {
        rig.log.set_next_seq(store.max_seq() + 1 + HistoryStore::kQueueMax);
        rig.log.set_listener([&store](const Event& e) { store.enqueue(e); });
        hk.history_query = [&store](uint32_t a, uint32_t b, size_t l, bool t) { return store.query(a, b, l, t); };
    });
    const uint32_t first_new = 41 + HistoryStore::kQueueMax;
    for (int i = 0; i < 10; ++i) {
        CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 200);
        CHECK_EQ(r.post("/api/v1/disarm").status, 200);
    }
    while (store.pump(64)) {
    }
    const uint32_t last = r.log.last_seq();
    CHECK(last >= first_new + 19);
    CHECK(r.log.first_seq() > first_new);  // RAM (capacity 8) no longer holds the boot events

    auto seqs = [&r](const std::string& q) {
        std::vector<uint32_t> out;
        HttpResponse resp = r.get("/api/v1/history" + q);
        Json j = Json::parse(resp.body);
        const cJSON* a = j ? cJSON_GetObjectItem(j.get(), "events") : nullptr;
        const cJSON* it = nullptr;
        cJSON_ArrayForEach(it, a) out.push_back(static_cast<uint32_t>(cJSON_GetObjectItem(it, "seq")->valuedouble));
        return out;
    };
    auto increasing = [](const std::vector<uint32_t>& v) {
        for (size_t i = 1; i < v.size(); ++i)
            if (v[i] <= v[i - 1]) return false;
        return true;
    };
    std::vector<uint32_t> all = seqs("?limit=100");
    CHECK(increasing(all));
    CHECK_EQ(all.size(), static_cast<size_t>(40 + (last - first_new + 1)));
    CHECK_EQ(all.front(), 1u);
    CHECK_EQ(all.back(), last);
    CHECK(seqs("?since=0&limit=100") == all);
    std::vector<uint32_t> page = seqs("?before=" + std::to_string(first_new + 1) + "&limit=3");
    CHECK((page == std::vector<uint32_t>{39, 40, first_new}));
    std::vector<uint32_t> poll = seqs("?since=38&limit=4");
    CHECK((poll == std::vector<uint32_t>{39, 40, first_new, first_new + 1}));
    std::vector<uint32_t> newest = seqs("?limit=2");
    CHECK((newest == std::vector<uint32_t>{last - 1, last}));
    CHECK(seqs("?since=" + std::to_string(last)).empty());
    HttpResponse resp = r.get("/api/v1/history?limit=1");
    Json j = Json::parse(resp.body);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItem(j.get(), "persistent")));
    CHECK_EQ(r.get("/api/v1/history?since=1&before=5").status, 400);
    CHECK_EQ(r.get("/api/v1/history?before=0").status, 400);
}
