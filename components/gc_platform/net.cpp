// Device networking: Ethernet, SNTP, HTTP (API + embedded UI) and MQTT. Nothing here can change
// outputs directly; every command goes through the engine CommandBus via ApiRouter/MqttBridge.
#include <sys/time.h>

#include <algorithm>
#include <cinttypes>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif_sntp.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gc/api.hpp"
#include "gc/auth.hpp"
#include "gc/mqtt_bridge.hpp"
#include "gc/ota.hpp"
#include "gcp/app.hpp"
#include "gcp/eth.hpp"
#include "gcp/modbus_rtu.hpp"
#include "gcp/oled.hpp"
#include "gcp/rs485_port.hpp"
#include "gcp/net.hpp"
#include "gcp/wifi.hpp"
#include "mqtt_client.h"
#include "sdkconfig.h"

extern const uint8_t index_html_gz_start[] asm("_binary_index_html_gz_start");
extern const uint8_t index_html_gz_end[] asm("_binary_index_html_gz_end");
extern const uint8_t app_js_gz_start[] asm("_binary_app_js_gz_start");
extern const uint8_t app_js_gz_end[] asm("_binary_app_js_gz_end");
extern const uint8_t i18n_js_gz_start[] asm("_binary_i18n_js_gz_start");
extern const uint8_t i18n_js_gz_end[] asm("_binary_i18n_js_gz_end");
extern const uint8_t app_css_gz_start[] asm("_binary_app_css_gz_start");
extern const uint8_t app_css_gz_end[] asm("_binary_app_css_gz_end");

namespace gcp {

static const char* TAG = "gc.net";

// Image kind marker found by gc::ImageKindScanner during a firmware upload (ADR-032). Referenced by the
// diagnostics, so the linker keeps it.
__attribute__((used)) static const char kImageMarker[] = "GC-IMAGE-KIND:controller;";
static const char* kCsp =
    "default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self' data:; connect-src 'self'; "
    "object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'self'";

struct Net {
    App* app = nullptr;
    gc::DeviceInfo info;
    std::unique_ptr<gc::Auth> auth;
    std::unique_ptr<gc::ApiRouter> api;
    httpd_handle_t http = nullptr;
    // MQTT
    std::mutex mqtt_mu;
    esp_mqtt_client_handle_t mqtt = nullptr;
    std::unique_ptr<gc::MqttBridge> bridge;
    std::atomic<bool> mqtt_restart{false};
    std::string mqtt_state = "disabled";
    std::string mqtt_uri_host, mqtt_user, mqtt_pw, mqtt_client_id, mqtt_will;  // must outlive the client
    // Deferred persistence (never from the engine task)
    std::mutex persist_mu;
    std::string sched_pending;
    bool sched_dirty = false;
    std::string power_pending;  // power-loss record (ADR-040), newest wins
    bool power_dirty = false;
    std::string usage_pending;  // usage counters (ADR-043), newest wins
    bool usage_dirty = false;
    std::atomic<bool> rtc_write{false};
    std::atomic<bool> sntp_synced{false};
};

static Net s_net;

// ---------------------------------------------------------------- MQTT transport
// esp-mqtt dispatches events while holding its internal API lock, and the bridge holds its own mutex
// while publishing. To avoid a lock-order inversion, publishes go to a bounded leaf queue that the
// service task drains with no other lock held.
class EspMqttTransport : public gc::IMqttTransport {
public:
    static constexpr size_t kMaxQueued = 64;
    struct Msg {
        std::string topic, payload;
        int qos;
        bool retain;
    };
    bool publish(const std::string& topic, const std::string& payload, int qos, bool retain) override {
        std::lock_guard<std::mutex> lk(mu_);
        if (q_.size() >= kMaxQueued) return false;
        q_.push_back({topic, payload, qos, retain});
        return true;
    }
    bool subscribe(const std::string& topic, int qos) override {
        // Only called from the MQTT event handler (on_connected), i.e. inside the client task.
        if (!s_net.mqtt) return false;
        return esp_mqtt_client_subscribe_single(s_net.mqtt, topic.c_str(), qos) >= 0;
    }
    void drain(esp_mqtt_client_handle_t c) {
        for (;;) {
            Msg m;
            {
                std::lock_guard<std::mutex> lk(mu_);
                if (q_.empty()) return;
                m = std::move(q_.front());
                q_.pop_front();
            }
            if (!c) continue;
            int id = esp_mqtt_client_enqueue(c, m.topic.c_str(), m.payload.data(), static_cast<int>(m.payload.size()),
                                             m.qos, m.retain ? 1 : 0, true);
            if (id == -2) {
                // Outbox full: keep the message at the head and retry on the next service cycle.
                std::lock_guard<std::mutex> lk(mu_);
                q_.push_front(std::move(m));
                ++outbox_full;
                return;
            }
            if (id < 0) ++enqueue_failed;
        }
    }
    std::atomic<uint32_t> outbox_full{0};
    std::atomic<uint32_t> enqueue_failed{0};
    std::atomic<uint32_t> outbox_deleted{0};  // MQTT_EVENT_DELETED: dropped from the outbox before sending
    void clear() {
        std::lock_guard<std::mutex> lk(mu_);
        q_.clear();
    }

private:
    std::mutex mu_;
    std::deque<Msg> q_;
};
static EspMqttTransport s_transport;

static uint64_t mono_ms() { return static_cast<uint64_t>(esp_timer_get_time() / 1000); }

#if CONFIG_GC_BENCH_FAULT_INJECT
// ADR-036, bench test image only: the TCA9554 handle points at an absent address for `ms`, then back. The expander
// keeps its latch; the engine meets real I2C errors (readback, writes) exactly as with a broken bus.
static std::atomic<bool> s_bench_fault{false};
static esp_timer_handle_t s_bench_timer = nullptr;

static void bench_fault_end(void* arg) {
    Board* b = static_cast<Board*>(arg);
    esp_err_t e = b->relays.retarget_for_test(CONFIG_GC_TCA9554_ADDR);
    ESP_LOGW(TAG, "BENCH: I2C fault injection ended, expander handle restored (%s)", esp_err_to_name(e));
    s_bench_fault = false;
}

static std::string bench_i2c_fault(Board& b, uint32_t ms) {
    if (s_bench_fault.exchange(true)) return "fault_active";
    uint16_t bogus = 0;
    for (uint16_t addr : {0x27, 0x26, 0x25}) {
        if (addr != CONFIG_GC_TCA9554_ADDR && b.i2c.probe(addr) != ESP_OK) {
            bogus = addr;
            break;
        }
    }
    if (bogus == 0) {
        s_bench_fault = false;
        return "no_free_address";
    }
    if (s_bench_timer == nullptr) {
        esp_timer_create_args_t ta = {};
        ta.callback = bench_fault_end;
        ta.arg = &b;
        ta.name = "bench_i2c";
        if (esp_timer_create(&ta, &s_bench_timer) != ESP_OK) {
            s_bench_fault = false;
            return "timer_failed";
        }
    }
    if (b.relays.retarget_for_test(bogus) != ESP_OK) {
        s_bench_fault = false;
        return "retarget_failed";
    }
    ESP_LOGW(TAG, "BENCH: relay expander handle -> 0x%02x (absent) for %" PRIu32 " ms", bogus, ms);
    esp_timer_start_once(s_bench_timer, static_cast<uint64_t>(ms) * 1000);
    return "";
}
#endif

static void mqtt_event(void*, esp_event_base_t, int32_t id, void* data) {
    auto* ev = static_cast<esp_mqtt_event_handle_t>(data);
    gc::MqttBridge* b = s_net.bridge.get();
    if (!b) return;
    switch (static_cast<esp_mqtt_event_id_t>(id)) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "mqtt connected");
            b->on_connected(mono_ms());
            break;
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "mqtt disconnected");
            b->on_disconnected();
            break;
        case MQTT_EVENT_DELETED:
            // esp-mqtt dropped a message that waited in the outbox longer than OUTBOX_EXPIRED_TIMEOUT_MS
            // (CONFIG_MQTT_REPORT_DELETED_MESSAGES, ADR-044): the bridge re-sends its retained state.
            s_transport.outbox_deleted.fetch_add(1);
            b->on_publish_lost();
            break;
        case MQTT_EVENT_DATA:
            // Fragmented messages (larger than the buffer) are not commands we accept: drop them.
            if (ev->current_data_offset != 0 || ev->data_len != ev->total_data_len) break;
            b->on_message(std::string(ev->topic, ev->topic_len), std::string(ev->data, ev->data_len), ev->retain,
                          ev->dup, mono_ms());
            break;
        default:
            break;
    }
}

