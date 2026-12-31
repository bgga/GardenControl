#include "gc/api.hpp"

#include "gc/crypto.hpp"
#include "gc/ota.hpp"
#include "gc/sensors.hpp"

#include <algorithm>

#include <cstdlib>
#include <cctype>
#include <cstring>

namespace gc {

static const char* kPrefix = "/api/v1/";

ApiRouter::ApiRouter(Engine& engine, EventLog& log, Auth& auth, const DeviceInfo& info, const Inventory& inv,
                     ApiHooks hooks)
    : engine_(engine), log_(log), auth_(auth), info_(info), inv_(inv), hooks_(std::move(hooks)) {}

std::string query_param(const std::string& query, const char* key) {
    size_t klen = std::strlen(key);
    size_t pos = 0;
    while (pos <= query.size()) {
        size_t amp = query.find('&', pos);
        if (amp == std::string::npos) amp = query.size();
        if (amp - pos > klen && query.compare(pos, klen, key) == 0 && query[pos + klen] == '=')
            return query.substr(pos + klen + 1, amp - pos - klen - 1);
        pos = amp + 1;
    }
    return std::string();
}

bool valid_request_id(const std::string& id) {
    if (id.empty() || id.size() > 40) return false;
    for (char c : id) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok) return false;
    }
    return true;
}

static bool parse_uint(const std::string& s, uint32_t max, uint32_t& out) {
    if (s.empty() || s.size() > 10) return false;
    uint64_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + static_cast<uint64_t>(c - '0');
    }
    if (v > max) return false;
    out = static_cast<uint32_t>(v);
    return true;
}

int ApiRouter::http_status(Err e) {
    switch (e) {
        case Err::Ok: return 200;
        case Err::BadRequest: return 400;
        case Err::InvalidDuration:
        case Err::InvalidConfig:
        case Err::InvalidMode:
        case Err::ProgramEmpty: return 422;
        case Err::Unauthorized: return 401;
        case Err::NotAllowed: return 403;
        case Err::NotFound: return 404;
        case Err::RateLimited: return 429;
        case Err::Timeout: return 503;
        case Err::HalError:
        case Err::StorageError:
        case Err::Internal: return 500;
        default: return 409;
    }
}

HttpResponse ApiRouter::json(int status, const Json& j) {
    HttpResponse r;
    r.status = status;
    r.body = j.dump();
    return r;
}

HttpResponse ApiRouter::error(int status, const char* code, const std::string& message) {
    Json o = Json::object();
    jadd_str(o.get(), "error", code);
    if (!message.empty()) jadd_str(o.get(), "message", message);
    HttpResponse r = json(status, o);
    if (status == 429) r.retry_after_s = 1;  // the bucket refills 5 commands per second; a login backoff sets its own
    return r;
}

HttpResponse ApiRouter::error(Err e) { return error(http_status(e), to_string(e)); }

static HttpResponse ok_json(Json j) { return ApiRouter::json(200, j); }

static HttpResponse ok_result(const CommandResult& cr) {
    Json o = Json::object();
    jadd_bool(o.get(), "ok", true);
    jadd_int(o.get(), "value", cr.value);
    jadd_bool(o.get(), "duplicate", cr.duplicate);
    return ApiRouter::json(200, o);
}

Principal ApiRouter::principal(const HttpRequest& r, uint64_t now) {
    static const char kBearer[] = "Bearer ";
    if (r.authorization.compare(0, sizeof kBearer - 1, kBearer) != 0) return Principal::None;
    return auth_.authenticate(r.authorization.substr(sizeof kBearer - 1), now);
}

bool ApiRouter::take_token(uint64_t now) {
    std::lock_guard<std::mutex> lk(rl_mu_);
    if (tokens_ms_ == 0 || now < tokens_ms_) tokens_ms_ = now;  // out-of-order timestamps (threads)
    tokens_ += static_cast<double>(now - tokens_ms_) * 0.005;  // 5 commands per second sustained
    if (tokens_ > 20) tokens_ = 20;
    tokens_ms_ = now;
    if (tokens_ < 1) return false;
    tokens_ -= 1;
    return true;
}

HttpResponse ApiRouter::command(Command c) {
    CommandResult cr = engine_.bus().call(c, kCallTimeoutMs);
    if (cr.err != Err::Ok) return error(cr.err);
    return ok_result(cr);
}

bool ApiRouter::precheck(const HttpRequest& r, HttpResponse& out) const {
    if (r.path.compare(0, std::strlen(kPrefix), kPrefix) != 0) { out = error(404, "not_found"); return false; }
    if (!r.host.empty() && !host_allowed(r.host)) { out = error(403, "forbidden_host"); return false; }
    if (!r.origin.empty()) {
        // Same-origin only: a foreign web page must not drive the API (login lockout, setup attempts).
        std::string o = r.origin;
        size_t s = o.find("://");
        if (s == std::string::npos || o.compare(s + 3, std::string::npos, r.host) != 0) {
            out = error(403, "forbidden_origin");
            return false;
        }
    }
    return true;
}

HttpResponse ApiRouter::handle(const HttpRequest& r) {
    uint64_t now = engine_.clock().mono_ms();
    HttpResponse out;
    if (r.body.size() > body_limit(r.method, r.path)) return error(413, "payload_too_large");
    if (!precheck(r, out)) return out;
    if (r.path == kOtaPath) {
        // Whole body already in memory (simulator, tests); the device streams it through ota_upload().
        size_t off = 0;
        return ota_upload(r, r.body.size(), [&](uint8_t* buf, size_t max) {
            size_t n = std::min(max, r.body.size() - off);
            if (n == 0) return -1;
            std::copy(r.body.begin() + static_cast<std::ptrdiff_t>(off), r.body.begin() + static_cast<std::ptrdiff_t>(off + n), buf);
            off += n;
            return static_cast<int>(n);
        });
    }
    if ((r.method == "POST" || r.method == "PUT") && !r.body.empty() &&
        r.content_type.compare(0, 16, "application/json") != 0)
        return error(415, "unsupported_media_type");  // forces a CORS preflight for cross-site requests
    return route(r, now);
}

