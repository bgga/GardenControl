#include "gc/mqtt_bridge.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "gc/api.hpp"  // valid_request_id
#include "gc/tz.hpp"

namespace gc {

namespace {

struct Names {
    const char* mode;
    const char* phase;
    const char* zone;
    const char* remaining;
    const char* problem;
    const char* alarms;
    const char* rain;
    const char* next_run;
    const char* uptime;
    const char* stop_all;
    const char* disarm;
    const char* ack;
    const char* mode_select;
    const char* running;
    const char* start;
    const char* stop;
    const char* duration;
    const char* flow_rate;
    const char* flow_total;
};

const Names kPl = {"Tryb",         "Faza",          "Aktywna sekcja", "Pozostały czas", "Problem",
                   "Liczba alarmów", "Deszcz",      "Następny start", "Czas pracy",     "STOP wszystko",
                   "Rozbrój",      "Potwierdź alarmy", "Tryb pracy", "podlewa",        "start",
                   "stop",         "czas ręczny", "Przepływ wody", "Zużycie wody"};
const Names kEn = {"Mode",      "Phase",   "Active zone", "Remaining",    "Problem", "Alarm count",
                   "Rain",      "Next run", "Uptime",     "STOP all",     "Disarm",  "Acknowledge alarms",
                   "Operating mode", "running", "start",   "stop",         "manual duration",
                   "Water flow", "Water usage"};

bool parse_id(const std::string& s, uint16_t& out) {
    if (s.empty() || s.size() > 3) return false;
    unsigned v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + static_cast<unsigned>(c - '0');
    }
    if (v == 0 || v > kMaxId) return false;
    out = static_cast<uint16_t>(v);
    return true;
}

const char* const kFlowEntities[] = {"flow_rate", "flow_total"};

}  // namespace

MqttBridge::MqttBridge(Engine& engine, const DeviceInfo& info, IMqttTransport& t, const EventLog* log,
                       const SensorMonitor* sensors, const FlowMeter* flow)
    : engine_(engine), info_(info), t_(t), log_(log), sensors_(sensors), flow_(flow) {}

void MqttBridge::configure(const MqttCfg& cfg) {
    std::lock_guard<std::mutex> lk(mu_);
    cfg_ = cfg;
    base_ = cfg.base_topic + "/" + info_.device_id;
    discovery_revision_ = 0xFFFFFFFF;  // force discovery refresh
}

std::string MqttBridge::base() const {
    std::lock_guard<std::mutex> lk(mu_);
    return base_;
}

std::string MqttBridge::availability_topic() const {
    std::lock_guard<std::mutex> lk(mu_);
    return base_ + "/availability";
}

MqttStats MqttBridge::stats() const {
    std::lock_guard<std::mutex> lk(mu_);
    return stats_;
}

bool MqttBridge::pub(const std::string& topic, const std::string& payload, bool retain, int qos) {
    bool ok = t_.publish(topic, payload, qos, retain);
    if (!ok) ++stats_.publish_failures;
    return ok;
}

void MqttBridge::on_connected(uint64_t now_ms) {
    std::lock_guard<std::mutex> lk(mu_);
    connected_ = true;
    stats_.connected = true;
    ++stats_.connects;
    t_.subscribe(base_ + "/cmd/#", 1);
    if (cfg_.discovery) t_.subscribe(cfg_.discovery_prefix + "/status", 1);
    // The retained entities of our own sensors: one that is no longer configured (removed while MQTT was down, followed
    // by a restart) is found here and cleared, see on_message().
    if (cfg_.discovery && (sensors_ || flow_)) t_.subscribe(sensor_node() + "+/config", 1);
    // The same for zones, programs and optional entities. One kind is enough to find them all: every zone and program has
    // one binary_sensor. Asking for every entity would send up to 200 messages through the small receive buffer.
    if (cfg_.discovery) {
        t_.subscribe(own_node("binary_sensor") + "+/config", 1);
        t_.subscribe(own_node("select") + "+/config", 1);
    }
    subscribed_ms_ = now_ms;
    // Live event stream starts now; older events are fetched by the server over REST (history?since=).
    event_seq_ = log_ ? log_->last_seq() : 0;
    meta_revision_ = 0xFFFFFFFF;
    if (auto s = engine_.snapshot()) {
        boot_id_ = s->boot.boot_id;
        publish_meta(*s, now_ms);
    }
    // Birth only after subscriptions; the device is fully operational at this point.
    pub(base_ + "/availability", online(), true, 1);
    discovery_revision_ = 0xFFFFFFFF;
    drop_queued_entities();
    published_version_ = 0;
    published_ms_ = 0;
    last_zone_state_.clear();
    resend_sensors();
    refreshed_ms_ = now_ms;
    resend_pending_ = false;
}

void MqttBridge::on_disconnected() {
    std::lock_guard<std::mutex> lk(mu_);
    connected_ = false;
    stats_.connected = false;
}

void MqttBridge::on_publish_lost() {
    std::lock_guard<std::mutex> lk(mu_);
    ++stats_.publish_lost;
    resend_pending_ = true;
}

