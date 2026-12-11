#include <mutex>
#include <vector>

#include "engine_rig.hpp"
#include "gc/mqtt_bridge.hpp"
#include "testing.hpp"

using namespace gc;
using gctest::EngineRig;

namespace {

struct Pub {
    std::string topic, payload;
    int qos;
    bool retain;
};

struct FakeTransport : IMqttTransport {
    std::mutex mu;
    std::vector<Pub> pubs;
    std::vector<std::string> subs;
    bool publish(const std::string& t, const std::string& p, int q, bool r) override {
        std::lock_guard<std::mutex> lk(mu);
        pubs.push_back({t, p, q, r});
        return true;
    }
    bool subscribe(const std::string& t, int) override {
        std::lock_guard<std::mutex> lk(mu);
        subs.push_back(t);
        return true;
    }
    size_t count_prefix(const std::string& pre, bool retained_only = false) {
        std::lock_guard<std::mutex> lk(mu);
        size_t n = 0;
        for (auto& p : pubs) {
            if (p.topic.compare(0, pre.size(), pre) == 0 && (!retained_only || p.retain)) ++n;
        }
        return n;
    }
    std::vector<Pub> all(const std::string& topic) {
        std::lock_guard<std::mutex> lk(mu);
        std::vector<Pub> out;
        for (auto& p : pubs) {
            if (p.topic == topic) out.push_back(p);
        }
        return out;
    }
    std::string last(const std::string& topic) {
        std::lock_guard<std::mutex> lk(mu);
        for (auto it = pubs.rbegin(); it != pubs.rend(); ++it) {
            if (it->topic == topic) return it->payload;
        }
        return "<none>";
    }
    bool any_retained_command() {
        std::lock_guard<std::mutex> lk(mu);
        for (auto& p : pubs) {
            if (p.retain && p.topic.find("/cmd/") != std::string::npos) return true;
        }
        return false;
    }
};

struct MqttRig {
    EngineRig r;
    FakeTransport t;
    MqttBridge b{r.engine, r.info, t, &r.log};
    std::string base = "gardencontrol/gc-test01";
    MqttRig() {
        MqttCfg c;
        c.enabled = true;
        b.configure(c);
        b.on_connected(r.clock.mono_ms());
        drain();
    }
    void drain() {
        for (int i = 0; i < 100; ++i) b.poll(r.clock.mono_ms());
    }
    std::string cmd(const std::string& sub, const std::string& payload, bool retain = false, bool dup = false) {
        b.on_message(base + "/cmd/" + sub, payload, retain, dup, r.clock.mono_ms());
        return gctest::jstr(t.last(base + "/cmd_result"), "result");
    }
};

}  // namespace

TEST("mqtt: birth, subscriptions, discovery and state are published") {
    MqttRig m;
    CHECK_EQ(m.t.last(m.base + "/availability"), std::string("online"));
    REQUIRE(m.t.subs.size() == 2u);
    CHECK_EQ(m.t.subs[0], m.base + "/cmd/#");
    CHECK_EQ(m.t.subs[1], std::string("homeassistant/status"));
    CHECK(m.t.count_prefix("homeassistant/button/gc-test01/zone1_start/config", true) == 1u);
    CHECK(m.t.count_prefix("homeassistant/number/gc-test01/zone3_duration/config", true) == 1u);
    CHECK(m.t.count_prefix("homeassistant/button/gc-test01/stop_all/config", true) == 1u);
    CHECK(m.t.count_prefix("homeassistant/select/", true) == 0u);  // arming via MQTT disabled by default
    CHECK(m.t.last(m.base + "/state").find("\"mode\":\"disarmed\"") != std::string::npos);
    CHECK(!m.t.any_retained_command());
    // HA restart (birth) triggers republication.
    size_t before = m.t.count_prefix("homeassistant/");
    m.b.on_message("homeassistant/status", "online", false, false, m.r.clock.mono_ms());
    m.drain();
    CHECK(m.t.count_prefix("homeassistant/") > before);
}

