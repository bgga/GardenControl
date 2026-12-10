// Persistent event history on a raw NOR-flash region (ESP partition "history", a file in the simulator).
//
// Layout: the region is a ring of erase sectors. Each sector starts with a 32-byte header (magic, format,
// generation number, record size, CRC) followed by fixed-size 132-byte records (CRC-protected). Sectors are
// filled in generation order; when the current one is full the next sector is erased and stamped with
// generation+1, overwriting the oldest data. A torn record (power loss during write) fails its CRC and is
// skipped; a sector whose header is missing (power loss during erase/stamp) is treated as empty.
//
// Threading: enqueue() is non-blocking and may be called from any thread (the EventLog sink). pump(),
// query() and stats() may block on flash I/O and must not be called from the engine task.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

#include "gc/events.hpp"

namespace gc {

class IFlashRegion {
public:
    virtual ~IFlashRegion() = default;
    virtual size_t size() const = 0;
    virtual size_t sector_size() const = 0;  // erase unit
    virtual bool read(size_t offset, void* buf, size_t len) = 0;
    // NOR semantics: programming can only clear bits; a slot must be erased (0xFF) before it is written.
    virtual bool write(size_t offset, const void* buf, size_t len) = 0;
    virtual bool erase_sector(size_t index) = 0;
};

struct HistoryStats {
    bool mounted = false;
    size_t sectors = 0;
    size_t records_per_sector = 0;
    size_t capacity_records = 0;  // approximate number of events retained when the ring is full
    uint32_t oldest_seq = 0;      // 0 = empty
    uint32_t newest_seq = 0;
    uint32_t queued = 0;
    uint32_t dropped = 0;          // queue overflow
    uint32_t write_errors = 0;
    uint32_t erase_count = 0;      // since mount
    uint32_t skipped_records = 0;  // CRC failures seen while mounting (torn writes)
};

class HistoryStore {
public:
    static constexpr size_t kHeaderSize = 32;
    static constexpr size_t kRecordSize = 132;
    static constexpr size_t kQueueMax = 128;

    explicit HistoryStore(IFlashRegion& region);

    // Scans the region. Returns false if the region is unusable (too small / read errors).
    bool mount();
    bool mounted() const;
    // Highest persisted event sequence number (0 = none). Valid after mount().
    uint32_t max_seq() const;

    // Non-blocking; drops (and counts) the event when the queue is full.
    void enqueue(const Event& e);
    // Writes up to max_records queued events. Returns the number written.
    size_t pump(size_t max_records);

    // Persisted events with after < seq < before, ascending. tail=true returns the newest `limit` of them,
    // otherwise the oldest `limit`.
    std::vector<Event> query(uint32_t after, uint32_t before, size_t limit, bool tail);
    HistoryStats stats() const;

private:
    struct Sector {
        size_t index;
        uint32_t generation;
        uint32_t first_seq;  // 0 = no valid record yet
    };
    bool append_locked(const Event& e);
    bool start_sector_locked(size_t index, uint32_t generation);
    bool read_sector_records(size_t index, std::vector<Event>& out, uint32_t* skipped);
    size_t per_sector() const;

    IFlashRegion& r_;
    mutable std::mutex mu_;   // flash state
    mutable std::mutex qmu_;  // queue only (leaf lock)
    std::deque<Event> q_;
    uint32_t dropped_ = 0;  // guarded by qmu_
    std::deque<Sector> order_;  // valid sectors, oldest generation first
    bool mounted_ = false;
    size_t nsec_ = 0;
    size_t cur_slot_ = 0;       // next free slot in the newest sector
    uint32_t newest_seq_ = 0;
    HistoryStats st_;
};

}  // namespace gc
