// Transport-independent REST API (docs/API.md). Used by esp_http_server glue on the device and by the
// host simulator's HTTP server, so both expose exactly the same behaviour.
#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include "gc/auth.hpp"
#include "gc/display.hpp"
#include "gc/engine.hpp"
#include "gc/json.hpp"
#include "gc/rs485.hpp"
#include "gc/flow.hpp"
#include "gc/sensor_monitor.hpp"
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
    std::string image_sha256;   // X-Image-SHA256 header (firmware upload only, optional)
};

struct HttpResponse {
    int status = 200;
    std::string content_type = "application/json; charset=utf-8";
    std::string body;
    uint32_t retry_after_s = 0;
};

// Firmware update target (docs/API.md "Aktualizacja firmware", ADR-032). The platform writes the inactive
// application slot; the router decides what is accepted. Every call reports a short error code on failure.
class OtaWriter {
public:
    virtual ~OtaWriter() = default;
    virtual bool begin(size_t image_size, std::string& err) = 0;
    virtual bool write(const uint8_t* data, size_t len, std::string& err) = 0;
    // Completes the image and validates it (format, checksum, chip, project). Fills the image's version.
    virtual bool finish(std::string& version, std::string& err) = 0;
    // Selects the new image for the next boot (on trial until it confirms itself).
    virtual bool activate(std::string& err) = 0;
    virtual void abort() = 0;
    // Leaves the flash and the CPU alone for ms, so that every other task, the idle tasks included, gets time.
    virtual void pause(uint32_t ms) { (void)ms; }
};

struct ApiHooks {
    // Persist an applied configuration (JSON without secrets). Return false on storage failure.
    std::function<bool(const std::string& payload, uint32_t revision)> persist_config;
    // Called after a configuration was applied (e.g. restart MQTT client).
    std::function<void(const Config& before, const Config& after)> config_applied;
    // Store/clear the MQTT password (write-only secret). Return false on storage failure.
    std::function<bool(const std::string& password)> set_mqtt_password;
    std::function<bool()> mqtt_password_set;
    // Wi-Fi password (write-only secret, from 0.4.0). Applied at the next restart, like the network section.
    std::function<bool(const std::string& password)> set_wifi_password;
    std::function<bool()> wifi_password_set;
    // Adds platform diagnostics (memory, network, MQTT, storage) to the object.
    std::function<void(cJSON* obj)> diagnostics;
    // Persistent history (optional): events with after < seq < before, ascending; tail=true: newest `limit`.
    std::function<std::vector<Event>(uint32_t after, uint32_t before, size_t limit, bool tail)> history_query;
    // Local signalling (optional, docs/API.md): adds "signals" to GET status; starts the LED/buzzer test.
    std::function<void(cJSON* status)> signals_status;
    std::function<void()> signals_test;
    // Firmware update (optional; nullptr => 501 not_implemented). ota_max_size: inactive slot size in bytes.
    // ota_restart: schedule the restart into the new image; false = no restart (simulator).
    std::function<std::unique_ptr<OtaWriter>()> ota_writer;
    std::function<size_t()> ota_max_size;
    std::function<bool()> ota_restart;
    // Bench test image only (CONFIG_GC_BENCH_FAULT_INJECT, ADR-036; nullptr in release images => 404): the relay
    // expander stops answering for duration_ms, then recovers. Returns "" or an error code.
    std::function<std::string(uint32_t duration_ms)> bench_i2c_fault;
    // RS485 field bus (ADR-052; nullptr => 501 not_implemented). The platform calls configure() from config_applied.
    Rs485Manager* rs485 = nullptr;
    // Smoothing and alarms of the sensors on that bus (ADR-057); nullptr => plain readings. Configured like rs485.
    SensorMonitor* sensors = nullptr;
    // Pulse flow meter (ADR-063); nullptr => 501 not_implemented. The platform calls configure() from config_applied.
    FlowMeter* flow = nullptr;
    // Status display (ADR-061); returns nullptr until its task runs. Missing => 501 not_implemented.
    std::function<DisplayRunner*()> display;
    // Simulator-only endpoints under /api/v1/sim/ (nullptr on the device => 404).
    std::function<HttpResponse(const HttpRequest& r, const std::string& subpath)> sim;
};

class ApiRouter {
public:
    // The largest configuration the controller can store, plus the request around it.
    static constexpr size_t kMaxBody = static_cast<size_t>(kMaxConfigJson) + 256;
    // Body size accepted for a route; transports must enforce it before reading the body.
    static size_t body_limit(const std::string& method, const std::string& path);
    // Host header policy against DNS rebinding: IP literals, localhost, single-label names and local
    // suffixes (.local .lan .home .home.arpa .internal .localdomain) only.
    static bool host_allowed(const std::string& host);
    static constexpr size_t kMaxSmallBody = 2048;
    static constexpr uint32_t kCallTimeoutMs = 3000;

    ApiRouter(Engine& engine, EventLog& log, Auth& auth, const DeviceInfo& info, const Inventory& inv, ApiHooks hooks);
    HttpResponse handle(const HttpRequest& r);
    // Streaming firmware upload (POST /api/v1/ota). read() returns bytes (>0), 0 when nothing arrived yet
    // (timeout, retry) or <0 on a broken connection. handle() uses it with the request body (simulator, tests).
    using BodyReader = std::function<int(uint8_t* buf, size_t max)>;
    static constexpr const char* kOtaPath = "/api/v1/ota";
    static constexpr size_t kMaxOtaBody = 4 * 1024 * 1024;
    static constexpr uint32_t kOtaTimeoutMs = 180000;
    // Pacing of the flash writes (ADR-046): a pause at least this often, for this long.
    static constexpr uint32_t kOtaMaxBurstMs = 100;
    static constexpr uint32_t kOtaPauseMs = 20;
    HttpResponse ota_upload(const HttpRequest& r, size_t content_len, const BodyReader& read);

    static int http_status(Err e);
    static HttpResponse error(int status, const char* code, const std::string& message = std::string());
    static HttpResponse error(Err e);
    static HttpResponse json(int status, const Json& j);

private:
    HttpResponse route(const HttpRequest& r, uint64_t now);
    bool precheck(const HttpRequest& r, HttpResponse& out) const;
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
    std::vector<SensorView> sensor_views(const Config& c, const Rs485Status& bus) const;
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