size_t ApiRouter::body_limit(const std::string& method, const std::string& path) {
    if (method == "POST" && path == kOtaPath) return kMaxOtaBody;
    return (method == "PUT" && path == "/api/v1/config") ? kMaxBody : kMaxSmallBody;
}

// Firmware update: session only, preconditions enforced by the controller (maintenance lock), image kind found
// in the stream, optional SHA-256 from the client, image validation and slot switch by the platform writer.
HttpResponse ApiRouter::ota_upload(const HttpRequest& r, size_t content_len, const BodyReader& read) {
    uint64_t now = engine_.clock().mono_ms();
    HttpResponse out;
    if (!precheck(r, out)) return out;
    if (r.method != "POST") return error(405, "method_not_allowed");
    if (!hooks_.ota_writer || !hooks_.ota_max_size) return error(501, "not_implemented");
    // A password session, or an API token created with the firmware permission (GardenControl Server, ADR-034).
    bool may_update = false;
    static const char kBearer[] = "Bearer ";
    Principal who = r.authorization.compare(0, sizeof kBearer - 1, kBearer) == 0
                        ? auth_.authenticate(r.authorization.substr(sizeof kBearer - 1), now, &may_update)
                        : Principal::None;
    if (who == Principal::None) return error(401, "unauthorized");
    if (!may_update) return error(403, "session_required", "password session or a token with the firmware permission required");
    if (!take_token(now)) return error(429, "rate_limited");
    if (r.content_type.compare(0, 24, "application/octet-stream") != 0) return error(415, "unsupported_media_type");
    if (content_len == 0) return error(400, "bad_request", "empty image");
    if (content_len > hooks_.ota_max_size()) return error(413, "payload_too_large");
    uint8_t want[32] = {};
    const bool check_sha = !r.image_sha256.empty();
    if (check_sha && (r.image_sha256.size() != 64 || !from_hex(r.image_sha256, want, sizeof want)))
        return error(400, "bad_request", "X-Image-SHA256: 64 hex digits");

    Command lock;
    lock.type = CmdType::SetMaintenance;
    lock.origin = Origin::Web;
    lock.on = true;
    CommandResult lr = engine_.bus().call(lock, kCallTimeoutMs);
    if (lr.err != Err::Ok) return error(lr.err);

    auto event = [&](const char* code, const std::string& detail) {
        uint64_t t = engine_.clock().mono_ms();
        log_.add(Event{0, t, engine_.clock().wall().utc, EventType::Info, Origin::Web, 0, 0,
                       static_cast<uint32_t>(content_len), code, detail});
    };
    auto unlock = [&]() {
        Command c;
        c.type = CmdType::SetMaintenance;
        c.origin = Origin::Web;
        c.on = false;
        engine_.bus().call(c, kCallTimeoutMs);
    };
    std::unique_ptr<OtaWriter> w = hooks_.ota_writer();
    std::string err;
    auto fail = [&](int status, const char* code, const std::string& detail) {
        if (w) w->abort();
        event("ota_failed", std::string(code) + (detail.empty() ? "" : ": " + detail));
        unlock();
        return error(status, code, detail);
    };
    if (!w) return fail(500, "ota_unavailable", "");
    event("ota_started", who == Principal::ApiToken ? "api_token" : "session");
    if (!w->begin(content_len, err)) return fail(500, "ota_write_failed", err);

    ImageKindScanner scanner;
    Sha256 sha;
    uint8_t buf[4096];
    size_t got = 0;
    int idle = 0;
    const uint64_t deadline = engine_.clock().mono_ms() + kOtaTimeoutMs;
    uint64_t paused_at = engine_.clock().mono_ms();
    while (got < content_len) {
        const uint64_t t = engine_.clock().mono_ms();
        if (t > deadline) return fail(408, "ota_timeout", "");
        // Every flash erase and write stops both cores. Back to back they leave gaps so short that the periodic tasks
        // can use them up; the idle tasks then never run and the task watchdog resets the device (0.5.0-rc.3 with MQTT
        // connected, ADR-046). Regular pauses guarantee them time.
        if (t - paused_at >= kOtaMaxBurstMs) {
            w->pause(kOtaPauseMs);
            paused_at = engine_.clock().mono_ms();
        }
        int n = read(buf, std::min(sizeof buf, content_len - got));
        if (n == 0 && ++idle < 3) continue;
        if (n <= 0) return fail(400, "ota_incomplete", std::to_string(got) + "/" + std::to_string(content_len));
        idle = 0;
        scanner.feed(buf, static_cast<size_t>(n));
        sha.update(buf, static_cast<size_t>(n));
        if (!w->write(buf, static_cast<size_t>(n), err)) return fail(500, "ota_write_failed", err);
        got += static_cast<size_t>(n);
    }
    if (check_sha) {
        uint8_t have[32];
        sha.finish(have);
        if (!ct_equal(have, want, sizeof have)) return fail(422, "ota_sha256_mismatch", "");
    }
    ImageKind kind = scanner.kind();
    if (kind == ImageKind::Commissioning)
        return fail(422, "ota_wrong_image", "commissioning image: flash it over USB (docs/FIRST_FLASH.md)");
    if (kind != ImageKind::Controller) return fail(422, "ota_not_gardencontrol", to_string(kind));
    std::string version;
    if (!w->finish(version, err)) return fail(422, "ota_image_invalid", err);
    if (!w->activate(err)) return fail(500, "ota_write_failed", err);
    event("ota_applied", version);
    bool restarting = hooks_.ota_restart && hooks_.ota_restart();
    if (!restarting) unlock();  // simulator: nothing to boot into
    Json o = Json::object();
    jadd_bool(o.get(), "ok", true);
    jadd_str(o.get(), "version", version);
    jadd_int(o.get(), "bytes", static_cast<int64_t>(got));
    jadd_bool(o.get(), "restarting", restarting);
    return json(200, o);
}

