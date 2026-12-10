// Persistent storage abstraction and power-fail tolerant two-slot config store (ADR-008).
#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <string>

namespace gc {

class IKvStore {
public:
    virtual ~IKvStore() = default;
    virtual bool get(const std::string& key, std::string& out) = 0;   // false if missing/error
    virtual bool set(const std::string& key, const std::string& data) = 0;
    virtual bool erase(const std::string& key) = 0;
};

// In-memory store (tests) with optional failure injection.
class MemKv : public IKvStore {
public:
    bool get(const std::string& key, std::string& out) override;
    bool set(const std::string& key, const std::string& data) override;
    bool erase(const std::string& key) override;
    void fail_writes(bool f) { fail_ = f; }
    // Simulate an interrupted write: the next set() stores a truncated payload and reports failure.
    void tear_next_write() { tear_ = true; }
    std::map<std::string, std::string>& raw() { return m_; }

private:
    std::mutex mu_;
    std::map<std::string, std::string> m_;
    bool fail_ = false;
    bool tear_ = false;
};

class ConfigStore {
public:
    enum class Load : uint8_t { Ok, Empty, Recovered, Corrupt };
    static constexpr uint32_t kMagic = 0x31464347;  // "GCF1"
    static constexpr size_t kMaxPayload = 32 * 1024;

    explicit ConfigStore(IKvStore& kv, std::string prefix = "cfg") : kv_(kv), prefix_(std::move(prefix)) {}
    // Loads the newest valid slot. Recovered = newest slot was damaged, older valid copy used.
    Load load(std::string& payload, uint32_t& revision);
    bool save(const std::string& payload, uint32_t revision);
    // Highest revision among CRC-valid slots (0 = none).
    uint32_t max_revision();

    static std::string encode(const std::string& payload, uint32_t revision);
    static bool decode(const std::string& rec, std::string& payload, uint32_t& revision);

private:
    void scan();  // reads both slots once; afterwards the slot metadata is kept in RAM
    IKvStore& kv_;
    std::string prefix_;
    bool scanned_ = false;
    bool valid_[2] = {false, false};
    uint32_t rev_[2] = {0, 0};
};

const char* to_string(ConfigStore::Load l);

}  // namespace gc