void MqttBridge::on_message(const std::string& topic, const std::string& payload, bool retain, bool dup,
                            uint64_t now_ms) {
    std::unique_lock<std::mutex> lk(mu_);
    ++stats_.rx;
    if (cfg_.discovery && topic == cfg_.discovery_prefix + "/status") {
        // Home Assistant birth message: republish discovery and state.
        if (payload == "online") {
            discovery_revision_ = 0xFFFFFFFF;
            published_version_ = 0;
            last_zone_state_.clear();
            resend_sensors();
        }
        return;
    }
    const std::string node = sensor_node(), tail = "/config";
    if (cfg_.discovery && (sensors_ || flow_) && topic.compare(0, node.size(), node) == 0) {
        uint16_t id = 0;
        for (const char* e : kFlowEntities) {
            if (topic != node + e + tail) continue;
            const auto s = engine_.snapshot();
            if (!flow_ || payload.empty() || !s || !s->config || s->config->flow.enabled) return;
            discovery_queue_.emplace_back(flow_topic(), std::string());
            discovery_queue_.emplace_back(topic, std::string());
            return;
        }
        if (!sensors_) return;
        if (payload.empty() || topic.size() <= node.size() + tail.size() ||
            topic.compare(topic.size() - tail.size(), tail.size(), tail) != 0 ||
            !parse_id(topic.substr(node.size(), topic.size() - node.size() - tail.size()), id))
            return;
        const auto s = engine_.snapshot();
        if (!s || !s->config) return;
        const auto& list = s->config->sensors;
        if (std::none_of(list.begin(), list.end(), [id](const SensorCfg& x) { return x.id == id; })) remove_sensor(id);
        return;
    }
    if (cfg_.discovery) {
        for (const char* component : {"binary_sensor", "select"}) {
            const std::string own = own_node(component);
            if (topic.compare(0, own.size(), own) != 0) continue;
            if (!payload.empty()) check_own_entity(topic);
            return;
        }
    }
    std::string prefix = base_ + "/cmd/";
    if (topic.compare(0, prefix.size(), prefix) != 0) return;
    if (retain) {
        // Never act on retained commands (they would replay on every reconnect).
        ++stats_.rejected_retained;
        return;
    }
    if (payload.empty() || payload.size() > 256) {
        // Empty payloads are how retained messages get cleared; they must never trigger an action.
        ++stats_.rejected_invalid;
        return;
    }
    handle_command(topic.substr(prefix.size()), payload, dup, now_ms, lk);
}

bool MqttBridge::take_token(uint64_t now_ms) {
    if (tokens_ms_ == 0 || now_ms < tokens_ms_) tokens_ms_ = now_ms;
    uint64_t add = (now_ms - tokens_ms_) * kRatePerS;  // milli-tokens
    tokens_ms_ = now_ms;
    tokens_milli_ = static_cast<uint32_t>(std::min<uint64_t>(kRateBurst * 1000ull, tokens_milli_ + add));
    if (tokens_milli_ < 1000) return false;
    tokens_milli_ -= 1000;
    return true;
}