bool ApiRouter::host_allowed(const std::string& host_hdr) {
    std::string h = host_hdr;
    if (!h.empty() && h[0] == '[') return h.find(']') != std::string::npos;  // IPv6 literal
    size_t colon = h.rfind(':');
    if (colon != std::string::npos) h = h.substr(0, colon);
    if (h.empty() || h.size() > 253) return false;
    for (char& ch : h) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (!h.empty() && h.back() == '.') h.pop_back();
    bool ipv4 = !h.empty() && h.find_first_not_of("0123456789.") == std::string::npos;
    if (ipv4 || h == "localhost" || h.find('.') == std::string::npos) return true;
    static const char* kSuffix[] = {".local", ".lan", ".home", ".home.arpa", ".internal", ".localdomain"};
    for (const char* s : kSuffix) {
        size_t n = std::strlen(s);
        if (h.size() > n && h.compare(h.size() - n, n, s) == 0) return true;
    }
    return false;
}

HttpResponse ApiRouter::auth_routes(const HttpRequest& r, const std::string& sub, uint64_t now) {
    if (r.method != "POST") return error(405, "method_not_allowed");
    Json body = Json::parse(r.body.empty() ? std::string("{}") : r.body);
    if (!body || !cJSON_IsObject(body.get())) return error(400, "bad_json");
    Errors errs;
    std::string token;
    if (sub == "setup") {
        std::string code, pw;
        if (!jget_str(body.get(), "code", 16, code, errs, "", true) ||
            !jget_str(body.get(), "password", Auth::kPwMax * 4, pw, errs, "", true))
            return error(400, "bad_request");
        Err e = auth_.setup(code, pw, now, token);
        if (e == Err::BadRequest) return error(422, "weak_password", "password must be 10-64 characters");
        if (e == Err::StaleCommand) return error(403, "setup_closed", "restart the device to get a new setup code");
        if (e != Err::Ok) return error(e);
        log_.add(Event{0, now, engine_.clock().wall().utc, EventType::Auth, Origin::Web, 0, 0, 0, "password_set", ""});
    } else if (sub == "login") {
        std::string pw;
        if (!jget_str(body.get(), "password", Auth::kPwMax * 4, pw, errs, "", true)) return error(400, "bad_request");
        uint32_t retry = 0;
        Err e = auth_.login(pw, now, token, retry);
        if (e != Err::Ok) {
            HttpResponse resp = error(e);
            resp.retry_after_s = retry;
            if (e == Err::Unauthorized) {
                log_.add(Event{0, now, engine_.clock().wall().utc, EventType::Auth, Origin::Web, 0, 0, 0,
                               "login_failed", ""});
            }
            return resp;
        }
    } else if (sub == "logout") {
        static const char kBearer[] = "Bearer ";
        if (r.authorization.compare(0, sizeof kBearer - 1, kBearer) == 0)
            auth_.logout(r.authorization.substr(sizeof kBearer - 1));
        Json o = Json::object();
        jadd_bool(o.get(), "ok", true);
        return ok_json(std::move(o));
    } else if (sub == "password") {
        Principal p = principal(r, now);
        if (p == Principal::None) return error(401, "unauthorized");
        if (p != Principal::Session) return error(403, "not_allowed", "admin session required");
        std::string cur, next;
        if (!jget_str(body.get(), "current", Auth::kPwMax * 4, cur, errs, "", true) ||
            !jget_str(body.get(), "new", Auth::kPwMax * 4, next, errs, "", true))
            return error(400, "bad_request");
        Err e = auth_.change_password(cur, next, now, token);
        if (e == Err::BadRequest) return error(422, "weak_password", "password must be 10-64 characters");
        if (e != Err::Ok) return error(e);
        log_.add(Event{0, now, engine_.clock().wall().utc, EventType::Auth, Origin::Web, 0, 0, 0, "password_changed", ""});
    } else {
        return error(404, "not_found");
    }
    Json o = Json::object();
    jadd_str(o.get(), "token", token);
    jadd_int(o.get(), "idle_timeout_s", static_cast<int64_t>(Auth::kIdleMs / 1000));
    return ok_json(std::move(o));
}

// API tokens for GardenControl Server (docs/PROTOCOL.md). Managing them needs an admin session.
HttpResponse ApiRouter::token_routes(const HttpRequest& r, const std::string* seg, size_t n, uint64_t now) {
    Principal p = principal(r, now);
    if (p == Principal::None) return error(401, "unauthorized");
    if (p != Principal::Session) return error(403, "not_allowed", "admin session required");
    if (n == 2 && r.method == "GET") {
        Json o = Json::object();
        Json arr = Json::array();
        for (const ApiTokenInfo& t : auth_.api_tokens()) {
            Json x = Json::object();
            jadd_int(x.get(), "id", t.id);
            jadd_str(x.get(), "name", t.name);
            jadd_int(x.get(), "created_utc", t.created_utc);
            jadd_bool(x.get(), "firmware", t.firmware);
            cJSON_AddItemToArray(arr.get(), x.release());
        }
        cJSON_AddItemToObject(o.get(), "tokens", arr.release());
        jadd_int(o.get(), "max", static_cast<int64_t>(Auth::kMaxApiTokens));
        return ok_json(std::move(o));
    }
    if (r.method != "POST") return error(405, "method_not_allowed");
    if (!take_token(now)) return error(429, "rate_limited");  // each change is a flash write
    Json body = Json::parse(r.body.empty() ? std::string("{}") : r.body);
    if (!body || !cJSON_IsObject(body.get())) return error(400, "bad_json");
    const int64_t utc = engine_.clock().wall().valid ? engine_.clock().wall().utc : 0;
    if (n == 2) {
        Errors errs;
        std::string name;
        if (!jget_str(body.get(), "name", Auth::kApiTokenNameMax, name, errs, "", true) ||
            !Auth::api_token_name_ok(name))
            return error(400, "bad_request", "name: 1-32 characters [A-Za-z0-9 _.-]");
        bool firmware = false;
        jget_bool(body.get(), "firmware", firmware, errs, "", false);
        if (!errs.empty()) return error(400, "bad_request", "firmware: boolean");
        ApiTokenInfo info;
        std::string token;
        Err e = auth_.create_api_token(name, utc, info, token, firmware);
        if (e == Err::NotAllowed) return error(409, "token_limit", "revoke a token first");
        if (e != Err::Ok) return error(e);
        log_.add(Event{0, now, utc, EventType::Auth, Origin::Web, 0, 0, info.id, "api_token_created",
                       firmware ? name + " +firmware" : name});
        Json o = Json::object();
        jadd_bool(o.get(), "ok", true);
        jadd_int(o.get(), "id", info.id);
        jadd_str(o.get(), "name", info.name);
        jadd_bool(o.get(), "firmware", info.firmware);
        jadd_str(o.get(), "token", token);
        return ok_json(std::move(o));
    }
    uint32_t id = 0;
    if (n != 4 || seg[3] != "revoke" || !parse_uint(seg[2], 0xFFFFFFFFu, id) || id == 0) return error(404, "not_found");
    Err e = auth_.revoke_api_token(id);
    if (e != Err::Ok) return error(e);
    log_.add(Event{0, now, utc, EventType::Auth, Origin::Web, 0, 0, id, "api_token_revoked", ""});
    Json o = Json::object();
    jadd_bool(o.get(), "ok", true);
    return ok_json(std::move(o));
}

