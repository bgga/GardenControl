// Engine running on a background thread with fake time, plus API/auth/MQTT plumbing.
#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <thread>

#include "gc/api.hpp"
#include "gc/auth.hpp"
#include "gc/engine.hpp"
#include "gc/storage.hpp"
#include "rig.hpp"

namespace gctest {

struct EngineRig {
    gc::FakeClock clock;
    gc::FakeOutputDriver local{"local", 8, false};
    gc::FakeInputDriver di{8};
    gc::SafeOutputs outs{{&local}};
    gc::EventLog log;
    gc::Engine engine{clock, outs, &di, log, 8};
    gc::MemKv auth_kv;
    gc::MemKv cfg_kv;
    gc::ConfigStore store{cfg_kv};
    gc::SeqRandom rng;
    gc::Auth auth{auth_kv, rng, 1000};
    gc::DeviceInfo info;
    gc::Inventory inv;
    std::unique_ptr<gc::ApiRouter> api;
    std::atomic<bool> run{true};
    std::atomic<bool> stepped{false};
    std::thread th;
    std::string token;

    // `setup` runs before the engine boots (e.g. to continue event numbering or add API hooks).
    explicit EngineRig(gc::Config c = base_config(), bool with_password = true, size_t log_capacity = 512,
                       std::function<void(EngineRig&, gc::ApiHooks&)> setup = nullptr)
        : log(log_capacity) {
        clock.set_wall(kMonday0500Local);
        info.device_id = "gc-test01";
        info.fw_version = "0.0.0-test";
        info.board = "test";
        info.simulated = true;
        gc::ApiHooks hooks;
        hooks.persist_config = [this](const std::string& p, uint32_t rev) { return store.save(p, rev); };
        if (setup) setup(*this, hooks);
        gc::BootInfo bi;
        bi.boot_id = "0011223344556677";
        engine.boot(std::make_shared<gc::Config>(c), bi);
        inv = engine.controller().inventory();
        auth.init(clock.mono_ms());
        api.reset(new gc::ApiRouter(engine, log, auth, info, inv, hooks));
        th = std::thread([this] {
            while (run) {
                engine.step(2);
                stepped = true;
            }
        });
        // The first step may log events. Wait for it, so that they never land in the middle of a test.
        while (!stepped) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (with_password) {
            gc::HttpResponse r = post("/api/v1/auth/setup",
                                      "{\"code\":\"" + auth.setup_code() + "\",\"password\":\"correct horse battery\"}",
                                      false);
            gc::Json j = gc::Json::parse(r.body);
            const cJSON* t = j ? cJSON_GetObjectItemCaseSensitive(j.get(), "token") : nullptr;
            if (cJSON_IsString(t)) token = t->valuestring;
        }
    }
    ~EngineRig() {
        run = false;
        th.join();
    }

    gc::HttpResponse req(const char* method, const std::string& path, const std::string& body = "", bool authz = true) {
        gc::HttpRequest r;
        r.method = method;
        size_t q = path.find('?');
        r.path = path.substr(0, q);
        if (q != std::string::npos) r.query = path.substr(q + 1);
        r.body = body;
        if (!body.empty()) r.content_type = "application/json";
        if (authz) r.authorization = "Bearer " + token;
        return api->handle(r);
    }
    gc::HttpResponse get(const std::string& p, bool authz = true) { return req("GET", p, "", authz); }
    gc::HttpResponse post(const std::string& p, const std::string& b = "{}", bool authz = true) {
        return req("POST", p, b, authz);
    }

    // Lets the engine thread process timers after a fake-time jump.
    void advance(uint64_t ms) {
        clock.advance_ms(ms);
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    std::shared_ptr<const gc::StatusSnapshot> snap() {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return engine.snapshot();
    }
};

inline std::string jstr(const std::string& body, const char* key) {
    gc::Json j = gc::Json::parse(body);
    if (!j) return "";
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(j.get(), key);
    if (cJSON_IsString(v)) return v->valuestring;
    if (cJSON_IsNumber(v)) return std::to_string(static_cast<long long>(v->valuedouble));
    if (cJSON_IsBool(v)) return cJSON_IsTrue(v) ? "true" : "false";
    if (cJSON_IsNull(v)) return "null";
    return "";
}

}  // namespace gctest