void MqttBridge::handle_command(const std::string& sub, const std::string& payload, bool dup, uint64_t now_ms,
                                std::unique_lock<std::mutex>& lk) {
    std::string result_topic = base_ + "/cmd_result";
    auto reply = [&](const char* code, const std::string& request_id) {
        Json o = Json::object();
        jadd_str(o.get(), "command", sub);
        jadd_str(o.get(), "result", code);
        if (!request_id.empty()) jadd_str(o.get(), "request_id", request_id);
        jadd_int(o.get(), "proto", kLinkProto);
        jadd_str(o.get(), "boot_id", boot_id_);
        WallTime wt = engine_.clock().wall();
        jadd_int(o.get(), "ts", wt.valid ? wt.utc : 0);
        pub(result_topic, o.dump(), false);
    };

    if (sub == "stop") {
        // STOP is always honoured (safe direction), even inside the quiet window or as a duplicate.
        uint32_t gen = engine_.bus().request_stop(Origin::Mqtt, engine_.clock().mono_ms());
        ++stats_.commands;
        // The request id is only echoed for correlation (best effort, after the stop was requested).
        std::string rid;
        if (payload[0] == '{') {
            Json sj = Json::parse(payload);
            const cJSON* v = sj ? cJSON_GetObjectItemCaseSensitive(sj.get(), "request_id") : nullptr;
            // Same rule as REST (audit A-10); an invalid id is not echoed, the STOP itself is never refused.
            if (cJSON_IsString(v) && valid_request_id(v->valuestring)) rid = v->valuestring;
        }
        lk.unlock();  // never hold the bridge lock while waiting for the engine
        bool done = engine_.bus().wait_stop_done(gen, 2000);
        lk.lock();
        reply(done ? "ok" : "timeout", rid);
        return;
    }
    if (!take_token(now_ms)) {
        // Flood protection (event log / flash wear): dropped silently, counted in diagnostics.
        ++stats_.rejected_rate;
        return;
    }

    // Optional JSON payload: {"request_id": "...", "duration_s": N, "ts": unix}
    std::string request_id;
    std::string mode_arg;  // "mode" field of a JSON payload (protocol 1)
    int64_t duration = 0, ts = 0;
    bool has_ts = false;
    Json j;
    if (!payload.empty() && payload[0] == '{') {
        j = Json::parse(payload);
        if (!j || !cJSON_IsObject(j.get())) {
            ++stats_.rejected_invalid;
            reply("bad_json", "");
            return;
        }
        Errors errs;
        if (cJSON_GetObjectItemCaseSensitive(j.get(), "request_id")) {
            if (!jget_str(j.get(), "request_id", 40, request_id, errs, "", true) || !valid_request_id(request_id)) {
                ++stats_.rejected_invalid;
                reply("bad_request_id", "");
                return;
            }
        }
        if (cJSON_GetObjectItemCaseSensitive(j.get(), "duration_s") &&
            !jget_int(j.get(), "duration_s", 1, kHardZoneMaxS, duration, errs, "", true)) {
            ++stats_.rejected_invalid;
            reply("invalid_duration", request_id);
            return;
        }
        if (cJSON_GetObjectItemCaseSensitive(j.get(), "ts")) {
            if (!jget_int(j.get(), "ts", 0, INT64_C(4102444800), ts, errs, "", true)) {
                ++stats_.rejected_invalid;
                reply("bad_ts", request_id);
                return;
            }
            has_ts = true;
        }
        if (cJSON_GetObjectItemCaseSensitive(j.get(), "mode") &&
            (!jget_str(j.get(), "mode", 16, mode_arg, errs, "", true) || mode_arg.empty())) {
            ++stats_.rejected_invalid;
            reply("invalid_mode", request_id);
            return;
        }
    } else if (!payload.empty() && payload[0] >= '0' && payload[0] <= '9') {
        // Plain integer seconds (HA number entity): digits only, 1..kHardZoneMaxS; no wrap, no decimals.
        int64_t v = 0;
        bool ok = payload.size() <= 6;
        for (char ch : payload) {
            if (ch < '0' || ch > '9') ok = false;
            else v = v * 10 + (ch - '0');
        }
        if (!ok || v < 1 || v > static_cast<int64_t>(kHardZoneMaxS)) {
            ++stats_.rejected_invalid;
            reply("bad_payload", "");
            return;
        }
        duration = v;
    } else {
        // Button payloads ("PRESS", "ON", ...): short printable ASCII only.
        bool ok = payload.size() <= 16;
        for (char ch : payload) ok = ok && ch >= 0x20 && ch < 0x7F;
        if (!ok) {
            ++stats_.rejected_invalid;
            reply("bad_payload", "");
            return;
        }
    }

    std::string seg[3];
    size_t n = 0, pos = 0;
    while (n < 3 && pos <= sub.size()) {
        size_t sl = sub.find('/', pos);
        if (sl == std::string::npos) sl = sub.size();
        seg[n++] = sub.substr(pos, sl - pos);
        pos = sl + 1;
    }
    if (pos <= sub.size()) n = 0;  // too many segments

    bool is_start = n == 3 && seg[2] == "start";
    bool is_mode = n == 1 && seg[0] == "mode";
    const std::string mode_str = j ? mode_arg : payload;  // JSON {"mode":...} or the plain-text payload
    bool is_disarm = is_mode && mode_str == "disarmed";
    if (is_start || (is_mode && !is_disarm)) {
        if (now_ms - subscribed_ms_ < kSubscribeQuietMs) {
            ++stats_.rejected_window;
            reply("rejected_reconnect_window", request_id);
            return;
        }
        if (dup) {
            ++stats_.rejected_dup;
            reply("rejected_duplicate", request_id);
            return;
        }
        if (has_ts) {
            WallTime wt = engine_.clock().wall();
            if (!wt.valid || wt.utc - ts > kMaxCommandAgeS || ts - wt.utc > kMaxCommandAgeS) {
                ++stats_.rejected_stale;
                reply("stale", request_id);
                return;
            }
        }
    }

    Command c;
    c.origin = Origin::Mqtt;
    c.request_id = request_id;
    if (is_mode) {
        if (!parse_mode(mode_str, c.mode)) {
            ++stats_.rejected_invalid;
            reply("invalid_mode", request_id);
            return;
        }
        c.type = CmdType::SetMode;
    } else if (n == 2 && seg[0] == "alarms" && seg[1] == "ack_all") {
        c.type = CmdType::AckAllAlarms;
    } else if (n == 3 && (seg[0] == "zone" || seg[0] == "program") && parse_id(seg[1], c.id)) {
        bool zone = seg[0] == "zone";
        if (seg[2] == "start") {
            c.type = zone ? CmdType::StartZone : CmdType::StartProgram;
            c.duration_s = zone ? static_cast<uint32_t>(duration) : 0;
        } else if (seg[2] == "stop") {
            c.type = zone ? CmdType::StopZone : CmdType::StopProgram;
        } else if (zone && seg[2] == "duration") {
            if (duration < 1 || duration > static_cast<int64_t>(kHardZoneMaxS)) {
                ++stats_.rejected_invalid;
                reply("invalid_duration", request_id);
                return;
            }
            c.type = CmdType::SetManualDuration;
            c.duration_s = static_cast<uint32_t>(duration);
        } else {
            ++stats_.rejected_invalid;
            reply("unknown_command", request_id);
            return;
        }
    } else {
        ++stats_.rejected_invalid;
        reply("unknown_command", request_id);
        return;
    }
    ++stats_.commands;
    lk.unlock();
    CommandResult r = engine_.bus().call(c, 3000);
    lk.lock();
    reply(r.err == Err::Ok ? (r.duplicate ? "duplicate" : "ok") : to_string(r.err), request_id);
}

std::string MqttBridge::disc_topic(const char* component, const std::string& object) const {
    return cfg_.discovery_prefix + "/" + component + "/" + info_.device_id + "/" + object + "/config";
}