HttpResponse ApiRouter::get_config() {
    auto s = engine_.snapshot();
    Json o = Json::object();
    jadd_int(o.get(), "revision", s->config ? s->config->revision : 0);
    if (s->config) cJSON_AddItemToObject(o.get(), "config", config_to_json(*s->config).release());
    Json sec = Json::object();
    jadd_bool(sec.get(), "mqtt_password_set", hooks_.mqtt_password_set ? hooks_.mqtt_password_set() : false);
    jadd_bool(sec.get(), "wifi_password_set", hooks_.wifi_password_set ? hooks_.wifi_password_set() : false);
    cJSON_AddItemToObject(o.get(), "secrets", sec.release());
    Json inv = Json::object();
    Json outs = Json::array();
    for (const OutputDriverInfo& d : inv_.outputs) {
        Json x = Json::object();
        jadd_str(x.get(), "id", d.id);
        jadd_int(x.get(), "channels", d.channels);
        jadd_bool(x.get(), "simulated", d.simulated);
        jadd_bool(x.get(), "remote", d.remote);
        cJSON_AddItemToArray(outs.get(), x.release());
    }
    cJSON_AddItemToObject(inv.get(), "outputs", outs.release());
    jadd_int(inv.get(), "inputs", inv_.inputs);
    cJSON_AddItemToObject(o.get(), "inventory", inv.release());
    Json lim = Json::object();
    jadd_int(lim.get(), "hard_zone_max_s", kHardZoneMaxS);
    jadd_int(lim.get(), "hard_cycle_max_s", kHardCycleMaxS);
    jadd_int(lim.get(), "hard_gap_max_s", kHardGapMaxS);
    jadd_int(lim.get(), "hard_service_max_s", kHardServiceMaxS);
    jadd_int(lim.get(), "max_zones", kMaxZones);
    jadd_int(lim.get(), "max_programs", kMaxPrograms);
    jadd_int(lim.get(), "max_steps", kMaxStepsPerProgram);
    jadd_int(lim.get(), "max_start_times", kMaxStartTimes);
    jadd_int(lim.get(), "max_sensors", kMaxSensors);
    cJSON_AddItemToObject(o.get(), "hard_limits", lim.release());
    // The profiles of the firmware, so that forms need no copy of the table. unit "" = given per sensor.
    Json types = Json::array();
    for (int i = 0; i < kSensorTypes; ++i) {
        const SensorProfile& p = sensor_profile(static_cast<SensorType>(i));
        Json x = Json::object();
        jadd_str(x.get(), "type", p.id);
        jadd_str(x.get(), "unit", p.unit ? p.unit : "");
        jadd_int(x.get(), "decimals", p.decimals);
        jadd_int(x.get(), "example_4ma", p.example_4ma);
        jadd_int(x.get(), "example_20ma", p.example_20ma);
        cJSON_AddItemToArray(types.get(), x.release());
    }
    cJSON_AddItemToObject(o.get(), "sensor_types", types.release());
    return ok_json(std::move(o));
}

static HttpResponse validation_error(const Errors& errs) {
    Json o = Json::object();
    jadd_str(o.get(), "error", "invalid_config");
    Json f = Json::array();
    for (size_t i = 0; i < errs.size() && i < 32; ++i) {
        Json x = Json::object();
        jadd_str(x.get(), "path", errs[i].path);
        jadd_str(x.get(), "code", errs[i].code);
        cJSON_AddItemToArray(f.get(), x.release());
    }
    cJSON_AddItemToObject(o.get(), "fields", f.release());
    return ApiRouter::json(422, o);
}

HttpResponse ApiRouter::apply(ConfigPtr next, uint32_t expected, Origin origin) {
    // The stored form spells out every default, so it can be longer than the request. Refuse what could not be saved or
    // loaded again before anything changes, instead of running on a configuration that a restart would lose.
    const std::string payload = config_to_json(*next).dump();
    // Out of memory while writing it down (the dump is "null" then): a restart would find no configuration.
    if (payload.empty() || payload.front() != '{') return error(Err::Internal);
    if (payload.size() > static_cast<size_t>(kMaxConfigJson)) return validation_error({{"", "too_large"}});
    ConfigPtr before = engine_.snapshot()->config;
    Command c;
    c.type = CmdType::ApplyConfig;
    c.origin = origin;
    c.config = next;
    c.expected_revision = expected;
    CommandResult cr = engine_.bus().call(c, kCallTimeoutMs);
    if (cr.err != Err::Ok) return error(cr.err);
    bool persisted = true;
    if (hooks_.persist_config) persisted = hooks_.persist_config(payload, next->revision);
    if (!persisted) {
        Command a;
        a.type = CmdType::ReportAlarm;
        a.code = "config_persist_failed";
        a.severity = Severity::Warning;
        a.detail = "applied_in_ram_only";
        engine_.bus().post(a);
    }
    if (hooks_.config_applied && before) hooks_.config_applied(*before, *next);
    Json o = Json::object();
    jadd_bool(o.get(), "ok", true);
    jadd_int(o.get(), "revision", next->revision);
    jadd_bool(o.get(), "persisted", persisted);
    return ok_json(std::move(o));
}