static void mqtt_stop() {
    if (s_net.mqtt) {
        if (s_net.bridge) {
            esp_mqtt_client_publish(s_net.mqtt, s_net.bridge->availability_topic().c_str(), "offline", 0, 1, 1);
        }
        esp_mqtt_client_stop(s_net.mqtt);
        esp_mqtt_client_destroy(s_net.mqtt);
        s_net.mqtt = nullptr;
    }
    s_net.bridge.reset();
    s_transport.clear();
}

static void mqtt_start(const gc::MqttCfg& mc) {
    std::lock_guard<std::mutex> lk(s_net.mqtt_mu);
    mqtt_stop();
    if (!mc.enabled) {
        s_net.mqtt_state = "disabled";
        return;
    }
    s_net.bridge.reset(new gc::MqttBridge(s_net.app->engine, s_net.info, s_transport, &s_net.app->log, sensor_monitor(),
                                          &s_net.app->flow));
    s_net.bridge->configure(mc);
    s_net.mqtt_uri_host = mc.host;
    s_net.mqtt_user = mc.username;
    s_net.mqtt_client_id = mc.client_id.empty() ? s_net.info.device_id : mc.client_id;
    s_net.mqtt_will = s_net.bridge->availability_topic();
    s_net.mqtt_pw.clear();
    s_net.app->kv.get("mqtt_pw", s_net.mqtt_pw);

    esp_mqtt_client_config_t c = {};
    c.broker.address.hostname = s_net.mqtt_uri_host.c_str();
    c.broker.address.port = mc.port;
    c.broker.address.transport = MQTT_TRANSPORT_OVER_TCP;
    c.credentials.client_id = s_net.mqtt_client_id.c_str();
    if (!s_net.mqtt_user.empty()) c.credentials.username = s_net.mqtt_user.c_str();
    if (!s_net.mqtt_pw.empty()) c.credentials.authentication.password = s_net.mqtt_pw.c_str();
    c.session.last_will.topic = s_net.mqtt_will.c_str();
    c.session.last_will.msg = "offline";
    c.session.last_will.qos = 1;
    c.session.last_will.retain = 1;
    c.session.disable_clean_session = false;  // clean session: no queued commands from a previous session
    c.session.keepalive = 30;
    c.network.reconnect_timeout_ms = 5000;
    c.network.timeout_ms = 5000;
    c.task.priority = 4;
    c.buffer.size = 2048;
    c.buffer.out_size = 2048;
    c.outbox.limit = 32 * 1024;
    s_net.mqtt = esp_mqtt_client_init(&c);
    if (!s_net.mqtt) {
        s_net.mqtt_state = "init_failed";
        s_net.bridge.reset();
        return;
    }
    esp_mqtt_client_register_event(s_net.mqtt, MQTT_EVENT_ANY, mqtt_event, nullptr);
    esp_err_t e = esp_mqtt_client_start(s_net.mqtt);
    s_net.mqtt_state = e == ESP_OK ? "enabled" : "start_failed";
}