void MqttBridge::add_device(cJSON* o) const {
    cJSON* d = cJSON_AddObjectToObject(o, "device");
    cJSON* ids = cJSON_AddArrayToObject(d, "identifiers");
    cJSON_AddItemToArray(ids, cJSON_CreateString(info_.device_id.c_str()));
    jadd_str(d, "name", info_.simulated ? "GardenControl SIMULATOR" : "GardenControl");
    jadd_str(d, "manufacturer", "GardenControl (DIY)");
    jadd_str(d, "model", info_.simulated ? "Simulator" : "Waveshare ESP32-S3-ETH-8DI-8RO");
    jadd_str(d, "sw_version", info_.fw_version);
    jadd_str(o, "availability_topic", base_ + "/availability");
}

// "<own node>zone7_running/config" -> zone, 7
static bool parse_item(const std::string& topic, const std::string& node, bool& zone, uint16_t& id) {
    static const std::string kTail = "_running/config";
    if (topic.size() <= node.size() + kTail.size() || topic.compare(0, node.size(), node) != 0 ||
        topic.compare(topic.size() - kTail.size(), kTail.size(), kTail) != 0)
        return false;
    const std::string item = topic.substr(node.size(), topic.size() - node.size() - kTail.size());
    for (const char* kind : {"zone", "program"}) {
        const size_t n = std::strlen(kind);
        if (item.compare(0, n, kind) != 0 || !parse_id(item.substr(n), id)) continue;
        zone = kind[0] == 'z';
        return true;
    }
    return false;
}

// A retained entity of this controller on the broker: cleared unless the configuration still has what it stands for.
void MqttBridge::check_own_entity(const std::string& topic) {
    const auto s = engine_.snapshot();
    if (!s || !s->config) return;
    const Config& c = *s->config;
    bool zone = false;
    uint16_t id = 0;
    if (parse_item(topic, own_node("binary_sensor"), zone, id)) {
        if (zone ? !c.zone(id) : !c.program(id)) remove_item(zone, id);
        return;
    }
    const bool rain = std::any_of(c.inputs.begin(), c.inputs.end(), [](const InputCfg& i) {
        return i.enabled && i.function == InputFunction::Rain;
    });
    if ((topic == disc_topic("binary_sensor", "rain") && !rain) ||
        (topic == disc_topic("select", "mode_select") && !cfg_.allow_arm))
        discovery_queue_.emplace_back(topic, std::string());
}

// Everything publish_discovery() announces for one zone or program, and its retained state.
void MqttBridge::remove_item(bool zone, uint16_t id) {
    const std::string pre = (zone ? "zone" : "program") + std::to_string(id) + "_";
    std::set<std::string> topics = {disc_topic("binary_sensor", pre + "running"), disc_topic("button", pre + "start"),
                                    disc_topic("button", pre + "stop"),
                                    disc_topic("sensor", pre + (zone ? "remaining" : "next_run"))};
    if (zone) topics.insert(disc_topic("number", pre + "duration"));
    remove_item_state(zone, id);
    remove_discovery(topics);
}

void MqttBridge::remove_item_state(bool zone, uint16_t id) {
    const std::string t = base_ + (zone ? "/zone/" : "/program/") + std::to_string(id) + "/state";
    last_zone_state_.erase(t);
    discovery_queue_.emplace_back(t, std::string());
}