// Configuration sections only a local admin session may change (audit A-1/A-2, SAFETY.md, ADR-024): STOP and rain
// inputs, the master valve, safety limits, network and the MQTT connection (a token could otherwise unmap a pressed
// STOP button, or point MQTT at its own listener and receive the stored broker password). An API token - the
// optional server - may edit zones, programs, adjustment, names and time; it sends these sections back unchanged.
// It may also edit `sensors` (ADR-057): readings and their alarms only inform, nothing in the irrigation uses them. The
// bus and its module list stay protected, so a token can only use modules added on site.
static const char* const kSessionOnlySections[] = {"inputs", "master", "limits", "network", "mqtt", "power_loss",
                                                   "rain",   "rs485",  "flow"};

static std::string changed_session_only_sections(const Config& current, const Config& next) {
    Json a = config_to_json(current);
    Json b = config_to_json(next);
    std::string changed;
    for (const char* s : kSessionOnlySections) {
        const cJSON* x = cJSON_GetObjectItemCaseSensitive(a.get(), s);
        const cJSON* y = cJSON_GetObjectItemCaseSensitive(b.get(), s);
        if ((x == nullptr) != (y == nullptr) || (x && !cJSON_Compare(x, y, 1))) {
            if (!changed.empty()) changed += ",";
            changed += s;
        }
    }
    return changed;
}

std::vector<SensorView> ApiRouter::sensor_views(const Config& c, const Rs485Status& bus) const {
    return hooks_.sensors ? hooks_.sensors->read(bus) : read_sensors(c.sensors, bus);
}

HttpResponse ApiRouter::put_config(const HttpRequest& r, uint64_t now) {
    std::lock_guard<std::mutex> lk(cfg_mu_);
    Json body = Json::parse(r.body);
    if (!body || !cJSON_IsObject(body.get())) return error(400, "bad_json");
    Errors errs;
    int64_t expected = 0;
    if (!jget_int(body.get(), "expected_revision", 0, 0xFFFFFFFELL, expected, errs, "", true))
        return validation_error(errs);
    const cJSON* cj = cJSON_GetObjectItemCaseSensitive(body.get(), "config");
    if (!cJSON_IsObject(cj)) return error(400, "bad_request", "config object required");
    auto next = std::make_shared<Config>();
    if (!config_from_json(cj, *next, errs)) return validation_error(errs);
    const ConfigPtr current = engine_.snapshot()->config;
    // With another revision the request ends in a conflict anyway, which tells the client more.
    if (current && current->revision == static_cast<uint32_t>(expected) && !merge_old_client_sensors(cj, *current, *next, errs)) return validation_error(errs);
    body = Json();  // release the request tree before the (heap-hungry) apply + persist
    next->revision = static_cast<uint32_t>(expected) + 1;
    if (!validate_config(*next, inv_, errs)) return validation_error(errs);
    if (principal(r, now) != Principal::Session) {
        if (!current) return error(403, "session_required", "local admin session required");
        std::string changed = changed_session_only_sections(*current, *next);
        if (!changed.empty()) return error(403, "session_required", "local admin session required for: " + changed);
    }
    return apply(next, static_cast<uint32_t>(expected), Origin::Web);
}

HttpResponse ApiRouter::reset_config(const HttpRequest& r, uint64_t now) {
    std::lock_guard<std::mutex> lk(cfg_mu_);
    // Factory defaults replace the inputs (a STOP input becomes inert): local admin session only (audit A-1).
    if (principal(r, now) != Principal::Session) return error(403, "session_required", "local admin session required");
    Json body = Json::parse(r.body);
    if (!body || !cJSON_IsObject(body.get())) return error(400, "bad_json");
    Errors errs;
    std::string confirm;
    int64_t expected = 0;
    if (!jget_str(body.get(), "confirm", 16, confirm, errs, "", true) || confirm != "RESET")
        return error(400, "confirmation_required", "send {\"confirm\":\"RESET\"}");
    if (!jget_int(body.get(), "expected_revision", 0, 0xFFFFFFFELL, expected, errs, "", true))
        return validation_error(errs);
    auto next = std::make_shared<Config>(default_config(inv_));
    next->revision = static_cast<uint32_t>(expected) + 1;
    return apply(next, static_cast<uint32_t>(expected), Origin::Web);
}

// GET history?since=<seq>  -> events after seq, oldest first (polling)
// GET history?before=<seq> -> the newest `limit` events older than seq (paging back)
// GET history              -> the newest `limit` events
// Sequence numbers are monotonic across reboots but may have gaps.
HttpResponse ApiRouter::history(const HttpRequest& r) {
    uint32_t since = 0, before = 0xFFFFFFFFu, limit = 100;
    std::string s = query_param(r.query, "since"), b = query_param(r.query, "before"),
                l = query_param(r.query, "limit");
    if (!s.empty() && !parse_uint(s, 0xFFFFFFFF, since)) return error(400, "bad_request", "since");
    if (!b.empty() && (!parse_uint(b, 0xFFFFFFFF, before) || before == 0)) return error(400, "bad_request", "before");
    if (!s.empty() && !b.empty()) return error(400, "bad_request", "since and before are exclusive");
    if (!l.empty() && (!parse_uint(l, 100, limit) || limit == 0)) return error(400, "bad_request", "limit 1-100");
    const bool tail = s.empty();
    // RAM holds the newest events; older ones come from flash, up to the first event copied from RAM. The oldest number in
    // RAM is read after the copy: events pushed out of RAM meanwhile must come from flash, not go missing (audit F-12).
    std::vector<Event> ram = log_.range(since, before, limit, tail);
    const uint32_t ram_first = log_.first_seq();
    std::vector<Event> out;
    if (hooks_.history_query && (ram_first == 0 || ram_first > since + 1)) {
        uint32_t store_before = ram_first == 0 ? before : std::min(before, ram.empty() ? ram_first : ram.front().seq);
        if (tail) {
            if (ram.size() < limit) out = hooks_.history_query(since, store_before, limit - ram.size(), true);
            out.insert(out.end(), ram.begin(), ram.end());
        } else {
            out = hooks_.history_query(since, store_before, limit, false);
            for (const Event& e : ram) {
                if (out.size() >= limit) break;
                out.push_back(e);
            }
        }
    } else {
        out = std::move(ram);
    }
    Json o = Json::object();
    jadd_int(o.get(), "last_seq", log_.last_seq());
    jadd_int(o.get(), "capacity", static_cast<int64_t>(log_.capacity()));
    jadd_bool(o.get(), "persistent", static_cast<bool>(hooks_.history_query));
    Json arr = Json::array();
    for (const Event& e : out) cJSON_AddItemToArray(arr.get(), event_json(e).release());
    cJSON_AddItemToObject(o.get(), "events", arr.release());
    return ok_json(std::move(o));
}

