// Transport-independent REST API (docs/API.md). Used by esp_http_server glue on the device and by the
// host simulator's HTTP server, so both expose exactly the same behaviour.
#pragma once

#include <functional>
#include <mutex>
#include <string>

#include "gc/auth.hpp"
#include "gc/engine.hpp"
#include "gc/json.hpp"
#include "gc/status_json.hpp"

namespace gc {

struct HttpRequest {
    std::string method;         // GET, POST, PUT, ...
    std::string path;           // without query string
    std::string query;          // raw, without '?'
    std::string body;
    std::string authorization;  // value of the Authorization header
    std::string content_type;   // Content-Type header
    std::string origin;         // Origin header (browsers send it on cross-origin and POST requests)
    std::string host;           // Host header
};

struct HttpResponse {
    int status = 200;
    std::string content_type = "application/json; charset=utf-8";
    std::string body;
    uint32_t retry_after_s = 0;
};

struct ApiHooks {
    // Persist an applied configuration (JSON without secrets). Return false on storage failure.
    std::function<bool(const std::string& payload, uint32_t revision)> persist_config;
    // Called after a configuration was applied (e.g. restart MQTT client).
    std::function<void(const Config& before, const Config& after)> config_applied;
    // Store/clear the MQTT password (write-only secret). Return false on storage failure.
    std::function<bool(const std::string& password)> set_mqtt_password;
    std::function<bool()> mqtt_password_set;
    // Adds platform diagnostics (memory, network, MQTT, storage) to the object.
    std::function<void(cJSON* obj)> diagnostics;
    // Persistent history (optional): events with after < seq < before, ascending; tail=true: newest `limit`.
    std::function<std::vector<Event>(uint32_t after, uint32_t before, size_t limit, bool tail)> history_query;
    // Local signalling (optional, docs/API.md): adds "signals" to GET status; starts the LED/buzzer test.
    std::function<void(cJSON* status)> signals_status;
    std::function<void()> signals_test;
    // Simulator-only endpoints under /api/v1/sim/ (nullptr on the device => 404).
    std::function<HttpResponse(const HttpRequest& r, const std::string& subpath)> sim;
};

class ApiRouter {
public:
    static constexpr size_t kMaxBody = 24 * 1024;
    // Body size accepted for a route; transports must enforce it before reading the body.
    static size_t body_limit(const std::string& method, const std::string& path);
    // Host header policy against DNS rebinding: IP literals, localhost, single-label names and local
    // suffixes (.local .lan .home .home.arpa .internal .localdomain) only.
    static bool host_allowed(const std::string& host);
    static constexpr size_t kMaxSmallBody = 2048;
    static constexpr uint32_t kCallTimeoutMs = 3000;

    ApiRouter(Engine& engine, EventLog& log, Auth& auth, const DeviceInfo& info, const Inventory& inv, ApiHooks hooks);
    HttpResponse handle(const HttpRequest& r);

    static int http_status(Err e);
    static HttpResponse error(int status, const char* code, const std::string& message = std::string());
    static HttpResponse error(Err e);
    static HttpResponse json(int status, const Json& j);

private:
    HttpResponse route(const HttpRequest& r, uint64_t now);
    HttpResponse auth_routes(const HttpRequest& r, const std::string& sub, uint64_t now);
    HttpResponse token_routes(const HttpRequest& r, const std::string* seg, size_t n, uint64_t now);
    HttpResponse get_config();
    HttpResponse put_config(const HttpRequest& r, uint64_t now);
    HttpResponse reset_config(const HttpRequest& r, uint64_t now);
    HttpResponse diagnostics(uint64_t now);
    HttpResponse history(const HttpRequest& r);
    HttpResponse command(Command c);
    bool authorized(const HttpRequest& r, uint64_t now) { return principal(r, now) != Principal::None; }
    Principal principal(const HttpRequest& r, uint64_t now);
    bool take_token(uint64_t now);
    HttpResponse apply(ConfigPtr next, uint32_t expected, Origin origin);

    Engine& engine_;
    EventLog& log_;
    Auth& auth_;
    DeviceInfo info_;
    Inventory inv_;
    ApiHooks hooks_;
    std::mutex rl_mu_;
    double tokens_ = 20;
    uint64_t tokens_ms_ = 0;
    std::mutex cfg_mu_;  // serialises config writers (validation + apply + persist)
};

// Utilities shared with transports.
std::string query_param(const std::string& query, const char* key);
bool valid_request_id(const std::string& id);

}  // namespace gc