void MqttBridge::publish_discovery(const Config& c) {
    const Names& N = c.language == "en" ? kEn : kPl;
    std::set<std::string> topics;
    auto emit = [&](const char* component, const std::string& object, const std::string& name, Json& o) {
        jadd_str(o.get(), "name", name);
        jadd_str(o.get(), "unique_id", info_.device_id + "_" + object);
        jadd_str(o.get(), "object_id", info_.device_id + "_" + object);
        add_device(o.get());
        std::string t = disc_topic(component, object);
        topics.insert(t);
        discovery_queue_.emplace_back(t, o.dump());
    };
    auto sensor = [&](const std::string& object, const std::string& name, const std::string& state_topic,
                      const char* tmpl, const char* unit, const char* dev_class, bool diagnostic) {
        Json o = Json::object();
        jadd_str(o.get(), "state_topic", state_topic);
        jadd_str(o.get(), "value_template", tmpl);
        if (unit) jadd_str(o.get(), "unit_of_measurement", unit);
        if (dev_class) jadd_str(o.get(), "device_class", dev_class);
        if (diagnostic) jadd_str(o.get(), "entity_category", "diagnostic");
        emit("sensor", object, name, o);
    };
    auto binary = [&](const std::string& object, const std::string& name, const std::string& state_topic,
                      const char* tmpl, const char* dev_class) {
        Json o = Json::object();
        jadd_str(o.get(), "state_topic", state_topic);
        jadd_str(o.get(), "value_template", tmpl);
        if (dev_class) jadd_str(o.get(), "device_class", dev_class);
        emit("binary_sensor", object, name, o);
    };
    auto button = [&](const std::string& object, const std::string& name, const std::string& cmd) {
        Json o = Json::object();
        jadd_str(o.get(), "command_topic", base_ + "/cmd/" + cmd);
        jadd_str(o.get(), "payload_press", "PRESS");
        jadd_int(o.get(), "qos", 1);
        jadd_bool(o.get(), "retain", false);
        emit("button", object, name, o);
    };
    const std::string st = base_ + "/state";
    sensor("mode", N.mode, st, "{{ value_json.mode }}", nullptr, nullptr, false);
    sensor("phase", N.phase, st, "{{ value_json.phase }}", nullptr, nullptr, false);
    sensor("active_zone", N.zone, st, "{{ value_json.zone_name }}", nullptr, nullptr, false);
    sensor("remaining", N.remaining, st, "{{ value_json.remaining_s }}", "s", "duration", false);
    binary("problem", N.problem, st, "{{ 'ON' if value_json.alarm else 'OFF' }}", "problem");
    sensor("alarm_count", N.alarms, st, "{{ value_json.alarms }}", nullptr, nullptr, true);
    sensor("next_run", N.next_run, st, "{{ value_json.next_run if value_json.next_run else 'None' }}", nullptr,
           "timestamp", false);
    sensor("uptime", N.uptime, st, "{{ value_json.uptime_s }}", "s", "duration", true);
    bool rain = false;
    for (const InputCfg& i : c.inputs) rain = rain || (i.enabled && i.function == InputFunction::Rain);
    if (rain) binary("rain", N.rain, st, "{{ 'ON' if value_json.rain else 'OFF' }}", "moisture");
    button("stop_all", N.stop_all, "stop");
    {
        Json o = Json::object();
        jadd_str(o.get(), "command_topic", base_ + "/cmd/mode");
        jadd_str(o.get(), "payload_press", "disarmed");
        jadd_int(o.get(), "qos", 1);
        jadd_bool(o.get(), "retain", false);
        emit("button", "disarm", N.disarm, o);
    }
    button("ack_alarms", N.ack, "alarms/ack_all");
    if (cfg_.allow_arm) {
        Json o = Json::object();
        jadd_str(o.get(), "command_topic", base_ + "/cmd/mode");
        jadd_str(o.get(), "state_topic", st);
        jadd_str(o.get(), "value_template", "{{ value_json.mode }}");
        cJSON* opts = cJSON_AddArrayToObject(o.get(), "options");
        for (const char* m : {"disarmed", "manual", "auto"}) cJSON_AddItemToArray(opts, cJSON_CreateString(m));
        jadd_int(o.get(), "qos", 1);
        jadd_bool(o.get(), "retain", false);
        emit("select", "mode_select", N.mode_select, o);
    }
    for (const Zone& z : c.zones) {
        std::string id = std::to_string(z.id);
        std::string zt = base_ + "/zone/" + id + "/state";
        std::string pre = "zone" + id + "_";
        // UNKNOWN output state must never be shown as OFF (docs/SAFETY.md): None -> "unknown" in HA.
        binary(pre + "running", z.name + " " + N.running, zt,
               "{{ None if value_json.output_state == 'unknown' else ('ON' if value_json.active else 'OFF') }}",
               "running");
        sensor(pre + "remaining", z.name + " " + N.remaining, zt, "{{ value_json.remaining_s }}", "s", "duration",
               false);
        button(pre + "start", z.name + " " + N.start, "zone/" + id + "/start");
        button(pre + "stop", z.name + " " + N.stop, "zone/" + id + "/stop");
        Json o = Json::object();
        jadd_str(o.get(), "command_topic", base_ + "/cmd/zone/" + id + "/duration");
        jadd_str(o.get(), "state_topic", zt);
        jadd_str(o.get(), "value_template", "{{ value_json.manual_duration_s }}");
        jadd_int(o.get(), "min", 1);
        jadd_int(o.get(), "max", z.max_s);
        jadd_int(o.get(), "step", 1);
        jadd_str(o.get(), "unit_of_measurement", "s");
        jadd_str(o.get(), "mode", "box");
        jadd_int(o.get(), "qos", 1);
        jadd_bool(o.get(), "retain", false);
        emit("number", pre + "duration", z.name + " " + N.duration, o);
    }
    for (const Program& p : c.programs) {
        std::string id = std::to_string(p.id);
        std::string pt = base_ + "/program/" + id + "/state";
        std::string pre = "program" + id + "_";
        binary(pre + "running", p.name + " " + N.running, pt, "{{ 'ON' if value_json.running else 'OFF' }}",
               "running");
        sensor(pre + "next_run", p.name + " " + N.next_run, pt,
               "{{ value_json.next_run if value_json.next_run else 'None' }}", nullptr, "timestamp", false);
        button(pre + "start", p.name + " " + N.start, "program/" + id + "/start");
        button(pre + "stop", p.name + " " + N.stop, "program/" + id + "/stop");
    }
    // Every configured sensor, also a disabled one: switching it off makes the entity unavailable, only removing the
    // sensor removes the entity. The ids do not depend on the name, so renaming keeps the entity and its history.
    if (sensors_) {
        for (const SensorCfg& x : c.sensors) {
            const SensorProfile& prof = sensor_profile(x.type);
            const std::string topic = sensor_topic(x.id), uid = info_.device_id + "_sensor" + std::to_string(x.id);
            Json o = Json::object();
            jadd_str(o.get(), "name", x.name);
            jadd_str(o.get(), "unique_id", uid);
            jadd_str(o.get(), "object_id", uid);
            jadd_str(o.get(), "state_topic", topic);
            jadd_str(o.get(), "value_template", "{{ value_json.value }}");
            if (prof.ha_class) jadd_str(o.get(), "device_class", prof.ha_class);
            const char* unit = prof.ha_unit ? prof.ha_unit : x.type == SensorType::GenericLinear ? x.unit_text() : nullptr;
            if (unit) jadd_str(o.get(), "unit_of_measurement", unit);
            jadd_str(o.get(), "state_class", "measurement");
            jadd_int(o.get(), "suggested_display_precision", x.decimals);
            jadd_str(o.get(), "json_attributes_topic", topic);
            jadd_str(o.get(), "json_attributes_template",
                     "{{ {'state': value_json.state, 'quality': value_json.quality, 'alarm': value_json.alarm} | tojson }}");
            add_device(o.get());
            cJSON_DeleteItemFromObjectCaseSensitive(o.get(), "availability_topic");  // HA takes one form or the other
            cJSON* av = cJSON_AddArrayToObject(o.get(), "availability");
            cJSON* dev = cJSON_CreateObject();
            jadd_str(dev, "topic", base_ + "/availability");
            cJSON_AddItemToArray(av, dev);
            cJSON* own = cJSON_CreateObject();
            jadd_str(own, "topic", topic);
            jadd_str(own, "value_template", "{{ 'offline' if value_json.value is none else 'online' }}");
            cJSON_AddItemToArray(av, own);
            jadd_str(o.get(), "availability_mode", "all");
            const std::string t = sensor_node() + std::to_string(x.id) + "/config";
            topics.insert(t);
            discovery_queue_.emplace_back(t, o.dump());
        }
    }
    discover_flow(c, topics);
    // Remove entities that disappeared since the last publication in this session.
    std::set<std::string> gone;
    for (const std::string& t : discovery_topics_) {
        if (!topics.count(t)) gone.insert(t);
    }
    for (const std::string& t : gone) {
        bool zone = false;
        uint16_t id = 0;
        if (parse_item(t, own_node("binary_sensor"), zone, id)) remove_item_state(zone, id);
    }
    remove_discovery(gone);
    discovery_topics_ = topics;
}