TEST("mqtt: retained, duplicate, reconnect-window and stale commands are rejected") {
    MqttRig m;
    m.r.post("/api/v1/arm", "{\"mode\":\"manual\"}");
    CHECK_EQ(m.cmd("zone/1/start", "PRESS"), std::string("rejected_reconnect_window"));
    m.r.advance(3100);
    m.b.on_message(m.base + "/cmd/zone/1/start", "PRESS", true, false, m.r.clock.mono_ms());
    CHECK_EQ(m.b.stats().rejected_retained, 1u);
    CHECK_EQ(m.r.local.physical(), 0u);
    CHECK_EQ(m.cmd("zone/1/start", "PRESS", false, true), std::string("rejected_duplicate"));
    CHECK_EQ(m.cmd("zone/1/start", "{\"ts\":1000,\"request_id\":\"x\"}"), std::string("stale"));
    CHECK_EQ(m.r.local.physical(), 0u);
    CHECK_EQ(m.cmd("zone/1/start", "{\"duration_s\":20,\"request_id\":\"m1\"}"), std::string("ok"));
    CHECK(m.r.local.physical() & 1u);
    CHECK_EQ(m.cmd("zone/1/start", "{\"duration_s\":20,\"request_id\":\"m1\"}"), std::string("duplicate"));
    CHECK_EQ(m.cmd("zone/1/start", "PRESS"), std::string("already_active"));
    CHECK_EQ(m.cmd("zone/99/start", "PRESS"), std::string("not_found"));
    CHECK_EQ(m.cmd("zone/1/open_relay", "1"), std::string("unknown_command"));
    // Empty payload (clearing a retained message) never acts, even for STOP-less topics.
    m.r.post("/api/v1/zones/1/stop");
    uint32_t before = m.b.stats().commands;
    m.b.on_message(m.base + "/cmd/zone/2/start", "", false, false, m.r.clock.mono_ms());
    CHECK_EQ(m.b.stats().commands, before);
    CHECK(!(m.r.local.physical() & 2u));
    CHECK_EQ(m.cmd("relay/1/on", "1"), std::string("unknown_command"));
}

TEST("mqtt: STOP honoured immediately, arming via MQTT refused by default") {
    MqttRig m;
    m.r.post("/api/v1/arm", "{\"mode\":\"manual\"}");
    m.r.post("/api/v1/zones/2/start", "{\"request_id\":\"w1\"}");
    m.r.advance(10);
    CHECK(m.r.local.physical() & 2u);
    // Inside the quiet window and flagged as duplicate: STOP still works.
    CHECK_EQ(m.cmd("stop", "PRESS", false, true), std::string("ok"));
    CHECK_EQ(m.r.local.physical(), 0u);
    m.r.advance(3100);
    CHECK_EQ(m.cmd("mode", "auto"), std::string("not_allowed"));
    CHECK(m.r.snap()->mode == Mode::Disarmed);
    CHECK_EQ(m.cmd("mode", "disarmed"), std::string("ok"));
    CHECK_EQ(m.cmd("zone/1/duration", "45"), std::string("ok"));
    m.r.advance(10);
    m.r.advance(1100);
    m.b.poll(m.r.clock.mono_ms());
    CHECK(m.t.last(m.base + "/zone/1/state").find("\"manual_duration_s\":45") != std::string::npos);
}

TEST("mqtt: allow_arm exposes mode select and permits arming") {
    EngineRig r;
    FakeTransport t;
    MqttBridge b(r.engine, r.info, t);
    MqttCfg c;
    c.enabled = true;
    c.allow_arm = true;
    c.host = "127.0.0.1";
    Config cfg = gctest::base_config();
    cfg.mqtt = c;
    cfg.revision = 1;
    Command ac;
    ac.type = CmdType::ApplyConfig;
    ac.config = std::make_shared<Config>(cfg);
    ac.expected_revision = 0;
    REQUIRE(r.engine.bus().call(ac, 1000).err == Err::Ok);
    b.configure(c);
    b.on_connected(r.clock.mono_ms());
    r.advance(3100);
    for (int i = 0; i < 100; ++i) b.poll(r.clock.mono_ms());
    CHECK(t.count_prefix("homeassistant/select/gc-test01/mode_select/config", true) == 1u);
    b.on_message("gardencontrol/gc-test01/cmd/mode", "auto", false, false, r.clock.mono_ms());
    CHECK(r.snap()->mode == Mode::Auto);
}

TEST("mqtt: removed zone discovery is cleared") {
    MqttRig m;
    Config cfg = gctest::base_config();
    cfg.zones.pop_back();  // remove zone 3
    cfg.revision = 1;
    Command ac;
    ac.type = CmdType::ApplyConfig;
    ac.config = std::make_shared<Config>(cfg);
    ac.expected_revision = 0;
    REQUIRE(m.r.engine.bus().call(ac, 1000).err == Err::Ok);
    m.r.advance(1100);
    m.drain();
    CHECK_EQ(m.t.last("homeassistant/button/gc-test01/zone3_start/config"), std::string(""));
    CHECK(!m.b.discovery_pending());
}