// ---------------------------------------------------------------- HTTP
static const char* status_line(int s) {
    switch (s) {
        case 200: return "200 OK";
        case 400: return "400 Bad Request";
        case 401: return "401 Unauthorized";
        case 403: return "403 Forbidden";
        case 404: return "404 Not Found";
        case 405: return "405 Method Not Allowed";
        case 409: return "409 Conflict";
        case 408: return "408 Request Timeout";
        case 413: return "413 Payload Too Large";
        case 415: return "415 Unsupported Media Type";
        case 422: return "422 Unprocessable Entity";
        case 429: return "429 Too Many Requests";
        case 500: return "500 Internal Server Error";
        case 501: return "501 Not Implemented";
        default: return "503 Service Unavailable";
    }
}

static void common_headers(httpd_req_t* req, bool api) {
    httpd_resp_set_hdr(req, "Content-Security-Policy", kCsp);
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
    httpd_resp_set_hdr(req, "Referrer-Policy", "no-referrer");
    httpd_resp_set_hdr(req, "Cache-Control", api ? "no-store" : "no-cache");
}

static void read_request(httpd_req_t* req, gc::HttpRequest& r) {
    switch (req->method) {
        case HTTP_GET: r.method = "GET"; break;
        case HTTP_POST: r.method = "POST"; break;
        case HTTP_PUT: r.method = "PUT"; break;
        case HTTP_DELETE: r.method = "DELETE"; break;
        default: r.method = "OTHER"; break;
    }
    std::string uri(req->uri);
    size_t q = uri.find('?');
    r.path = uri.substr(0, q);
    if (q != std::string::npos) r.query = uri.substr(q + 1);
    size_t alen = httpd_req_get_hdr_value_len(req, "Authorization");
    if (alen > 0 && alen < 128) {
        char buf[128];
        if (httpd_req_get_hdr_value_str(req, "Authorization", buf, sizeof buf) == ESP_OK) r.authorization = buf;
    }
    auto header = [req](const char* name, size_t max, std::string& out) {
        size_t len = httpd_req_get_hdr_value_len(req, name);
        if (len == 0 || len >= max) return;
        out.resize(len + 1);
        if (httpd_req_get_hdr_value_str(req, name, &out[0], len + 1) == ESP_OK) out.resize(len);
        else out.clear();
    };
    header("Content-Type", 64, r.content_type);
    header("Origin", 128, r.origin);
    header("Host", 128, r.host);
    header("X-Image-SHA256", 72, r.image_sha256);
}

static esp_err_t send_response(httpd_req_t* req, const gc::HttpResponse& resp) {
    char retry[12];
    httpd_resp_set_status(req, status_line(resp.status));
    httpd_resp_set_type(req, resp.content_type.c_str());
    common_headers(req, true);
    if (resp.retry_after_s) {
        snprintf(retry, sizeof retry, "%u", static_cast<unsigned>(resp.retry_after_s));
        httpd_resp_set_hdr(req, "Retry-After", retry);
    }
    return httpd_resp_send(req, resp.body.data(), static_cast<ssize_t>(resp.body.size()));
}

static esp_err_t api_handler(httpd_req_t* req) {
    gc::HttpRequest r;
    read_request(req, r);
    gc::HttpResponse resp;
    if (r.path == gc::ApiRouter::kOtaPath) {
        resp = gc::ApiRouter::error(404, "not_found");  // served by ota_handler; never buffered here
    } else if (req->content_len > std::min(gc::ApiRouter::body_limit(r.method, r.path), gc::ApiRouter::kMaxBody)) {
        resp = gc::ApiRouter::error(413, "payload_too_large");  // before reading anything
    } else {
        r.body.resize(req->content_len);
        size_t got = 0;
        int timeouts = 0;
        // A stalled or trickling client must not hold the single server task: give up after two
        // receive timeouts (recv_wait_timeout each) or 10 s for the whole body, and drop the connection.
        const int64_t deadline_us = esp_timer_get_time() + 10 * 1000000LL;
        while (got < req->content_len) {
            if (esp_timer_get_time() > deadline_us) return ESP_FAIL;
            int n = httpd_req_recv(req, &r.body[got], req->content_len - got);
            if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 2) continue;
            if (n <= 0) return ESP_FAIL;
            got += static_cast<size_t>(n);
        }
        resp = s_net.api->handle(r);
    }
    return send_response(req, resp);
}