void MqttBridge::discover_flow(const Config& c, std::set<std::string>& topics) {
    if (!flow_ || !c.flow.enabled) return;
    const Names& N = c.language == "en" ? kEn : kPl;
    for (const char* e : kFlowEntities) {
        const bool rate = e == kFlowEntities[0];
        const std::string uid = info_.device_id + "_" + e;
        Json o = Json::object();
        jadd_str(o.get(), "name", rate ? N.flow_rate : N.flow_total);
        jadd_str(o.get(), "unique_id", uid);
        jadd_str(o.get(), "object_id", uid);
        jadd_str(o.get(), "state_topic", flow_topic());
        jadd_str(o.get(), "value_template", rate ? "{{ value_json.lpm }}" : "{{ value_json.total_l }}");
        jadd_str(o.get(), "device_class", rate ? "volume_flow_rate" : "water");
        jadd_str(o.get(), "unit_of_measurement", rate ? "L/min" : "L");
        jadd_str(o.get(), "state_class", rate ? "measurement" : "total_increasing");
        jadd_int(o.get(), "suggested_display_precision", 1);
        add_device(o.get());
        if (rate) {  // no measurement is unavailable, never zero
            cJSON_DeleteItemFromObjectCaseSensitive(o.get(), "availability_topic");
            cJSON* av = cJSON_AddArrayToObject(o.get(), "availability");
            cJSON* dev = cJSON_CreateObject();
            jadd_str(dev, "topic", base_ + "/availability");
            cJSON_AddItemToArray(av, dev);
            cJSON* own = cJSON_CreateObject();
            jadd_str(own, "topic", flow_topic());
            jadd_str(own, "value_template", "{{ 'offline' if value_json.lpm is none else 'online' }}");
            cJSON_AddItemToArray(av, own);
            jadd_str(o.get(), "availability_mode", "all");
        }
        const std::string t = sensor_node() + e + "/config";
        topics.insert(t);
        discovery_queue_.emplace_back(t, o.dump());
    }
}

void MqttBridge::remove_discovery(const std::set<std::string>& topics) {
    // The binary_sensor goes last, after the state too: it is what a later connection finds the leftovers by, see
    // check_own_entity(). Messages that follow it could be lost with the connection and nobody would ask for them again.
    const std::string marker = own_node("binary_sensor");
    for (const bool last : {false, true})
        for (const std::string& t : topics)
            if ((t.compare(0, marker.size(), marker) == 0) == last) discovery_queue_.emplace_back(t, std::string());
}

// New entity configurations replace the queued ones; queued removals stay, nobody would ask for them again.
void MqttBridge::drop_queued_entities() {
    discovery_queue_.erase(std::remove_if(discovery_queue_.begin(), discovery_queue_.end(),
                                          [](const std::pair<std::string, std::string>& m) { return !m.second.empty(); }),
                           discovery_queue_.end());
}

void MqttBridge::resend_sensors() {
    for (auto& x : sensors_sent_) x.second.key.clear();
    flow_sent_.key.clear();
}

void MqttBridge::remove_sensor(uint32_t id) {
    discovery_queue_.emplace_back(sensor_topic(id), std::string());
    discovery_queue_.emplace_back(sensor_node() + std::to_string(id) + "/config", std::string());
}

bool MqttBridge::discovery_pending() const {
    std::lock_guard<std::mutex> lk(mu_);
    return !discovery_queue_.empty();
}

static std::string iso_or_empty(int64_t utc) { return utc ? format_utc_iso(utc) : std::string(); }

