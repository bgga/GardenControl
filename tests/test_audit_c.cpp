// Regression tests for the audit of 0.6.0-rc.6 (docs/AUDIT_0.6.0-rc.6.md), stage 2: F-2, F-3, F-10 and F-12.
#include <atomic>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "cJSON.h"
#include "engine_rig.hpp"
#include "gc/ota.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;
using namespace gctest;

namespace {

StatusSnapshot snapshot(Rig& r) {
    StatusSnapshot s;
    r.ctl->fill(s, r.clock.mono_ms(), r.clock.wall());
    return s;
}

// The reason of every finished program run, in order.
std::string finished(const Rig& r) {
    std::string out;
    for (const Event& e : r.log.since(0, 100000))
        if (e.type == EventType::ProgramFinished) out += (out.empty() ? "" : ",") + e.code;
    return out;
}

// cJSON allocations above a size fail while `fail_big` is set: heap exhausted by one large buffer.
std::atomic<bool> fail_big{false};
void* limited_malloc(size_t n) { return fail_big && n > 1500 ? nullptr : std::malloc(n); }

}  // namespace

TEST("audit F-2: watering during the trial boot of a healthy image does not roll it back") {
    Rig r;
    r.run_ms(20000);
    CHECK(r.arm().err == Err::Ok);
    CHECK(r.start_zone(1, 300).err == Err::Ok);
    OtaVerdict v = OtaVerdict::Wait;
    while (v == OtaVerdict::Wait && r.clock.mono_ms() < 200000) {
        r.run_ms(100);
        const StatusSnapshot s = snapshot(r);
        v = ota_health(ota_health_input(&s, r.clock.mono_ms(), true, true, true), 60000, 180000);
    }
    CHECK(v == OtaVerdict::Valid);
    CHECK_EQ(r.clock.mono_ms(), 60000u);
    CHECK(r.on(1));
}

TEST("audit F-2: a broken image still fails its trial") {
    Rig r;
    r.run_ms(1000);
    StatusSnapshot s = snapshot(r);
    const uint64_t now = r.clock.mono_ms();
    const auto healthy = [](const OtaHealthInput& in) { return ota_health(in, 0, 0) == OtaVerdict::Valid; };
    CHECK(healthy(ota_health_input(&s, now, true, true, true)));
    CHECK(!healthy(ota_health_input(nullptr, now, true, true, true)));   // the engine never published anything
    CHECK(!healthy(ota_health_input(&s, now, false, true, true)));       // relay expander not initialised
    CHECK(!healthy(ota_health_input(&s, now, true, false, true)));       // NVS unusable
    CHECK(!healthy(ota_health_input(&s, now, true, true, false)));       // web server not started
    CHECK(!healthy(ota_health_input(&s, now + 5000, true, true, true)));  // engine loop stopped
    // The engine publishes while the service task computes `now`: a snapshot from "the future" is a fresh one.
    CHECK(healthy(ota_health_input(&s, now - 1, true, true, true)));
    s.boot.config_corrupt = true;
    CHECK(!healthy(ota_health_input(&s, now, true, true, true)));
    s.boot.config_corrupt = false;
    s.outputs[0].state = OutState::Unknown;
    CHECK(!healthy(ota_health_input(&s, now, true, true, true)));
}

TEST("audit F-3: disarming cancels a re-arm that still waits for the inputs") {
    std::string nvs;
    Config c = base_config();
    c.revision = 5;
    c.power_loss.rearm = c.power_loss.resume = true;
    c.inputs[0].function = InputFunction::Stop;
    c.inputs[0].debounce_ms = 3000;
    for (const bool second_life : {false, true}) {
        FakeClock clock;
        clock.set_wall(kMonday0500Local);
        FakeOutputDriver local{"local", 8, false};
        FakeInputDriver di{8};
        SafeOutputs outs{{&local}};
        EventLog log{1024};
        Engine e{clock, outs, &di, log, 8};
        if (!nvs.empty()) CHECK(e.controller().import_power_state(nvs));
        e.set_power_persist([&](const std::string& s) { nvs = s; });
        BootInfo bi;
        bi.reset_reason = "poweron";
        bi.config_loaded = true;
        e.boot(std::make_shared<Config>(c), bi);
        const auto steps = [&](int n) {
            for (int i = 0; i < n; ++i) { clock.advance_ms(100); e.step(0); }
        };
        const auto mode = [&](Mode m) {
            Command x;
            x.type = CmdType::SetMode;
            x.mode = m;
            x.origin = Origin::Web;
            return e.controller().handle(x, clock.mono_ms(), clock.wall()).err;
        };
        if (!second_life) {
            steps(50);
            CHECK(mode(Mode::Auto) == Err::Ok);
            steps(5);
            CHECK(e.controller().mode() == Mode::Auto);
            continue;
        }
        steps(5);
        CHECK(e.snapshot()->rearm_pending);
        CHECK(mode(Mode::Disarmed) == Err::Ok);
        steps(200);  // past the input filter and the 12 s limit
        CHECK(e.controller().mode() == Mode::Disarmed);
    }
}