// ---------------------------------------------------------------- firmware update (ADR-032)
// Writes the inactive slot with sequential erase (no multi-second erase of the whole slot up front).
class EspOtaWriter : public gc::OtaWriter {
public:
    bool begin(size_t size, std::string& err) override {
        part_ = esp_ota_get_next_update_partition(nullptr);
        if (!part_) { err = "no_update_partition"; return false; }
        if (size > part_->size) { err = "too_large"; return false; }
        esp_err_t e = esp_ota_begin(part_, OTA_WITH_SEQUENTIAL_WRITES, &h_);
        if (e != ESP_OK) { err = esp_err_to_name(e); return false; }
        open_ = true;
        return true;
    }
    bool write(const uint8_t* data, size_t len, std::string& err) override {
        esp_err_t e = esp_ota_write(h_, data, len);
        if (e != ESP_OK) { err = esp_err_to_name(e); return false; }
        return true;
    }
    bool finish(std::string& version, std::string& err) override {
        esp_err_t e = esp_ota_end(h_);  // verifies the image (format, chip, checksum, appended SHA-256)
        open_ = false;
        if (e != ESP_OK) { err = esp_err_to_name(e); return false; }
        esp_app_desc_t d = {};
        e = esp_ota_get_partition_description(part_, &d);
        if (e != ESP_OK) { err = esp_err_to_name(e); return false; }
        if (std::strncmp(d.project_name, esp_app_get_description()->project_name, sizeof d.project_name) != 0) {
            err = "project_mismatch";
            return false;
        }
        version.assign(d.version, strnlen(d.version, sizeof d.version));
        return true;
    }
    bool activate(std::string& err) override {
        esp_err_t e = esp_ota_set_boot_partition(part_);
        if (e != ESP_OK) { err = esp_err_to_name(e); return false; }
        return true;
    }
    void abort() override {
        if (open_) esp_ota_abort(h_);
        open_ = false;
    }
    void pause(uint32_t ms) override { vTaskDelay(pdMS_TO_TICKS(ms)); }

private:
    const esp_partition_t* part_ = nullptr;
    esp_ota_handle_t h_ = 0;
    bool open_ = false;
};

static esp_err_t ota_handler(httpd_req_t* req) {
    gc::HttpRequest r;
    read_request(req, r);
    int timeouts = 0;
    gc::HttpResponse resp = s_net.api->ota_upload(r, req->content_len, [req, &timeouts](uint8_t* buf, size_t max) {
        int n = httpd_req_recv(req, reinterpret_cast<char*>(buf), max);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) return ++timeouts > 3 ? -1 : 0;
        timeouts = 0;
        return n > 0 ? n : -1;
    });
    return send_response(req, resp);
}

static void ota_restart_cb(void*) {
    ESP_LOGW(TAG, "restarting into the new firmware image");
    esp_restart();  // shutdown handler switches the relays off first
}

// Trial boot after an update: confirm the image once it is healthy, otherwise roll back (bootloader rollback).
struct OtaTrial {
    bool pending = false;
    bool done = false;
};
static OtaTrial s_ota;

static void ota_trial_check(App& a, uint64_t now) {
    if (!s_ota.pending || s_ota.done) return;
    auto snap = a.engine.snapshot();
    const gc::OtaHealthInput in =
        gc::ota_health_input(snap.get(), now, a.board.relays_ok, a.board.nvs_ok, s_net.http != nullptr);
    gc::OtaVerdict v = gc::ota_health(in, CONFIG_GC_OTA_CONFIRM_AFTER_S * 1000ull, CONFIG_GC_OTA_CONFIRM_DEADLINE_S * 1000ull);
    if (v == gc::OtaVerdict::Wait) return;
    s_ota.done = true;
    const char* ver = esp_app_get_description()->version;
    if (v == gc::OtaVerdict::Valid) {
        esp_err_t e = esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "firmware %s confirmed after trial boot: %s", ver, esp_err_to_name(e));
        a.log.add(gc::Event{0, now, a.board.clock.wall().utc, gc::EventType::Info, gc::Origin::System, 0, 0, 0,
                            "ota_confirmed", ver});
        return;
    }
    ESP_LOGE(TAG, "firmware %s failed its trial (relays=%d nvs=%d config=%d http=%d engine=%d) - rolling back", ver,
             in.relays_ok, in.storage_ok, in.config_ok, in.http_ok, in.engine_alive);
    a.log.add(gc::Event{0, now, a.board.clock.wall().utc, gc::EventType::Info, gc::Origin::System, 0, 0, 0,
                        "ota_rollback", ver});
    vTaskDelay(pdMS_TO_TICKS(200));  // let the history writer see the event
    esp_ota_mark_app_invalid_rollback_and_reboot();
}