void MqttBridge::publish_state(const StatusSnapshot& s, uint64_t now_ms) {
    const Config* c = s.config.get();
    Json o = Json::object();
    jadd_str(o.get(), "mode", to_string(s.mode));
    jadd_str(o.get(), "phase", to_string(s.phase));
    jadd_bool(o.get(), "armed", is_armed(s.mode));
    const Zone* z = (s.has_current && c) ? c->zone(s.current.zone_id) : nullptr;
    jadd_int(o.get(), "zone_id", s.has_current ? s.current.zone_id : 0);
    jadd_str(o.get(), "zone_name", z ? z->name : std::string());
    jadd_int(o.get(), "program_id", s.has_current ? s.current.program_id : 0);
    jadd_int(o.get(), "remaining_s", remaining_s(s, now_ms));
    bool alarm = false;
    for (const Alarm& a : s.alarms) alarm = alarm || a.active || !a.acked;
    jadd_bool(o.get(), "alarm", alarm);
    jadd_int(o.get(), "alarms", static_cast<int64_t>(s.alarms.size()));
    jadd_bool(o.get(), "rain", s.rain_active);
    int64_t next = 0;
    for (const auto& n : s.next_runs) {
        if (n.second && (!next || n.second < next)) next = n.second;
    }
    std::string next_iso = iso_or_empty(next);
    if (next_iso.empty()) jadd_null(o.get(), "next_run");
    else jadd_str(o.get(), "next_run", next_iso);
    jadd_int(o.get(), "uptime_s", static_cast<int64_t>(now_ms / 1000));
    jadd_bool(o.get(), "time_valid", s.wall.valid);
    jadd_bool(o.get(), "simulated", info_.simulated);
    jadd_int(o.get(), "revision", c ? c->revision : 0);
    pub(base_ + "/state", o.dump(), true);

    if (!c) return;
    for (const Zone& zz : c->zones) {
        Json x = Json::object();
        bool active = s.has_current && s.current.zone_id == zz.id && s.phase == Phase::Watering;
        jadd_bool(x.get(), "active", active);
        const char* os = "off";
        for (const auto& out : s.outputs)
            if (out.ref == zz.output) os = to_string(out.state);
        jadd_str(x.get(), "output_state", os);
        jadd_int(x.get(), "remaining_s", active ? remaining_s(s, now_ms) : 0);
        auto md = s.manual_duration_s.find(zz.id);
        jadd_int(x.get(), "manual_duration_s", md != s.manual_duration_s.end() ? md->second : zz.default_s);
        std::string t = base_ + "/zone/" + std::to_string(zz.id) + "/state";
        std::string body = x.dump();
        auto it = last_zone_state_.find(t);
        if (it == last_zone_state_.end() || it->second != body) {
            if (pub(t, body, true)) last_zone_state_[t] = body;
        }
    }
    for (const Program& p : c->programs) {
        Json x = Json::object();
        jadd_bool(x.get(), "running", program_in_progress(s, p.id));  // also while it soaks (ADR-042)
        int64_t pn = 0;
        for (const auto& n : s.next_runs) {
            if (n.first == p.id) pn = n.second;
        }
        std::string iso = iso_or_empty(pn);
        if (iso.empty()) jadd_null(x.get(), "next_run");
        else jadd_str(x.get(), "next_run", iso);
        std::string t = base_ + "/program/" + std::to_string(p.id) + "/state";
        std::string body = x.dump();
        auto it = last_zone_state_.find(t);
        if (it == last_zone_state_.end() || it->second != body) {
            if (pub(t, body, true)) last_zone_state_[t] = body;
        }
    }
}

void MqttBridge::publish_meta(const StatusSnapshot& s, uint64_t now_ms) {
    Json o = Json::object();
    add_link_info(o.get());
    jadd_str(o.get(), "device_id", info_.device_id);
    jadd_str(o.get(), "fw_version", info_.fw_version);
    jadd_str(o.get(), "build", info_.build);
    jadd_str(o.get(), "board", info_.board);
    jadd_bool(o.get(), "simulated", info_.simulated);
    jadd_str(o.get(), "hw_status", info_.hw_status);
    if (!info_.hil_report.empty()) jadd_str(o.get(), "hil_report", info_.hil_report);
    jadd_str(o.get(), "boot_id", s.boot.boot_id);
    jadd_int(o.get(), "config_revision", s.config ? s.config->revision : 0);
    jadd_int(o.get(), "history_last_seq", log_ ? log_->last_seq() : 0);
    jadd_bool(o.get(), "time_valid", s.wall.valid);
    jadd_int(o.get(), "uptime_s", static_cast<int64_t>(now_ms / 1000));
    jadd_str(o.get(), "api", "v1");
    if (!pub(base_ + "/meta", o.dump(), true, 1)) return;
    meta_revision_ = s.config ? s.config->revision : 0;
    meta_boot_id_ = s.boot.boot_id;
    meta_time_valid_ = s.wall.valid;
    meta_ms_ = now_ms;
}

void MqttBridge::publish_events() {
    if (!log_) return;
    std::vector<Event> evs = log_->since(event_seq_, kEventsPerPoll);
    if (!evs.empty() && event_seq_ != 0 && evs.front().seq > event_seq_ + 1) ++stats_.event_gaps;
    for (const Event& e : evs) {
        Json o = event_json(e);
        jadd_str(o.get(), "boot_id", boot_id_);
        if (!pub(base_ + "/event", o.dump(), false, 1)) break;  // outbox full: retried on the next poll
        event_seq_ = e.seq;
        ++stats_.events_published;
    }
}