// ---- GardenControl Link protocol 1 (docs/PROTOCOL.md) ----

TEST("mqtt proto1: retained meta with protocol, boot id and revision; refreshed on config change") {
    MqttRig m;
    std::vector<Pub> metas = m.t.all(m.base + "/meta");
    REQUIRE(!metas.empty());
    CHECK(metas.back().retain);
    CHECK_EQ(metas.back().qos, 1);
    const std::string meta = metas.back().payload;
    CHECK_EQ(gctest::jstr(meta, "proto"), std::string("1"));
    CHECK_EQ(gctest::jstr(meta, "device_id"), std::string("gc-test01"));
    CHECK_EQ(gctest::jstr(meta, "boot_id"), std::string("0011223344556677"));
    CHECK_EQ(gctest::jstr(meta, "config_revision"), std::string("0"));
    CHECK_EQ(gctest::jstr(meta, "api"), std::string("v1"));
    CHECK(meta.find("\"event_stream\"") != std::string::npos);
    CHECK(meta.find("\"api_tokens\"") != std::string::npos);
    // Meta is published before the birth message (server sees the protocol version first).
    {
        std::lock_guard<std::mutex> lk(m.t.mu);
        size_t meta_i = 0, avail_i = 0;
        for (size_t i = 0; i < m.t.pubs.size(); ++i) {
            if (m.t.pubs[i].topic == m.base + "/meta" && !meta_i) meta_i = i + 1;
            if (m.t.pubs[i].topic == m.base + "/availability" && !avail_i) avail_i = i + 1;
        }
        CHECK(meta_i != 0 && meta_i < avail_i);
    }
    CHECK(m.t.last(m.base + "/state").find("\"revision\":0") != std::string::npos);
    Config cfg = gctest::base_config();
    cfg.revision = 1;
    Command ac;
    ac.type = CmdType::ApplyConfig;
    ac.config = std::make_shared<Config>(cfg);
    ac.expected_revision = 0;
    REQUIRE(m.r.engine.bus().call(ac, 1000).err == Err::Ok);
    m.r.advance(1100);
    m.drain();
    CHECK_EQ(gctest::jstr(m.t.last(m.base + "/meta"), "config_revision"), std::string("1"));
    CHECK(m.t.last(m.base + "/state").find("\"revision\":1") != std::string::npos);
    CHECK(!m.t.any_retained_command());
}

TEST("mqtt proto1: history events are streamed in order, not retained, starting at connect") {
    MqttRig m;
    const uint32_t at_connect = m.r.log.last_seq();
    CHECK(m.t.all(m.base + "/event").empty());  // older events are fetched over REST, not replayed
    m.r.post("/api/v1/arm", "{\"mode\":\"manual\"}");
    m.r.post("/api/v1/zones/1/start", "{\"request_id\":\"e1\",\"duration_s\":30}");
    m.r.advance(10);
    m.r.post("/api/v1/stop");
    m.r.advance(10);
    m.drain();
    std::vector<Pub> ev = m.t.all(m.base + "/event");
    REQUIRE(ev.size() >= 3u);
    uint32_t prev = at_connect;
    bool started = false, stopped = false;
    for (const Pub& p : ev) {
        CHECK(!p.retain);
        CHECK_EQ(p.qos, 1);
        uint32_t seq = static_cast<uint32_t>(std::stoul(gctest::jstr(p.payload, "seq")));
        CHECK_EQ(seq, prev + 1);  // contiguous within one boot
        prev = seq;
        CHECK_EQ(gctest::jstr(p.payload, "boot_id"), std::string("0011223344556677"));
        started = started || gctest::jstr(p.payload, "type") == "zone_started";
        stopped = stopped || gctest::jstr(p.payload, "type") == "zone_stopped";
    }
    CHECK(started);
    CHECK(stopped);
    CHECK_EQ(prev, m.r.log.last_seq());
    CHECK_EQ(m.b.stats().events_published, static_cast<uint32_t>(ev.size()));
    CHECK_EQ(m.b.stats().event_gaps, 0u);
}