static void ota_diag(cJSON* o) {
    cJSON* j = cJSON_AddObjectToObject(o, "ota");
    const esp_partition_t* run = esp_ota_get_running_partition();
    const esp_partition_t* next = esp_ota_get_next_update_partition(nullptr);
    gc::jadd_str(j, "image", std::string(kImageMarker + 14, sizeof kImageMarker - 16));
    gc::jadd_str(j, "running_partition", run ? run->label : "");
    gc::jadd_str(j, "running_version", esp_app_get_description()->version);
    gc::jadd_bool(j, "pending_verify", s_ota.pending && !s_ota.done);
    gc::jadd_str(j, "next_partition", next ? next->label : "");
    gc::jadd_int(j, "max_image_bytes", next ? static_cast<int64_t>(next->size) : 0);
    const esp_partition_t* bad = esp_ota_get_last_invalid_partition();
    esp_app_desc_t d = {};
    if (bad && esp_ota_get_partition_description(bad, &d) == ESP_OK)
        gc::jadd_str(j, "last_rejected_version", std::string(d.version, strnlen(d.version, sizeof d.version)));
}

struct Asset {
    const char* uri;
    const uint8_t* start;
    const uint8_t* end;
    const char* type;
};

static esp_err_t asset_handler(httpd_req_t* req) {
    const Asset* a = static_cast<const Asset*>(req->user_ctx);
    httpd_resp_set_type(req, a->type);
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    common_headers(req, false);
    return httpd_resp_send(req, reinterpret_cast<const char*>(a->start), a->end - a->start);
}

static const Asset kAssets[] = {
    {"/", index_html_gz_start, index_html_gz_end, "text/html; charset=utf-8"},
    {"/index.html", index_html_gz_start, index_html_gz_end, "text/html; charset=utf-8"},
    {"/app.js", app_js_gz_start, app_js_gz_end, "text/javascript; charset=utf-8"},
    {"/i18n.js", i18n_js_gz_start, i18n_js_gz_end, "text/javascript; charset=utf-8"},
    {"/app.css", app_css_gz_start, app_css_gz_end, "text/css; charset=utf-8"},
};

static void http_start() {
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.server_port = CONFIG_GC_HTTP_PORT;
    c.stack_size = 10240;  // PBKDF2 + cJSON
    c.max_uri_handlers = 16;
    c.max_open_sockets = 6;
    c.lru_purge_enable = true;
    c.recv_wait_timeout = 5;
    c.send_wait_timeout = 5;
    c.task_priority = 5;
    c.uri_match_fn = httpd_uri_match_wildcard;
    if (httpd_start(&s_net.http, &c) != ESP_OK) {
        ESP_LOGE(TAG, "http server start failed");
        return;
    }
    for (const Asset& a : kAssets) {
        httpd_uri_t u = {};
        u.uri = a.uri;
        u.method = HTTP_GET;
        u.handler = asset_handler;
        u.user_ctx = const_cast<Asset*>(&a);
        httpd_register_uri_handler(s_net.http, &u);
    }
    {
        // Registered before /api/*: handlers are matched in registration order.
        httpd_uri_t u = {};
        u.uri = gc::ApiRouter::kOtaPath;
        u.method = HTTP_POST;
        u.handler = ota_handler;
        httpd_register_uri_handler(s_net.http, &u);
    }
    for (httpd_method_t m : {HTTP_GET, HTTP_POST, HTTP_PUT, HTTP_DELETE}) {
        httpd_uri_t u = {};
        u.uri = "/api/*";
        u.method = m;
        u.handler = api_handler;
        httpd_register_uri_handler(s_net.http, &u);
    }
    ESP_LOGI(TAG, "http server on port %d", CONFIG_GC_HTTP_PORT);
}

// ---------------------------------------------------------------- SNTP / persistence / MQTT poll task
static void on_sntp(struct timeval*) {
    s_net.app->board.clock.set_valid(true);
    s_net.sntp_synced = true;
    s_net.rtc_write = true;  // performed by the service task, not in the lwIP context
}

