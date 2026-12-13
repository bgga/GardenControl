// Bench test image (ADR-036): POST bench/i2c_fault exists only with the hook, needs a password session and a
// bounded duration, and is announced in GET info caps.
#include <string>
#include <vector>

#include "engine_rig.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;
using namespace gctest;

TEST("bench: i2c_fault is absent without the hook (release images)") {
    EngineRig r;
    CHECK_EQ(r.post("/api/v1/bench/i2c_fault", "{\"duration_ms\":1000}").status, 404);
    CHECK(r.get("/api/v1/info").body.find("bench_i2c_fault") == std::string::npos);
}

TEST("bench: i2c_fault needs a password session and a duration of 100-60000 ms") {
    std::vector<uint32_t> calls;
    std::string answer;
    EngineRig r(base_config(), true, 512, [&](EngineRig&, ApiHooks& h) {
        h.bench_i2c_fault = [&](uint32_t ms) {
            calls.push_back(ms);
            return answer;
        };
    });
    CHECK(r.get("/api/v1/info").body.find("bench_i2c_fault") != std::string::npos);
    CHECK_EQ(r.post("/api/v1/bench/i2c_fault", "{\"duration_ms\":1000}", false).status, 401);
    HttpResponse cr = r.post("/api/v1/auth/tokens", "{\"name\":\"server\",\"firmware\":true}");
    CHECK_EQ(cr.status, 200);
    std::string tok = jstr(cr.body, "token");
    HttpRequest q;
    q.method = "POST";
    q.path = "/api/v1/bench/i2c_fault";
    q.body = "{\"duration_ms\":1000}";
    q.content_type = "application/json";
    q.authorization = "Bearer " + tok;
    CHECK_EQ(r.api->handle(q).status, 403);  // even a token with the firmware permission
    CHECK_EQ(r.post("/api/v1/bench/i2c_fault", "{\"duration_ms\":99}").status, 400);
    CHECK_EQ(r.post("/api/v1/bench/i2c_fault", "{\"duration_ms\":60001}").status, 400);
    CHECK_EQ(r.post("/api/v1/bench/i2c_fault", "{}").status, 400);
    CHECK(calls.empty());
    CHECK_EQ(r.post("/api/v1/bench/i2c_fault", "{\"duration_ms\":5000}").status, 200);
    CHECK_EQ(calls.size(), 1u);
    CHECK_EQ(calls[0], 5000u);
    answer = "fault_active";
    HttpResponse busy = r.post("/api/v1/bench/i2c_fault", "{\"duration_ms\":5000}");
    CHECK_EQ(busy.status, 409);
    CHECK(busy.body.find("fault_active") != std::string::npos);
}
