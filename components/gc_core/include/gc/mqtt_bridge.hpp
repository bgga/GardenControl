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
#include "gc/flow.hpp"
#include "gc/sensor_monitor.hpp"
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
    uint32_t events_published = 0;  // B/event (protocol 1)
    uint32_t event_gaps = 0;        // RAM event log overwritten before the events were published
    uint32_t publish_lost = 0;      // transport reported messages dropped before sending (on_publish_lost)
    bool connected = false;
};

class MqttBridge {
public:
    static constexpr uint32_t kSubscribeQuietMs = 3000;   // ignore commands right after (re)subscribe
    static constexpr int64_t kMaxCommandAgeS = 30;        // optional "ts" field freshness
    static constexpr uint32_t kIdleStatePeriodMs = 60000;
    static constexpr uint32_t kActiveStatePeriodMs = 1000;
    static constexpr size_t kDiscoveryPerPoll = 8;        // bounds the MQTT outbox on the device
    static constexpr size_t kEventsPerPoll = 8;           // B/event messages per poll (outbox bound)
    static constexpr uint32_t kMetaPeriodMs = 600000;     // retained B/meta refresh
    static constexpr uint32_t kStateRefreshMs = 300000;   // retained zone/program states re-sent unchanged
    static constexpr uint32_t kResendMinMs = 10000;       // at most one forced re-send per 10 s after a loss
    static constexpr uint32_t kSensorPeriodMs = 10000;    // a changing value; a changed state or alarm goes out at once
    static constexpr size_t kSensorsPerPoll = 4;          // B/sensor messages per poll (outbox bound)

    // `log` (optional) feeds the B/event stream (docs/PROTOCOL.md); events are pulled from the RAM log in
    // poll(), never pushed from the engine thread.
    // `sensors` (optional) adds B/sensor/<id>/state and the Home Assistant entities of the sensors (ADR-057).
    // `flow` (optional) adds B/flow/state and the entities of the flow meter (ADR-063).
    MqttBridge(Engine& engine, const DeviceInfo& info, IMqttTransport& t, const EventLog* log = nullptr,
               const SensorMonitor* sensors = nullptr, const FlowMeter* flow = nullptr);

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
    // The transport dropped queued messages before sending them (esp-mqtt outbox expiry, ADR-044). Retained
    // state, zone and program states and meta are re-sent on a later poll (rate limited by kResendMinMs).
    void on_publish_lost();
    // Periodic: publishes state when the snapshot changed (rate limited) and refreshes discovery on config change.
    void poll(uint64_t now_ms);

    MqttStats stats() const;
    bool discovery_pending() const;

private:
    void publish_discovery(const Config& c);
    void remove_discovery(const std::set<std::string>& topics);
    void publish_state(const StatusSnapshot& s, uint64_t now_ms);
    void publish_meta(const StatusSnapshot& s, uint64_t now_ms);
    void publish_events();
    void publish_sensors(uint64_t now_ms);
    std::string sensor_topic(uint32_t id) const { return base_ + "/sensor/" + std::to_string(id) + "/state"; }
    std::string sensor_node() const { return cfg_.discovery_prefix + "/sensor/" + info_.device_id + "_sensor/"; }
    void remove_sensor(uint32_t id);
    std::string flow_topic() const { return base_ + "/flow/state"; }
    void discover_flow(const Config& c, std::set<std::string>& topics);
    void publish_flow(const Config* c, uint64_t now_ms);
    // Entities of the kinds that every zone, every program and the optional entities have (audit F-11).
    std::string own_node(const char* component) const {
        return cfg_.discovery_prefix + "/" + component + "/" + info_.device_id + "/";
    }
    void check_own_entity(const std::string& topic);
    void remove_item(bool zone, uint16_t id);
    void remove_item_state(bool zone, uint16_t id);
    void resend_sensors();
    void drop_queued_entities();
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
    const EventLog* log_;
    const SensorMonitor* sensors_;
    const FlowMeter* flow_;
    struct SensorSent {
        std::string key;   // type, unit, state and alarm; empty = send again
        std::string body;  // empty = never sent
        uint64_t ms = 0;
    };
    std::map<uint32_t, SensorSent> sensors_sent_;
    SensorSent flow_sent_;
    uint32_t event_seq_ = 0;          // last event published on B/event
    uint32_t meta_revision_ = 0xFFFFFFFF;
    uint64_t meta_ms_ = 0;
    std::string meta_boot_id_;
    bool meta_time_valid_ = false;
    std::string boot_id_;             // from the latest snapshot (cmd_result)
    mutable std::mutex mu_;
    MqttCfg cfg_;
    std::string base_;
    bool connected_ = false;
    bool resend_pending_ = false;     // on_publish_lost() seen, re-send not done yet (fills padding)
    uint64_t subscribed_ms_ = 0;
    uint32_t published_version_ = 0;
    uint64_t published_ms_ = 0;
    uint32_t discovery_revision_ = 0xFFFFFFFF;
    std::set<std::string> discovery_topics_;
    std::vector<std::pair<std::string, std::string>> discovery_queue_;  // pending retained configs
    std::map<std::string, std::string> last_zone_state_;
    uint64_t refreshed_ms_ = 0;       // last time last_zone_state_ was cleared for a periodic re-send
    uint64_t resent_ms_ = 0;          // last forced re-send after on_publish_lost()
    MqttStats stats_;
};

}  // namespace gc