static void service_task(void*) {
    uint64_t last_rtc = 0, last_flow = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(100));
        {
            std::string pending, power, usage;
            bool write = false, write_power = false, write_usage = false;
            {
                std::lock_guard<std::mutex> lk(s_net.persist_mu);
                if (s_net.sched_dirty) {
                    pending.swap(s_net.sched_pending);
                    s_net.sched_dirty = false;
                    write = true;
                }
                if (s_net.power_dirty) {
                    power.swap(s_net.power_pending);
                    s_net.power_dirty = false;
                    write_power = true;
                }
                if (s_net.usage_dirty) {
                    usage.swap(s_net.usage_pending);
                    s_net.usage_dirty = false;
                    write_usage = true;
                }
            }
            // The power-loss record first: a disarm must reach flash before anything less important.
            if (write_power && !s_net.app->kv.set("pl_state", power)) ESP_LOGW(TAG, "power-loss record not saved");
            if (write) s_net.app->kv.set("sched_fired", pending);
            if (write_usage && !s_net.app->kv.set("op_counters", usage)) ESP_LOGW(TAG, "usage counters not saved");
        }
        uint64_t now = mono_ms();
        if (s_net.rtc_write.exchange(false) || (s_net.sntp_synced && now - last_rtc > 6ull * 3600 * 1000)) {
            struct timeval tv;
            gettimeofday(&tv, nullptr);
            if (s_net.app->board.rtc_present) {
                esp_err_t e = s_net.app->board.rtc.write(tv.tv_sec);
                ESP_LOGI(TAG, "rtc updated from sntp: %s", esp_err_to_name(e));
            }
            last_rtc = now;
        }
        if (s_net.app->history_ok) s_net.app->history.pump(8);
        // The hardware counts: when this task is late, only the measuring window gets longer.
        if (now - last_flow >= gc::FlowMeter::kPeriodMs) {
            last_flow = now;
            s_net.app->flow.step(now, s_net.app->board.clock.wall());
        }
        ota_trial_check(*s_net.app, now);
        if (s_net.mqtt_restart.exchange(false)) mqtt_start(s_net.app->engine.snapshot()->config->mqtt);
        {
            std::lock_guard<std::mutex> lk(s_net.mqtt_mu);
            if (s_net.bridge) s_net.bridge->poll(now);  // only queues publishes
            s_transport.drain(s_net.mqtt);              // bridge mutex not held here
        }
    }
}

void net_schedule_persist(const std::string& s) {
    std::lock_guard<std::mutex> lk(s_net.persist_mu);
    s_net.sched_pending = s;
    s_net.sched_dirty = true;
}

void net_power_persist(const std::string& s) {
    std::lock_guard<std::mutex> lk(s_net.persist_mu);
    s_net.power_pending = s;
    s_net.power_dirty = true;
}

void net_usage_persist(const std::string& s) {
    std::lock_guard<std::mutex> lk(s_net.persist_mu);
    s_net.usage_pending = s;
    s_net.usage_dirty = true;
}

gc::DisplayNet net_display_info() {
    static gc::DisplayNet n;  // display task only
    const EthStatus es = eth_status();
    const WifiStatus ws = wifi_status();
    n.link = es.has_ip ? "LAN" : ws.has_ip ? "Wi-Fi" : "";
    n.ip = es.has_ip ? es.ip : ws.has_ip ? ws.ip : "";
    std::unique_lock<std::mutex> lk(s_net.mqtt_mu, std::try_to_lock);
    if (lk) {  // otherwise a reconnection is under way: the last state stays
        n.mqtt_enabled = s_net.bridge != nullptr;
        n.mqtt_connected = s_net.bridge && s_net.bridge->stats().connected;
    }
    return n;
}

std::string net_firmware_version() { return esp_app_get_description()->version; }

void net_start(App& a) {
    s_net.app = &a;
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_ETH);
    char id[16];
    snprintf(id, sizeof id, "gc-%02x%02x%02x", mac[3], mac[4], mac[5]);
    s_net.info.device_id = id;
    s_net.info.fw_version = esp_app_get_description()->version;
    // Reproducible builds carry no date/time: identify the build by its ELF SHA-256 (matches dist/manifest).
    char elf_sha[17] = {};
    esp_app_get_elf_sha256(elf_sha, sizeof elf_sha);
    s_net.info.build = std::string("elf:") + elf_sha;
    s_net.info.board = "waveshare-esp32-s3-eth-8di-8ro";
    s_net.info.simulated = false;
#if CONFIG_GC_BENCH_FAULT_INJECT
    s_net.info.hw_status = "BENCH_TEST";  // ADR-036: bench test image with fault injection, never a release
#else
    // ADR-037: a passed HIL report covering this build version (computed at configure time from docs/hil-reports).
    s_net.info.hil_report = GC_HIL_REPORT;
    s_net.info.hw_status = s_net.info.hil_report.empty() ? "UNVERIFIED_HARDWARE" : "HIL_VALIDATED";
#endif

    s_net.auth.reset(new gc::Auth(a.kv, a.board.rng));
    s_net.auth->init(mono_ms());
    if (!s_net.auth->has_password()) {
        // Only on the local USB console; never sent over the network.
        ESP_LOGW(TAG, "*** SETUP CODE: %s (valid 30 min) - open the web UI and set the admin password ***",
                 s_net.auth->setup_code().c_str());
    }

    gc::ApiHooks hooks;
    hooks.persist_config = [&a](const std::string& p, uint32_t rev) { return a.store.save(p, rev); };
    hooks.config_applied = [](const gc::Config& before, const gc::Config& after) {
        const gc::MqttCfg &x = before.mqtt, &y = after.mqtt;
        if (x.enabled != y.enabled || x.host != y.host || x.port != y.port || x.username != y.username ||
            x.client_id != y.client_id || x.base_topic != y.base_topic || x.discovery != y.discovery ||
            x.discovery_prefix != y.discovery_prefix || x.allow_arm != y.allow_arm)
            s_net.mqtt_restart = true;
        rs485_configure(after);
        s_net.app->flow.configure(after.flow);
    };
    hooks.flow = &a.flow;
    hooks.rs485 = rs485_manager(a.board.clock);
    hooks.sensors = sensor_monitor();
    hooks.set_mqtt_password = [&a](const std::string& pw) {
        bool ok = pw.empty() ? a.kv.erase("mqtt_pw") : a.kv.set("mqtt_pw", pw);
        s_net.mqtt_restart = true;
        return ok;
    };
    hooks.mqtt_password_set = [&a] {
        std::string s;
        return a.kv.get("mqtt_pw", s) && !s.empty();
    };
    hooks.set_wifi_password = [&a](const std::string& pw) { return pw.empty() ? a.kv.erase("wifi_pw") : a.kv.set("wifi_pw", pw); };
    hooks.wifi_password_set = [&a] {
        std::string s;
        return a.kv.get("wifi_pw", s) && !s.empty();
    };
    if (a.history_ok)
        hooks.history_query = [&a](uint32_t after, uint32_t before, size_t limit, bool tail) {
            return a.history.query(after, before, limit, tail);
        };
    hooks.signals_status = [](cJSON* o) {
        if (gc::SignalRunner* r = signals_runner()) gc::add_signal_status(o, r->status(), false);
    };
    hooks.signals_test = [] {
        if (gc::SignalRunner* r = signals_runner()) r->request_test();
    };
    hooks.display = [] { return display_runner(); };
