// Minimal MQTT 3.1.1 client (TCP, no TLS) for the simulator. QoS 0/1 publish, QoS 1 subscribe, LWT,
// clean session, keepalive, reconnect with backoff. Not used on the device (esp-mqtt there).
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

#include "gc/mqtt_bridge.hpp"

namespace sim {

struct MqttOptions {
    std::string host = "127.0.0.1";
    bool loopback_only = true;  // refuse a host that resolves outside 127.0.0.0/8 (simulator rule)
    uint16_t port = 18883;
    std::string client_id;
    std::string username;
    std::string password;
    std::string will_topic;
    std::string will_payload = "offline";
    uint16_t keepalive_s = 30;
};

class MqttClient : public gc::IMqttTransport {
public:
    std::function<void()> on_connect;
    std::function<void()> on_disconnect;
    std::function<void(const std::string&, const std::string&, bool retain, bool dup)> on_message;
    std::function<void()> on_tick;  // called ~every 100 ms from the client thread

    explicit MqttClient(MqttOptions o) : o_(std::move(o)) {}
    // Blocking loop until `running` becomes false.
    void run(const std::atomic<bool>& running);

    bool publish(const std::string& topic, const std::string& payload, int qos, bool retain) override;
    bool subscribe(const std::string& topic, int qos) override;
    bool connected() const { return fd_ >= 0 && up_; }
    std::string last_error() const;

private:
    bool connect_once(std::string& err);
    bool send_packet(uint8_t header, const std::string& body);
    bool handle_packet(uint8_t header, const std::string& body);
    void drop();

    MqttOptions o_;
    int fd_ = -1;
    std::atomic<bool> up_{false};
    std::mutex wmu_;
    uint16_t next_id_ = 1;
    mutable std::mutex emu_;
    std::string err_;
};

}  // namespace sim