TEST("mqtt proto1: event stream bounded per poll and resumes after a full outbox") {
    MqttRig m;
    // 20 mode changes (each one is a history event) between two polls.
    for (int i = 0; i < 10; ++i) {
        m.r.post("/api/v1/arm", "{\"mode\":\"manual\"}");
        m.r.post("/api/v1/disarm");
        m.r.advance(400);  // refill the API rate limiter (fake clock)
    }
    // Fewer events than written may be pending; every poll publishes at most kEventsPerPoll.
    size_t before = m.t.all(m.base + "/event").size();
    m.b.poll(m.r.clock.mono_ms());
    size_t after = m.t.all(m.base + "/event").size();
    CHECK(after - before <= MqttBridge::kEventsPerPoll);
    m.drain();
    std::vector<Pub> ev = m.t.all(m.base + "/event");
    REQUIRE(!ev.empty());
    CHECK_EQ(static_cast<uint32_t>(std::stoul(gctest::jstr(ev.back().payload, "seq"))), m.r.log.last_seq());
}

TEST("mqtt proto1: cmd_result carries protocol, boot id and request id (also for STOP); JSON mode") {
    MqttRig m;
    m.r.advance(3100);
    // Plain-text disarm (protocol 0) still works.
    CHECK_EQ(m.cmd("mode", "disarmed"), std::string("ok"));
    // JSON mode with request id: arming via MQTT is still refused by default (allow_arm=false).
    CHECK_EQ(m.cmd("mode", "{\"mode\":\"manual\",\"request_id\":\"s-arm1\"}"), std::string("not_allowed"));
    CHECK_EQ(gctest::jstr(m.t.last(m.base + "/cmd_result"), "request_id"), std::string("s-arm1"));
    CHECK_EQ(m.cmd("mode", "{\"mode\":\"disarmed\",\"request_id\":\"s-dis1\"}"), std::string("ok"));
    CHECK_EQ(m.cmd("mode", "{\"mode\":\"bogus\"}"), std::string("invalid_mode"));
    CHECK_EQ(m.cmd("mode", "{\"mode\":5}"), std::string("invalid_mode"));
    CHECK_EQ(m.cmd("mode", "{\"request_id\":\"x\"}"), std::string("invalid_mode"));
    m.r.post("/api/v1/arm", "{\"mode\":\"manual\"}");
    m.r.post("/api/v1/zones/2/start", "{\"request_id\":\"w2\"}");
    m.r.advance(10);
    CHECK(m.r.local.physical() & 2u);
    CHECK_EQ(m.cmd("stop", "{\"request_id\":\"s-stop1\"}"), std::string("ok"));
    CHECK_EQ(m.r.local.physical(), 0u);
    const std::string res = m.t.last(m.base + "/cmd_result");
    CHECK_EQ(gctest::jstr(res, "request_id"), std::string("s-stop1"));
    CHECK_EQ(gctest::jstr(res, "proto"), std::string("1"));
    CHECK_EQ(gctest::jstr(res, "boot_id"), std::string("0011223344556677"));
    CHECK(gctest::jstr(res, "ts") != std::string("0"));  // rig wall clock is valid
    // A malformed STOP payload still stops (safe direction) and simply has no request id.
    m.r.post("/api/v1/arm", "{\"mode\":\"manual\"}");
    m.r.post("/api/v1/zones/2/start", "{\"request_id\":\"w3\"}");
    m.r.advance(10);
    CHECK_EQ(m.cmd("stop", "{broken"), std::string("ok"));
    CHECK_EQ(m.r.local.physical(), 0u);
    CHECK_EQ(gctest::jstr(m.t.last(m.base + "/cmd_result"), "request_id"), std::string(""));
}

TEST("audit A-10: MQTT request ids follow the REST rule; an invalid STOP id is not echoed, the STOP still runs") {
    MqttRig m;
    m.r.advance(3100);
    CHECK_EQ(m.cmd("mode", "{\"mode\":\"disarmed\",\"request_id\":\"a b/x\"}"), std::string("bad_request_id"));
    CHECK_EQ(m.cmd("mode", "{\"mode\":\"disarmed\",\"request_id\":\"01HZX-ok_1\"}"), std::string("ok"));
    m.r.post("/api/v1/arm", "{\"mode\":\"manual\"}");
    m.r.post("/api/v1/zones/2/start", "{\"request_id\":\"w9\"}");
    m.r.advance(10);
    REQUIRE(m.r.local.physical() & 2u);
    CHECK_EQ(m.cmd("stop", "{\"request_id\":\"a b/x\"}"), std::string("ok"));
    CHECK_EQ(m.r.local.physical(), 0u);
    CHECK_EQ(gctest::jstr(m.t.last(m.base + "/cmd_result"), "request_id"), std::string(""));
}