HttpResponse ApiRouter::diagnostics(uint64_t now) {
    Json o = Json::object();
    cJSON_AddItemToObject(o.get(), "device", device_json(info_).release());
    jadd_int(o.get(), "uptime_s", static_cast<int64_t>(now / 1000));
    jadd_int(o.get(), "command_queue_depth", static_cast<int64_t>(engine_.bus().depth()));
    jadd_int(o.get(), "command_queue_dropped", engine_.bus().dropped());
    jadd_int(o.get(), "event_last_seq", log_.last_seq());
    jadd_int(o.get(), "sessions", static_cast<int64_t>(auth_.session_count()));
    auto s = engine_.snapshot();
    jadd_int(o.get(), "last_stop_latency_ms", s->last_stop_latency_ms);
    jadd_str(o.get(), "reset_reason", s->boot.reset_reason);
    if (hooks_.diagnostics) hooks_.diagnostics(o.get());
    if (hooks_.rs485)
        cJSON_AddItemToObject(o.get(), "rs485", rs485_json(hooks_.rs485->status(), info_.simulated).release());
    return ok_json(std::move(o));
}

// Splits "zones/12/start" into parts.
static size_t split(const std::string& p, std::string out[4]) {
    size_t n = 0, pos = 0;
    while (pos <= p.size() && n < 4) {
        size_t sl = p.find('/', pos);
        if (sl == std::string::npos) sl = p.size();
        out[n++] = p.substr(pos, sl - pos);
        pos = sl + 1;
    }
    return pos <= p.size() ? 5 : n;  // 5 => too many segments
}

