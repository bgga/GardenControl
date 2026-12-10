#include "mqtt_client.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <thread>

namespace sim {

static void put_str(std::string& b, const std::string& s) {
    b.push_back(static_cast<char>((s.size() >> 8) & 0xFF));
    b.push_back(static_cast<char>(s.size() & 0xFF));
    b += s;
}

static uint64_t now_ms() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::steady_clock::now().time_since_epoch())
                                     .count());
}

std::string MqttClient::last_error() const {
    std::lock_guard<std::mutex> lk(emu_);
    return err_;
}

bool MqttClient::send_packet(uint8_t header, const std::string& body) {
    std::string p;
    p.push_back(static_cast<char>(header));
    size_t len = body.size();
    do {
        uint8_t d = len % 128;
        len /= 128;
        if (len) d |= 0x80;
        p.push_back(static_cast<char>(d));
    } while (len);
    p += body;
    std::lock_guard<std::mutex> lk(wmu_);
    if (fd_ < 0) return false;
    size_t off = 0;
    while (off < p.size()) {
        ssize_t n = send(fd_, p.data() + off, p.size() - off, MSG_NOSIGNAL);
        if (n <= 0) return false;
        off += static_cast<size_t>(n);
    }
    return true;
}

bool MqttClient::publish(const std::string& topic, const std::string& payload, int qos, bool retain) {
    if (!up_) return false;
    std::string b;
    put_str(b, topic);
    if (qos > 0) {
        uint16_t id = next_id_++;
        if (!next_id_) next_id_ = 1;
        b.push_back(static_cast<char>(id >> 8));
        b.push_back(static_cast<char>(id & 0xFF));
    }
    b += payload;
    uint8_t h = static_cast<uint8_t>(0x30 | ((qos > 0 ? 1 : 0) << 1) | (retain ? 1 : 0));
    return send_packet(h, b);
}

bool MqttClient::subscribe(const std::string& topic, int qos) {
    std::string b;
    uint16_t id = next_id_++;
    if (!next_id_) next_id_ = 1;
    b.push_back(static_cast<char>(id >> 8));
    b.push_back(static_cast<char>(id & 0xFF));
    put_str(b, topic);
    b.push_back(static_cast<char>(qos > 0 ? 1 : 0));
    return send_packet(0x82, b);
}

void MqttClient::drop() {
    std::lock_guard<std::mutex> lk(wmu_);
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
    up_ = false;
}

bool MqttClient::connect_once(std::string& err) {
    addrinfo hints = {}, *res = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(o_.host.c_str(), std::to_string(o_.port).c_str(), &hints, &res) != 0 || !res) {
        err = "resolve failed";
        return false;
    }
    if (o_.loopback_only) {
        // Check the resolved address, not the name: "127.example.com" must not pass.
        const auto* sin = reinterpret_cast<const sockaddr_in*>(res->ai_addr);
        if ((ntohl(sin->sin_addr.s_addr) >> 24) != 127) {
            freeaddrinfo(res);
            err = "refused: broker does not resolve to loopback";
            return false;
        }
    }
    int fd = socket(res->ai_family, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0 || ::connect(fd, res->ai_addr, res->ai_addrlen) != 0) {
        err = std::string("connect: ") + std::strerror(errno);
        if (fd >= 0) close(fd);
        freeaddrinfo(res);
        return false;
    }
    freeaddrinfo(res);
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    {
        std::lock_guard<std::mutex> lk(wmu_);
        fd_ = fd;
    }
    std::string b;
    put_str(b, "MQTT");
    b.push_back(4);
    uint8_t flags = 0x02;  // clean session
    if (!o_.will_topic.empty()) flags |= 0x04 | 0x08 | 0x20;  // will, QoS1, retain
    if (!o_.username.empty()) flags |= 0x80;
    if (!o_.password.empty()) flags |= 0x40;
    b.push_back(static_cast<char>(flags));
    b.push_back(static_cast<char>(o_.keepalive_s >> 8));
    b.push_back(static_cast<char>(o_.keepalive_s & 0xFF));
    put_str(b, o_.client_id);
    if (!o_.will_topic.empty()) {
        put_str(b, o_.will_topic);
        put_str(b, o_.will_payload);
    }
    if (!o_.username.empty()) put_str(b, o_.username);
    if (!o_.password.empty()) put_str(b, o_.password);
    if (!send_packet(0x10, b)) {
        err = "send connect failed";
        drop();
        return false;
    }
    pollfd p = {fd, POLLIN, 0};
    uint8_t ack[4];
    if (poll(&p, 1, 5000) <= 0 || recv(fd, ack, 4, MSG_WAITALL) != 4 || ack[0] != 0x20 || ack[3] != 0) {
        err = "connack refused or timeout";
        drop();
        return false;
    }
    up_ = true;
    return true;
}

