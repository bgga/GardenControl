// MQTT / Home Assistant bridge (docs/MQTT.md). Transport independent: esp-mqtt on the device,
// a minimal MQTT 3.1.1 client in the simulator. All commands go through the engine CommandBus.
#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "gc/engine.hpp"
#include "gc/status_json.hpp"

namespace gc {

class IMqttTransport {
public:
    virtual ~IMqttTransport() = default;
    virtual bool publish(const std::string& topic, const std::string& payload, int qos, bool retain) = 0;
    virtual bool subscribe(const std::string& topic, int qos) = 0;
};

struct MqttStats {
    uint32_t connects = 0;
    uint32_t rx = 0;
    uint32_t rejected_retained = 0;
    uint32_t rejected_dup = 0;
    uint32_t rejected_window = 0;
    uint32_t rejected_stale = 0;
    uint32_t rejected_invalid = 0;
    uint32_t rejected_rate = 0;
    uint32_t commands = 0;
    uint32_t publish_failures = 0;
    bool connected = false;
};

class MqttBridge {
public:
    static constexpr uint32_t kSubscribeQuietMs = 3000;   // ignore commands right after (re)subscribe
    static constexpr int64_t kMaxCommandAgeS = 30;        // optional "ts" field freshness
    static constexpr uint32_t kIdleStatePeriodMs = 60000;
    static constexpr uint32_t kActiveStatePeriodMs = 1000;
    static constexpr size_t kDiscoveryPerPoll = 8;        // bounds the MQTT outbox on the device

    MqttBridge(Engine& engine, const DeviceInfo& info, IMqttTransport& t);

    // Topic layout derived from the configuration (call before connecting and after config changes).
    void configure(const MqttCfg& cfg);
    std::string base() const;
    std::string availability_topic() const;
    static const char* online() { return "online"; }
    static const char* offline() { return "offline"; }

    // Transport callbacks (any single thread).
    void on_connected(uint64_t now_ms);
    void on_disconnected();
    void on_message(const std::string& topic, const std::string& payload, bool retain, bool dup, uint64_t now_ms);
    // Periodic: publishes state when the snapshot changed (rate limited) and refreshes discovery on config change.
    void poll(uint64_t now_ms);

    MqttStats stats() const;
    bool discovery_pending() const;

private:
    void publish_discovery(const Config& c);
    void remove_discovery(const std::set<std::string>& topics);
    void publish_state(const StatusSnapshot& s, uint64_t now_ms);
    // Called with mu_ held through `lk`; the lock is released while waiting for the engine.
    void handle_command(const std::string& sub, const std::string& payload, bool dup, uint64_t now_ms,
                        std::unique_lock<std::mutex>& lk);
    bool take_token(uint64_t now_ms);
    static constexpr uint32_t kRatePerS = 5;  // commands per second (burst kRateBurst); STOP is exempt
    static constexpr uint32_t kRateBurst = 10;
    uint32_t tokens_milli_ = kRateBurst * 1000;
    uint64_t tokens_ms_ = 0;
    bool pub(const std::string& topic, const std::string& payload, bool retain, int qos = 0);
    std::string disc_topic(const char* component, const std::string& object) const;
    void add_device(cJSON* o) const;

    Engine& engine_;
    DeviceInfo info_;
    IMqttTransport& t_;
    mutable std::mutex mu_;
    MqttCfg cfg_;
    std::string base_;
    bool connected_ = false;
    uint64_t subscribed_ms_ = 0;
    uint32_t published_version_ = 0;
    uint64_t published_ms_ = 0;
    uint32_t discovery_revision_ = 0xFFFFFFFF;
    std::set<std::string> discovery_topics_;
    std::vector<std::pair<std::string, std::string>> discovery_queue_;  // pending retained configs
    std::map<std::string, std::string> last_zone_state_;
    MqttStats stats_;
};

}  // namespace gc