#if CONFIG_GC_BENCH_FAULT_INJECT
    hooks.bench_i2c_fault = [&a](uint32_t ms) -> std::string { return bench_i2c_fault(a.board, ms); };
#endif
    hooks.diagnostics = [&a](cJSON* o) {
        gc::HistoryStats hs = a.history.stats();
        cJSON* hj = cJSON_AddObjectToObject(o, "history");
        gc::jadd_bool(hj, "persistent", hs.mounted);
        gc::jadd_int(hj, "capacity_events", static_cast<int64_t>(hs.capacity_records));
        gc::jadd_int(hj, "oldest_seq", hs.oldest_seq);
        gc::jadd_int(hj, "newest_seq", hs.newest_seq);
        gc::jadd_int(hj, "queued", hs.queued);
        gc::jadd_int(hj, "dropped", hs.dropped);
        gc::jadd_int(hj, "write_errors", hs.write_errors);
        gc::jadd_int(hj, "torn_records", hs.skipped_records);
        cJSON* m = cJSON_AddObjectToObject(o, "memory");
        gc::jadd_int(m, "heap_free", esp_get_free_heap_size());
        gc::jadd_int(m, "heap_min_free", esp_get_minimum_free_heap_size());
        gc::jadd_int(m, "alloc_failures", alloc_failures());
        gc::jadd_int(m, "largest_block", static_cast<int64_t>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
        gc::jadd_int(m, "rs485_stack_min_free", rs485_stack_free());
        gc::jadd_int(m, "display_stack_min_free", display_stack_free());
        cJSON* h = cJSON_AddObjectToObject(o, "hardware");
        gc::jadd_bool(h, "relays_ok", a.board.relays_ok);
        gc::jadd_int(h, "tca9554_errors", a.board.relays.error_count());
        gc::jadd_int(h, "tca9554_reinit", a.board.relays.reinit_count());
        gc::jadd_bool(h, "inputs_ok", a.board.inputs_ok);
        gc::jadd_bool(h, "rtc_present", a.board.rtc_present);
        gc::jadd_bool(h, "rtc_valid_at_boot", a.board.rtc_valid);
        gc::jadd_bool(h, "nvs_ok", a.board.nvs_ok);
        gc::jadd_bool(h, "sntp_synced", s_net.sntp_synced.load());
        gc::jadd_bool(h, "status_led_ok", a.board.signals.led_ok());
        gc::jadd_bool(h, "buzzer_ok", a.board.signals.buzzer_ok());
        gc::jadd_int(h, "signal_errors", a.board.signals.errors());
        EthStatus es = eth_status();
        cJSON* n = cJSON_AddObjectToObject(o, "network");
        gc::jadd_bool(n, "link_up", es.link_up);
        gc::jadd_bool(n, "has_ip", es.has_ip);
        gc::jadd_str(n, "ip", es.ip);
        gc::jadd_str(n, "mac", es.mac);
        gc::jadd_int(n, "link_changes", es.link_changes);
        gc::jadd_str(n, "mode", a.engine.snapshot()->config->network.mode);
        WifiStatus ws = wifi_status();
        cJSON* w = cJSON_AddObjectToObject(n, "wifi");
        gc::jadd_bool(w, "started", ws.started);
        gc::jadd_bool(w, "connected", ws.connected);
        gc::jadd_bool(w, "has_ip", ws.has_ip);
        gc::jadd_str(w, "ip", ws.ip);
        gc::jadd_str(w, "ssid", ws.ssid);
        gc::jadd_int(w, "rssi_dbm", ws.rssi);
        gc::jadd_int(w, "channel", ws.channel);
        gc::jadd_int(w, "reconnects", ws.reconnects);
        gc::jadd_int(w, "last_reason", ws.last_reason);
        cJSON* p = cJSON_AddObjectToObject(m, "psram");
        gc::jadd_int(p, "size", static_cast<int64_t>(heap_caps_get_total_size(MALLOC_CAP_SPIRAM)));
        gc::jadd_int(p, "free", static_cast<int64_t>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
        gc::jadd_int(m, "internal_free", static_cast<int64_t>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
        gc::jadd_int(m, "internal_min_free", static_cast<int64_t>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));
        ota_diag(o);
        modbus_diag(o);
        cJSON* q = cJSON_AddObjectToObject(o, "mqtt");
        std::lock_guard<std::mutex> lk(s_net.mqtt_mu);
        gc::jadd_str(q, "state", s_net.mqtt_state);
        if (s_net.bridge) {
            gc::MqttStats st = s_net.bridge->stats();
            gc::jadd_bool(q, "connected", st.connected);
            gc::jadd_int(q, "connects", st.connects);
            gc::jadd_int(q, "commands", st.commands);
            gc::jadd_int(q, "rejected_retained", st.rejected_retained);
            gc::jadd_int(q, "rejected_dup", st.rejected_dup);
            gc::jadd_int(q, "rejected_window", st.rejected_window);
            gc::jadd_int(q, "rejected_stale", st.rejected_stale);
            gc::jadd_int(q, "rejected_invalid", st.rejected_invalid);
            gc::jadd_int(q, "outbox_full", s_transport.outbox_full.load());
            gc::jadd_int(q, "enqueue_failed", s_transport.enqueue_failed.load());
            gc::jadd_int(q, "outbox_deleted", s_transport.outbox_deleted.load());
            gc::jadd_int(q, "publish_lost", st.publish_lost);
            gc::jadd_int(q, "rejected_rate", st.rejected_rate);
            gc::jadd_int(q, "publish_failures", st.publish_failures);
            gc::jadd_int(q, "events_published", st.events_published);
            gc::jadd_int(q, "event_gaps", st.event_gaps);
        }
    };
    hooks.ota_writer = []() { return std::unique_ptr<gc::OtaWriter>(new EspOtaWriter()); };
    hooks.ota_max_size = []() {
        const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
        return p ? static_cast<size_t>(p->size) : static_cast<size_t>(0);
    };
    hooks.ota_restart = []() {
        static esp_timer_handle_t t = nullptr;
        if (!t) {
            esp_timer_create_args_t ta = {};
            ta.callback = ota_restart_cb;
            ta.name = "gc_ota_restart";
            if (esp_timer_create(&ta, &t) != ESP_OK) return false;
        }
        return esp_timer_start_once(t, 2000 * 1000) == ESP_OK;  // lets the HTTP response reach the browser
    };
    {
        esp_ota_img_states_t st;
        const esp_partition_t* run = esp_ota_get_running_partition();
        s_ota.pending = run && esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
        if (s_ota.pending)
            ESP_LOGW(TAG, "firmware %s on trial: confirmed after %d s if healthy, otherwise rolled back",
                     esp_app_get_description()->version, CONFIG_GC_OTA_CONFIRM_AFTER_S);
    }
    s_net.api.reset(new gc::ApiRouter(a.engine, a.log, *s_net.auth, s_net.info, a.inv, hooks));

    gc::ConfigPtr cfg = a.engine.snapshot()->config;
    auto report = [&a](const char* what, esp_err_t err) {
        ESP_LOGE(TAG, "%s start failed: %s (controller keeps running locally)", what, esp_err_to_name(err));
        gc::Command c;
        c.type = gc::CmdType::ReportAlarm;
        c.code = "network_init_failed";
        c.severity = gc::Severity::Warning;
        c.detail = std::string(what) + ": " + esp_err_to_name(err);
        a.engine.bus().post(c);
    };
    // Links (ADR-033): Ethernet, Wi-Fi or both. Either one is enough for HTTP, SNTP and MQTT.
    esp_err_t eth_e = ESP_ERR_NOT_SUPPORTED, wifi_e = ESP_ERR_NOT_SUPPORTED;
    if (gc::network_uses_ethernet(cfg->network)) {
        eth_e = eth_start(cfg->network.dhcp, &cfg->network);
        if (eth_e != ESP_OK) report("ethernet", eth_e);
    }
    if (gc::network_uses_wifi(cfg->network)) {
        std::string pw;
        a.kv.get("wifi_pw", pw);
        wifi_e = wifi_start(cfg->network.wifi_ssid, pw, cfg->network.hostname);
        if (wifi_e != ESP_OK) report("wifi", wifi_e);
        if (wifi_e == ESP_OK && eth_e == ESP_OK) eth_prefer_route();
    }
    esp_err_t e = (eth_e == ESP_OK || wifi_e == ESP_OK) ? ESP_OK : (eth_e != ESP_ERR_NOT_SUPPORTED ? eth_e : wifi_e);
    if (cfg->time.sntp_enabled && e == ESP_OK) {
        static std::string server;
        server = cfg->time.sntp_server;
        esp_sntp_config_t sc = ESP_NETIF_SNTP_DEFAULT_CONFIG(server.c_str());
        sc.sync_cb = on_sntp;
        esp_netif_sntp_init(&sc);
    }
    if (e == ESP_OK) http_start();
    xTaskCreate(service_task, "gc_service", 6144, nullptr, 3, nullptr);
    if (e == ESP_OK) mqtt_start(cfg->mqtt);
}

}  // namespace gcp