bool MqttClient::handle_packet(uint8_t header, const std::string& body) {
    uint8_t type = header >> 4;
    if (type == 3) {  // PUBLISH
        if (body.size() < 2) return false;
        size_t tl = (static_cast<uint8_t>(body[0]) << 8) | static_cast<uint8_t>(body[1]);
        if (body.size() < 2 + tl) return false;
        std::string topic = body.substr(2, tl);
        int qos = (header >> 1) & 3;
        bool dup = header & 0x08, retain = header & 0x01;
        size_t off = 2 + tl;
        if (qos > 0) {
            if (body.size() < off + 2) return false;
            std::string ack = body.substr(off, 2);
            off += 2;
            if (qos == 1) send_packet(0x40, ack);
            else return false;  // QoS 2 never requested
        }
        if (on_message) on_message(topic, body.substr(off), retain, dup);
    }
    return true;  // CONNACK/PUBACK/SUBACK/PINGRESP need no action
}

void MqttClient::run(const std::atomic<bool>& running) {
    uint32_t backoff_ms = 1000;
    while (running) {
        std::string err;
        if (!connect_once(err)) {
            {
                std::lock_guard<std::mutex> lk(emu_);
                err_ = err;
            }
            for (uint32_t w = 0; w < backoff_ms && running; w += 100) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if (on_tick) on_tick();
            }
            backoff_ms = backoff_ms < 30000 ? backoff_ms * 2 : 30000;
            continue;
        }
        backoff_ms = 1000;
        {
            std::lock_guard<std::mutex> lk(emu_);
            err_.clear();
        }
        if (on_connect) on_connect();
        std::string buf;
        uint64_t last_tx = now_ms(), last_rx = now_ms();
        bool ok = true;
        while (running && ok) {
            pollfd p = {fd_, POLLIN, 0};
            int pr = poll(&p, 1, 100);
            if (pr > 0) {
                char tmp[4096];
                ssize_t n = recv(fd_, tmp, sizeof tmp, 0);
                if (n <= 0) break;
                buf.append(tmp, static_cast<size_t>(n));
                last_rx = now_ms();
                for (;;) {
                    if (buf.size() < 2) break;
                    size_t len = 0, mul = 1, i = 1;
                    bool complete = false;
                    for (; i < buf.size() && i <= 4; ++i) {
                        uint8_t d = static_cast<uint8_t>(buf[i]);
                        len += (d & 0x7F) * mul;
                        mul *= 128;
                        if (!(d & 0x80)) {
                            complete = true;
                            break;
                        }
                    }
                    if (!complete) {
                        if (i > 4) ok = false;
                        break;
                    }
                    if (len > 256 * 1024) {
                        ok = false;
                        break;
                    }
                    if (buf.size() < i + 1 + len) break;
                    uint8_t header = static_cast<uint8_t>(buf[0]);
                    std::string body = buf.substr(i + 1, len);
                    buf.erase(0, i + 1 + len);
                    if (!handle_packet(header, body)) {
                        ok = false;
                        break;
                    }
                }
            } else if (pr < 0 && errno != EINTR) {
                break;
            }
            uint64_t t = now_ms();
            if (t - last_tx > o_.keepalive_s * 500ull) {
                send_packet(0xC0, "");
                last_tx = t;
            }
            if (t - last_rx > o_.keepalive_s * 1500ull) break;
            if (on_tick) on_tick();
        }
        // Graceful disconnect when stopping; otherwise the broker publishes our LWT.
        if (!running) send_packet(0xE0, "");
        drop();
        if (on_disconnect) on_disconnect();
    }
}

}  // namespace sim