TEST("audit F-10: a program ends with an event also when its last zone is stopped before it starts") {
    Rig r;
    CHECK(r.arm().err == Err::Ok);
    CHECK(r.start_program(1).err == Err::Ok);
    r.run_ms(61000);  // zone 1 done, zone 2 waits in the pause
    CHECK(r.ctl->phase() == Phase::Gap);
    CHECK_EQ(r.stop_zone(2).value, 1u);
    r.run_ms(5000);
    CHECK_EQ(finished(r), std::string("stopped"));
}

TEST("audit F-10: one end per run when zones are stopped while the program waters") {
    Rig r;
    CHECK(r.arm().err == Err::Ok);
    CHECK(r.start_program(1).err == Err::Ok);
    r.run_ms(1000);
    CHECK_EQ(r.stop_zone(2).value, 1u);  // removed from the queue, zone 1 goes on
    CHECK_EQ(finished(r), std::string());
    r.run_ms(70000);
    CHECK_EQ(finished(r), std::string("completed"));
}

TEST("audit F-10: a program ends with an event when its last zone is skipped") {
    Rig r;
    CHECK(r.arm().err == Err::Ok);
    CHECK(r.start_program(1).err == Err::Ok);
    while (r.ctl->phase() != Phase::Gap) r.run_ms(100);
    r.local.fail_reads(true);  // the relay expander stops answering before zone 2 opens
    r.run_ms(5000);
    CHECK(r.count_events(EventType::ZoneStopped, "skipped_output_unavailable") == 1);
    CHECK_EQ(finished(r), std::string("skipped_output_unavailable"));
}

TEST("audit F-12: rate limited answers say when to try again") {
    EngineRig r;
    HttpResponse x;
    for (int i = 0; i < 40 && x.status != 429; ++i) x = r.post("/api/v1/zones/1/stop");
    CHECK_EQ(x.status, 429);
    CHECK(x.retry_after_s >= 1u);
}

TEST("audit F-12: a configuration of the largest stored size fits into the request") {
    EngineRig r;
    const std::string envelope = "{\"expected_revision\":4294967295,\"config\":}";
    CHECK(ApiRouter::body_limit("PUT", "/api/v1/config") >= static_cast<size_t>(kMaxConfigJson) + envelope.size());
}

TEST("audit F-12: a configuration that cannot be written down is refused, not stored as null") {
    cJSON_Hooks hooks{limited_malloc, std::free};
    cJSON_InitHooks(&hooks);
    {
        EngineRig r;
        const uint32_t rev = r.snap()->config->revision;
        Config next = *r.snap()->config;
        next.device_name = "Changed";
        const std::string body = "{\"expected_revision\":" + std::to_string(rev) + ",\"config\":" + config_to_json(next).dump() + "}";
        fail_big = true;
        const HttpResponse x = r.req("PUT", "/api/v1/config", body);
        fail_big = false;
        CHECK_EQ(x.status, 500);
        CHECK_EQ(r.snap()->config->revision, rev);
        std::string stored;
        uint32_t stored_rev = 0;
        CHECK(r.store.load(stored, stored_rev) == ConfigStore::Load::Empty);
        CHECK_EQ(r.req("PUT", "/api/v1/config", body).status, 200);
    }
    cJSON_InitHooks(nullptr);
}

TEST("audit F-12: a history page has no hole while events are being added") {
    struct Store {  // stands in for the flash history: receives every event in order
        std::mutex mu;
        std::vector<Event> all;
    } store;
    EngineRig r(base_config(), true, 16, [&](EngineRig& rig, ApiHooks& h) {
        rig.log.set_listener([&](const Event& e) {
            std::lock_guard<std::mutex> lk(store.mu);
            store.all.push_back(e);
        });
        h.history_query = [&](uint32_t after, uint32_t before, size_t limit, bool tail) {
            std::lock_guard<std::mutex> lk(store.mu);
            std::vector<Event> out;
            for (const Event& e : store.all)
                if (e.seq > after && e.seq < before) out.push_back(e);
            if (out.size() > limit) {
                if (tail) out.erase(out.begin(), out.end() - static_cast<std::ptrdiff_t>(limit));
                else out.resize(limit);
            }
            return out;
        };
    });
    std::atomic<bool> stop{false};
    std::thread writer([&] {
        while (!stop) {
            r.log.add(Event{0, 0, 0, EventType::Info, Origin::System, 0, 0, 0, "x", ""});
            std::this_thread::sleep_for(std::chrono::microseconds(20));
        }
    });
    int holes = 0, pages = 0;
    for (int i = 0; i < 1500; ++i) {
        const uint32_t last = r.log.last_seq();
        const std::string q = i % 2 ? "?limit=40" : "?limit=40&since=" + std::to_string(last > 30 ? last - 30 : 0);
        Json j = Json::parse(r.get("/api/v1/history" + q).body);
        int64_t prev = 0;
        const cJSON* e = nullptr;
        cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(j.get(), "events")) {
            const int64_t seq = static_cast<int64_t>(cJSON_GetObjectItemCaseSensitive(e, "seq")->valuedouble);
            if (prev && seq != prev + 1) ++holes;
            prev = seq;
        }
        ++pages;
    }
    stop = true;
    writer.join();
    CHECK_EQ(holes, 0);
    CHECK_EQ(pages, 1500);
}