void MqttBridge::publish_sensors(uint64_t now_ms) {
    if (!sensors_) return;
    const std::vector<SensorView> views = sensors_->read();
    size_t sent = 0;
    for (const SensorView& v : views) {
        const SensorReading& r = v.reading;
        SensorSent& last = sensors_sent_[v.cfg.id];
        const std::string key = std::string(to_string(v.cfg.type)) + " " + v.cfg.unit_text() + " " + to_string(r.state) + " " +
                                to_string(r.alarm);
        if (sent >= kSensorsPerPoll || (last.key == key && now_ms - last.ms < kSensorPeriodMs)) continue;
        Json o = Json::object();
        jadd_str(o.get(), "type", to_string(v.cfg.type));
        jadd_str(o.get(), "state", to_string(r.state));
        jadd_str(o.get(), "quality", to_string(quality(r.state)));
        // No measurement is null, never zero or the last good value.
        if (r.has_value) jadd_num(o.get(), "value", counts_to_units(v.cfg.type, r.value));
        else jadd_null(o.get(), "value");
        jadd_str(o.get(), "unit", v.cfg.unit_text());
        if (r.has_current && quality(r.state) != SensorQuality::None) jadd_int(o.get(), "current_ua", r.current_ua);
        else jadd_null(o.get(), "current_ua");
        jadd_str(o.get(), "alarm", to_string(r.alarm));
        const std::string body = o.dump();
        if (last.key == key && last.body == body && now_ms - last.ms < kStateRefreshMs) continue;
        if (!pub(sensor_topic(v.cfg.id), body, true)) return;  // queue full: the next poll tries again
        last = {key, body, now_ms};
        ++sent;
    }
    // The state topics of removed sensors (their entities: publish_discovery).
    for (auto it = sensors_sent_.begin(); it != sensors_sent_.end();) {
        const uint32_t id = it->first;
        if (std::any_of(views.begin(), views.end(), [id](const SensorView& v) { return v.cfg.id == id; })) ++it;
        else if (it->second.body.empty() || pub(sensor_topic(id), std::string(), true, 1)) it = sensors_sent_.erase(it);
        else return;
    }
}

void MqttBridge::publish_flow(const Config* c, uint64_t now_ms) {
    if (!flow_ || !c) return;
    if (!c->flow.enabled) {  // the retained state goes with the entities
        if (!flow_sent_.body.empty() && pub(flow_topic(), std::string(), true, 1)) flow_sent_ = {};
        return;
    }
    const FlowStatus s = flow_->status();
    const std::string key = to_string(s.state);
    if (flow_sent_.key == key && now_ms - flow_sent_.ms < kSensorPeriodMs) return;
    Json o = Json::object();
    jadd_str(o.get(), "state", key);
    if (s.has_rate) {
        jadd_num(o.get(), "lpm", std::round(s.lpm * 100) / 100);
        jadd_num(o.get(), "hz", std::round(s.hz * 10) / 10);
    } else {
        jadd_null(o.get(), "lpm");
        jadd_null(o.get(), "hz");
    }
    jadd_num(o.get(), "total_l", std::round(s.total_l * 1000) / 1000);
    const std::string body = o.dump();
    if (flow_sent_.key == key && flow_sent_.body == body && now_ms - flow_sent_.ms < kStateRefreshMs) return;
    if (pub(flow_topic(), body, true)) flow_sent_ = {key, body, now_ms};
}

void MqttBridge::poll(uint64_t now_ms) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!connected_) return;
    auto s = engine_.snapshot();
    if (!s) return;
    boot_id_ = s->boot.boot_id;
    if (resend_pending_ && (resent_ms_ == 0 || now_ms - resent_ms_ >= kResendMinMs)) {
        // A message never left the outbox: whatever it was, the broker may keep an outdated retained value.
        resend_pending_ = false;
        resent_ms_ = now_ms;
        meta_revision_ = 0xFFFFFFFF;
        published_ms_ = 0;
        last_zone_state_.clear();
        resend_sensors();
        refreshed_ms_ = now_ms;
    }
    if (now_ms - refreshed_ms_ >= kStateRefreshMs) {
        // Zone and program states are published only when they change. Re-send them now and then, so a value
        // lost on the way (ADR-044) cannot stay on the broker for good (e.g. a program shown as running).
        last_zone_state_.clear();
        refreshed_ms_ = now_ms;
    }
    const uint32_t rev = s->config ? s->config->revision : 0;
    if (rev != meta_revision_ || s->boot.boot_id != meta_boot_id_ || s->wall.valid != meta_time_valid_ ||
        now_ms - meta_ms_ >= kMetaPeriodMs)
        publish_meta(*s, now_ms);
    publish_events();
    if (cfg_.discovery && s->config && discovery_revision_ != s->config->revision) {
        drop_queued_entities();
        publish_discovery(*s->config);
        discovery_revision_ = s->config->revision;
    }
    size_t n = 0;
    while (!discovery_queue_.empty() && n < kDiscoveryPerPoll) {
        if (!pub(discovery_queue_.front().first, discovery_queue_.front().second, true, 1)) break;
        discovery_queue_.erase(discovery_queue_.begin());
        ++n;
    }
    bool watering = s->has_current && s->phase == Phase::Watering;
    uint32_t period = watering ? kActiveStatePeriodMs : kIdleStatePeriodMs;
    bool changed = s->version != published_version_;
    if (published_ms_ == 0 || now_ms - published_ms_ >= period || (changed && now_ms - published_ms_ >= 250)) {
        publish_state(*s, now_ms);
        published_version_ = s->version;
        published_ms_ = now_ms;
    }
    publish_sensors(now_ms);
    publish_flow(s->config.get(), now_ms);
}

}  // namespace gc