HttpResponse ApiRouter::route(const HttpRequest& r, uint64_t now) {
    std::string sub = r.path.substr(std::strlen(kPrefix));
    std::string seg[4];
    size_t n = split(sub, seg);
    if (n == 0 || n > 4) return error(404, "not_found");
    const bool get = r.method == "GET";
    const bool post = r.method == "POST";

    if (n == 1 && seg[0] == "info") {
        if (!get) return error(405, "method_not_allowed");
        Json o = Json::object();
        cJSON_AddItemToObject(o.get(), "device", device_json(info_).release());
        jadd_bool(o.get(), "password_set", auth_.has_password());
        jadd_bool(o.get(), "setup_active", auth_.setup_active(now));
        jadd_str(o.get(), "api", "v1");
        auto s = engine_.snapshot();
        add_link_info(o.get());
        if (hooks_.ota_writer) {
            // Firmware update over REST (POST ota) is available on this device (ADR-032/034).
            if (cJSON* caps = cJSON_GetObjectItemCaseSensitive(o.get(), "caps")) cJSON_AddItemToArray(caps, cJSON_CreateString("ota_v1"));
        }
        if (hooks_.bench_i2c_fault) {
            // Bench test image (ADR-036): never present in release images.
            if (cJSON* caps = cJSON_GetObjectItemCaseSensitive(o.get(), "caps")) cJSON_AddItemToArray(caps, cJSON_CreateString("bench_i2c_fault"));
        }
        jadd_str(o.get(), "boot_id", s->boot.boot_id);
        jadd_str(o.get(), "language", s->config ? s->config->language : std::string("pl"));
        return ok_json(std::move(o));
    }
    if (n >= 2 && seg[0] == "auth" && seg[1] == "tokens") return token_routes(r, seg, n, now);
    if (n == 2 && seg[0] == "auth") return auth_routes(r, seg[1], now);

    if (seg[0] == "sim") {
        if (!hooks_.sim) return error(404, "not_found");
        if (!authorized(r, now)) return error(401, "unauthorized");
        return hooks_.sim(r, sub.substr(3 + (sub.size() > 3 ? 1 : 0)));
    }

    if (!authorized(r, now)) return error(401, "unauthorized");

    if (get) {
        if (n == 1 && seg[0] == "status") {
            auto s = engine_.snapshot();
            Json j = status_json(*s, now, info_);
            if (hooks_.signals_status) hooks_.signals_status(j.get());
            if (hooks_.rs485 && s->config && !s->config->sensors.empty())
                cJSON_AddItemToObject(j.get(), "sensors", sensors_json(sensor_views(*s->config, hooks_.rs485->status())).release());
            if (hooks_.flow && s->config && s->config->flow.enabled)
                cJSON_AddItemToObject(j.get(), "flow", flow_json(hooks_.flow->status()).release());
            return ok_json(std::move(j));
        }
        if (n == 1 && seg[0] == "zones") return ok_json(zones_json(*engine_.snapshot(), now));
        if (n == 1 && seg[0] == "programs") return ok_json(programs_json(*engine_.snapshot()));
        if (n == 1 && seg[0] == "alarms") return ok_json(alarms_json(*engine_.snapshot()));
        if (n == 1 && seg[0] == "history") return history(r);
        if (n == 1 && seg[0] == "diagnostics") return diagnostics(now);
        if (n == 1 && seg[0] == "config") return get_config();
        if (n == 1 && seg[0] == "usage") {  // usage counters (ADR-043)
            Json j = usage_json(*engine_.snapshot(), now);
            jadd_bool(j.get(), "persistent", engine_.usage_persistent());
            return ok_json(std::move(j));
        }
        if (n == 1 && seg[0] == "display") {
            DisplayRunner* d = hooks_.display ? hooks_.display() : nullptr;
            if (!d) return error(501, "not_implemented");
            return ok_json(display_json(d->status(), info_.simulated));
        }
        if (n == 1 && seg[0] == "rs485") {
            if (!hooks_.rs485) return error(501, "not_implemented");
            const Rs485Status bus = hooks_.rs485->status();
            Json j = rs485_json(bus, info_.simulated);
            if (ConfigPtr c = engine_.snapshot()->config)
                cJSON_AddItemToObject(j.get(), "sensors", sensors_json(sensor_views(*c, bus)).release());
            return ok_json(std::move(j));
        }
        return error(404, "not_found");
    }

    if (r.method == "PUT" && n == 1 && seg[0] == "config") {
        if (!take_token(now)) return error(429, "rate_limited");  // each save is a flash write
        return put_config(r, now);
    }
    if (!post) return error(405, "method_not_allowed");

    // STOP ALL bypasses the command rate limit and the bounded queue.
    if (n == 1 && seg[0] == "stop") {
        uint64_t t0 = engine_.clock().mono_ms();
        uint32_t gen = engine_.bus().request_stop(Origin::Web, t0);
        bool done = engine_.bus().wait_stop_done(gen, 2000);
        Json o = Json::object();
        jadd_bool(o.get(), "ok", done);
        jadd_int(o.get(), "latency_ms", static_cast<int64_t>(engine_.clock().mono_ms() - t0));
        return json(done ? 200 : 503, o);
    }
    if (!take_token(now)) return error(429, "rate_limited");

    Json body = Json::parse(r.body.empty() ? std::string("{}") : r.body);
    if (!body || !cJSON_IsObject(body.get())) return error(400, "bad_json");
    Errors errs;
    Command c;
    c.origin = Origin::Web;

    if (n == 2 && seg[0] == "config" && seg[1] == "reset") return reset_config(r, now);
    if (n == 2 && seg[0] == "secrets" && seg[1] == "mqtt") {
        if (principal(r, now) != Principal::Session) return error(403, "not_allowed", "admin session required");
        std::string pw;
        if (!jget_str(body.get(), "password", 128, pw, errs, "", true) || has_control_chars(pw) || !utf8_valid(pw))
            return error(400, "bad_request");
        if (!hooks_.set_mqtt_password) return error(501, "not_implemented");
        if (!hooks_.set_mqtt_password(pw)) return error(500, "storage_error");
        Json o = Json::object();
        jadd_bool(o.get(), "ok", true);
        return ok_json(std::move(o));
    }
    if (n == 2 && seg[0] == "secrets" && seg[1] == "wifi") {
        // Wi-Fi password (ADR-033): local session only, write-only; WPA2/WPA3 passphrase (8-63) or 64 hex digits.
        if (principal(r, now) != Principal::Session) return error(403, "session_required", "local admin session required");
        std::string pw;
        if (!jget_str(body.get(), "password", 64, pw, errs, "", true) || has_control_chars(pw) || !utf8_valid(pw))
            return error(400, "bad_request");
        bool hex64 = pw.size() == 64 && std::all_of(pw.begin(), pw.end(), [](char ch) { return std::isxdigit(static_cast<unsigned char>(ch)) != 0; });
        if (!pw.empty() && !hex64 && (pw.size() < 8 || pw.size() > 63)) return error(400, "bad_request", "8-63 characters or 64 hex digits");
        if (!hooks_.set_wifi_password) return error(501, "not_implemented");
        if (!hooks_.set_wifi_password(pw)) return error(500, "storage_error");
        Json o = Json::object();
        jadd_bool(o.get(), "ok", true);
        return ok_json(std::move(o));
    }
    if (n == 2 && seg[0] == "bench" && seg[1] == "i2c_fault") {
        // HIL-07/24/25 on a bench test image (ADR-036): the relay expander stops answering for duration_ms. The
        // engine sees real I2C errors (readback, writes) and reacts as in the field. Local password session only.
        if (!hooks_.bench_i2c_fault) return error(404, "not_found");
        if (principal(r, now) != Principal::Session) return error(403, "session_required", "local admin session required");
        int64_t ms = 0;
        if (!jget_int(body.get(), "duration_ms", 100, 60000, ms, errs, "duration_ms", true)) return error(400, "bad_request", "duration_ms: 100-60000");
        std::string e = hooks_.bench_i2c_fault(static_cast<uint32_t>(ms));
        if (!e.empty()) return error(409, e.c_str());
        Json o = Json::object();
        jadd_bool(o.get(), "ok", true);
        jadd_int(o.get(), "duration_ms", ms);
        return ok_json(std::move(o));
    }
    if (n == 2 && seg[0] == "signals" && seg[1] == "test") {
        // LED colour cycle + one beep, also when disabled or in quiet hours (explicit request; HIL-24/25).
        if (!hooks_.signals_test) return error(501, "not_implemented");
        hooks_.signals_test();
        Json o = Json::object();
        jadd_bool(o.get(), "ok", true);
        return ok_json(std::move(o));
    }
    if (n == 2 && seg[0] == "display" && (seg[1] == "next" || seg[1] == "test")) {
        DisplayRunner* d = hooks_.display ? hooks_.display() : nullptr;
        if (!d) return error(501, "not_implemented");
        if (!engine_.snapshot()->config->display.enabled) return error(409, "display_disabled");
        if (seg[1] == "next") d->request_next();
        else d->request_test();
        Json o = Json::object();
        jadd_bool(o.get(), "ok", true);
        return ok_json(std::move(o));
    }
    if (n == 2 && seg[0] == "rs485" && seg[1] == "scan") {
        // Looks for Modbus devices in the background (ADR-052): read requests only, progress in GET rs485.
        if (!hooks_.rs485) return error(501, "not_implemented");
        int64_t first = 1, last = kMaxRs485Address;
        jget_int(body.get(), "first", 1, kMaxRs485Address, first, errs, "", false);
        jget_int(body.get(), "last", 1, kMaxRs485Address, last, errs, "", false);
        std::string e = errs.empty() ? hooks_.rs485->request_scan(static_cast<uint32_t>(first), static_cast<uint32_t>(last))
                                     : std::string("bad_request");
        if (!e.empty()) return error(e == "bad_request" ? 400 : 409, e.c_str());
        Json o = Json::object();
        jadd_bool(o.get(), "ok", true);
        return ok_json(std::move(o));
    }
    if (n == 2 && seg[0] == "rs485" && seg[1] == "assign") {
        // Moves an analog input module to a free address in the background (ADR-056), progress in GET rs485. The panel
        // stores the new address in the configuration, so refuse whenever that could not be saved.
        if (!hooks_.rs485) return error(501, "not_implemented");
        if (principal(r, now) != Principal::Session) return error(403, "session_required", "local admin session required");
        int64_t address = 0;
        if (!jget_int(body.get(), "address", 1, kMaxRs485Address, address, errs, "", true)) return validation_error(errs);
        auto s = engine_.snapshot();
        if (s->phase != Phase::Idle || s->has_current || !s->queue.empty()) return error(409, "busy");
        std::string e = hooks_.rs485->request_assign(static_cast<uint32_t>(address));
        if (!e.empty()) return error(e == "bad_request" ? 400 : 409, e.c_str());
        Json o = Json::object();
        jadd_bool(o.get(), "ok", true);
        return ok_json(std::move(o));
    }
    if (n == 2 && seg[0] == "flow" && (seg[1] == "measure" || seg[1] == "reset")) {
        // measure: the calibration measurement starts from zero. reset: the total; a maintenance record like the usage
        // counters, so only a local password session may zero it.
        if (!hooks_.flow) return error(501, "not_implemented");
        if (seg[1] == "reset" && principal(r, now) != Principal::Session)
            return error(403, "session_required", "local admin session required");
        if (!engine_.snapshot()->config->flow.enabled) return error(409, "flow_disabled");
        if (seg[1] == "measure") hooks_.flow->start_measurement();
        else hooks_.flow->reset_total();
        Json o = Json::object();
        jadd_bool(o.get(), "ok", true);
        return ok_json(std::move(o));
    }
    if (n >= 2 && seg[0] == "service" && seg[1] == "test") {
        // Quick test of every enabled zone in service mode (ADR-041).
        if (n == 3 && seg[2] == "stop") {
            c.type = CmdType::StopServiceTest;
            return command(c);
        }
        if (n != 2) return error(404, "not_found");
        if (!jget_str(body.get(), "request_id", 40, c.request_id, errs, "", true) || !valid_request_id(c.request_id))
            return error(400, "request_id_required");
        if (cJSON_GetObjectItemCaseSensitive(body.get(), "duration_s")) {
            int64_t d = 0;
            if (!jget_int(body.get(), "duration_s", 1, kHardServiceMaxS, d, errs, "", true))
                return error(422, "invalid_duration");
            c.duration_s = static_cast<uint32_t>(d);
        }
        c.type = CmdType::StartServiceTest;
        return command(c);
    }
    if (n == 2 && seg[0] == "usage" && seg[1] == "reset") {
        // Usage counters (ADR-043): maintenance records, so only a local password session may zero them.
        if (principal(r, now) != Principal::Session) return error(403, "session_required", "local admin session required");
        UsageTarget target;
        if (!jget_str(body.get(), "target", 16, c.code, errs, "", true) || !parse_usage_target(c.code, target))
            return error(400, "bad_request", "target: all, output, zone or master");
        if (target == UsageTarget::Output &&
            (!jget_str(body.get(), "ref", 24, c.detail, errs, "", true, false) || has_control_chars(c.detail)))
            return error(400, "bad_request", "ref");
        if (target == UsageTarget::Zone) {
            int64_t id = 0;
            if (!jget_int(body.get(), "zone_id", 1, kMaxId, id, errs, "", true)) return error(400, "bad_request", "zone_id");
            c.id = static_cast<uint16_t>(id);
        }
        c.type = CmdType::ResetUsage;
        return command(c);
    }
    if (n == 1 && (seg[0] == "arm" || seg[0] == "disarm")) {
        c.type = CmdType::SetMode;
        if (seg[0] == "disarm") {
            c.mode = Mode::Disarmed;
        } else {
            std::string m;
            if (!jget_str(body.get(), "mode", 16, m, errs, "", true)) return error(400, "bad_request", "mode");
            if (!parse_mode(m, c.mode) || c.mode == Mode::Disarmed) return error(422, "invalid_mode");
        }
        return command(c);
    }
    if (n == 2 && seg[0] == "alarms" && seg[1] == "ack_all") {
        c.type = CmdType::AckAllAlarms;
        return command(c);
    }
    if (n == 3 && seg[0] == "alarms" && seg[2] == "ack") {
        if (!parse_uint(seg[1], 0xFFFFFFFF, c.alarm_id)) return error(404, "not_found");
        c.type = CmdType::AckAlarm;
        return command(c);
    }
    if (n == 3 && (seg[0] == "zones" || seg[0] == "programs")) {
        uint32_t id = 0;
        if (!parse_uint(seg[1], kMaxId, id) || id == 0) return error(404, "not_found");
        c.id = static_cast<uint16_t>(id);
        bool zone = seg[0] == "zones";
        if (seg[2] == "start") {
            if (!jget_str(body.get(), "request_id", 40, c.request_id, errs, "", true) ||
                !valid_request_id(c.request_id))
                return error(400, "request_id_required");
            c.type = zone ? CmdType::StartZone : CmdType::StartProgram;
            if (zone) {
                int64_t d = 0;
                if (cJSON_GetObjectItemCaseSensitive(body.get(), "duration_s")) {
                    if (!jget_int(body.get(), "duration_s", 1, kHardZoneMaxS, d, errs, "", true))
                        return error(422, "invalid_duration");
                }
                c.duration_s = static_cast<uint32_t>(d);
            }
            return command(c);
        }
        if (seg[2] == "stop") {
            c.type = zone ? CmdType::StopZone : CmdType::StopProgram;
            return command(c);
        }
        if (zone && seg[2] == "duration") {
            int64_t d = 0;
            if (!jget_int(body.get(), "duration_s", 1, kHardZoneMaxS, d, errs, "", true))
                return error(422, "invalid_duration");
            c.type = CmdType::SetManualDuration;
            c.duration_s = static_cast<uint32_t>(d);
            return command(c);
        }
    }
    return error(404, "not_found");
}

}  // namespace gc
