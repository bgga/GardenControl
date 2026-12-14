#include "engine_rig.hpp"
#include "testing.hpp"

using namespace gc;
using gctest::EngineRig;
using gctest::jstr;

TEST("auth: setup code, weak password, single use") {
    EngineRig r(gctest::base_config(), false);
    CHECK_EQ(jstr(r.get("/api/v1/info", false).body, "password_set"), std::string("false"));
    CHECK_EQ(jstr(r.get("/api/v1/info", false).body, "setup_active"), std::string("true"));
    CHECK_EQ(r.get("/api/v1/status").status, 401);
    std::string code = r.auth.setup_code();
    REQUIRE(code.size() == 11u);
    CHECK_EQ(r.post("/api/v1/auth/setup", "{\"code\":\"AAAAA-AAAAA\",\"password\":\"correct horse battery\"}", false).status, 401);
    CHECK_EQ(r.post("/api/v1/auth/setup", "{\"code\":\"" + code + "\",\"password\":\"short\"}", false).status, 422);
    HttpResponse ok = r.post("/api/v1/auth/setup", "{\"code\":\"" + code + "\",\"password\":\"correct horse battery\"}", false);
    REQUIRE(ok.status == 200);
    r.token = jstr(ok.body, "token");
    CHECK_EQ(r.token.size(), 64u);
    CHECK_EQ(r.get("/api/v1/status").status, 200);
    CHECK_EQ(r.post("/api/v1/auth/setup", "{\"code\":\"" + code + "\",\"password\":\"another password\"}", false).status, 403);
    // Credential persisted in a form that does not contain the password.
    std::string rec;
    REQUIRE(r.auth_kv.get("auth", rec));
    CHECK(rec.find("correct horse") == std::string::npos);
    CHECK(rec.compare(0, 3, "v1:") == 0);
}

TEST("auth: setup attempts limited and window expires") {
    MemKv kv;
    SeqRandom rng;
    Auth a(kv, rng, 1000);
    a.init(0);
    std::string tok;
    for (int i = 0; i < 5; ++i) CHECK(a.setup("WRONG-CODE0", "correct horse battery", 1000, tok) == Err::Unauthorized);
    CHECK(a.setup(a.setup_code(), "correct horse battery", 1000, tok) == Err::StaleCommand);
    Auth b(kv, rng, 1000);
    b.init(0);
    CHECK(b.setup(b.setup_code(), "correct horse battery", Auth::kSetupWindowMs + 1, tok) == Err::StaleCommand);
}

TEST("auth: login, backoff, logout, sessions expire, password change revokes") {
    EngineRig r;
    REQUIRE(!r.token.empty());
    for (int i = 0; i < 5; ++i) CHECK_EQ(r.post("/api/v1/auth/login", "{\"password\":\"wrong password!\"}", false).status, 401);
    HttpResponse lim = r.post("/api/v1/auth/login", "{\"password\":\"correct horse battery\"}", false);
    CHECK_EQ(lim.status, 429);
    CHECK(lim.retry_after_s >= 1u);
    r.advance(2000);
    HttpResponse in = r.post("/api/v1/auth/login", "{\"password\":\"correct horse battery\"}", false);
    REQUIRE(in.status == 200);
    std::string t2 = jstr(in.body, "token");
    CHECK(r.auth.check(t2, r.clock.mono_ms()));
    r.post("/api/v1/auth/logout", "{}", false);  // without token: no effect
    CHECK(r.auth.check(t2, r.clock.mono_ms()));
    r.auth.logout(t2);
    CHECK(!r.auth.check(t2, r.clock.mono_ms()));
    // Idle expiry.
    r.advance(Auth::kIdleMs + 1000);
    CHECK_EQ(r.get("/api/v1/status").status, 401);
    in = r.post("/api/v1/auth/login", "{\"password\":\"correct horse battery\"}", false);
    REQUIRE(in.status == 200);
    r.token = jstr(in.body, "token");
    HttpResponse pw = r.post("/api/v1/auth/password", "{\"current\":\"correct horse battery\",\"new\":\"new long password\"}");
    REQUIRE(pw.status == 200);
    CHECK_EQ(r.get("/api/v1/status").status, 401);  // old token revoked
    r.token = jstr(pw.body, "token");
    CHECK_EQ(r.get("/api/v1/status").status, 200);
}

TEST("api: manual zone run, request id, duplicate replay, STOP ALL") {
    EngineRig r;
    CHECK_EQ(r.post("/api/v1/zones/1/start", "{\"duration_s\":30}").status, 400);  // request_id required
    HttpResponse dis = r.post("/api/v1/zones/1/start", "{\"duration_s\":30,\"request_id\":\"a1\"}");
    CHECK_EQ(dis.status, 409);
    CHECK_EQ(jstr(dis.body, "error"), std::string("disarmed"));
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 200);
    CHECK_EQ(r.post("/api/v1/zones/1/start", "{\"duration_s\":99999,\"request_id\":\"a2\"}").status, 422);
    HttpResponse st = r.post("/api/v1/zones/1/start", "{\"duration_s\":30,\"request_id\":\"a3\"}");
    CHECK_EQ(st.status, 200);
    HttpResponse dup = r.post("/api/v1/zones/1/start", "{\"duration_s\":30,\"request_id\":\"a3\"}");
    CHECK_EQ(dup.status, 200);
    CHECK_EQ(jstr(dup.body, "duplicate"), std::string("true"));
    r.advance(10);
    auto s = r.snap();
    CHECK(s->has_current);
    CHECK(r.local.physical() & 1u);
    HttpResponse status = r.get("/api/v1/status");
    CHECK(status.body.find("\"remaining_s\":30") != std::string::npos);
    CHECK(status.body.find("register_only") != std::string::npos);
    HttpResponse stop = r.post("/api/v1/stop");
    CHECK_EQ(stop.status, 200);
    CHECK_EQ(r.local.physical(), 0u);
    CHECK_EQ(jstr(r.get("/api/v1/status").body, "mode"), std::string("disarmed"));
}

TEST("api: config get/put with revision control and field errors") {
    EngineRig r;
    HttpResponse g = r.get("/api/v1/config");
    REQUIRE(g.status == 200);
    Json j = Json::parse(g.body);
    REQUIRE(j);
    const cJSON* cfg = cJSON_GetObjectItemCaseSensitive(j.get(), "config");
    REQUIRE(cJSON_IsObject(cfg));
    CHECK(g.body.find("\"password\"") == std::string::npos);  // only the mqtt_password_set flag
    std::string cfg_text = json_dump(cfg);
    // Stale revision.
    HttpResponse conflict = r.req("PUT", "/api/v1/config", "{\"expected_revision\":7,\"config\":" + cfg_text + "}");
    CHECK_EQ(conflict.status, 409);
    CHECK_EQ(jstr(conflict.body, "error"), std::string("revision_conflict"));
    // Duplicate output => 422 with field path.
    std::string bad = cfg_text;
    size_t p = bad.find("\"channel\":2");
    REQUIRE(p != std::string::npos);
    bad.replace(p, 11, "\"channel\":1");
    HttpResponse inv = r.req("PUT", "/api/v1/config", "{\"expected_revision\":0,\"config\":" + bad + "}");
    CHECK_EQ(inv.status, 422);
    CHECK(inv.body.find("\"fields\"") != std::string::npos);
    // Valid update.
    std::string good = cfg_text;
    size_t q = good.find("Zone 1");
    REQUIRE(q != std::string::npos);
    good.replace(q, 6, "Trawnik");
    HttpResponse ok = r.req("PUT", "/api/v1/config", "{\"expected_revision\":0,\"config\":" + good + "}");
    CHECK_EQ(ok.status, 200);
    CHECK_EQ(jstr(ok.body, "revision"), std::string("1"));
    CHECK_EQ(jstr(ok.body, "persisted"), std::string("true"));
    std::string payload;
    uint32_t rev = 0;
    CHECK(r.store.load(payload, rev) == ConfigStore::Load::Ok);
    CHECK_EQ(rev, 1u);
    CHECK(payload.find("Trawnik") != std::string::npos);
    // Busy while watering.
    r.post("/api/v1/arm", "{\"mode\":\"manual\"}");
    CHECK_EQ(r.post("/api/v1/zones/2/start", "{\"request_id\":\"b1\"}").status, 200);
    HttpResponse busy = r.req("PUT", "/api/v1/config", "{\"expected_revision\":1,\"config\":" + good + "}");
    CHECK_EQ(busy.status, 409);
    CHECK_EQ(jstr(busy.body, "error"), std::string("busy"));
    // Reset requires explicit confirmation.
    r.post("/api/v1/stop");
    CHECK_EQ(r.post("/api/v1/config/reset", "{\"expected_revision\":1}").status, 400);
    CHECK_EQ(r.post("/api/v1/config/reset", "{\"expected_revision\":1,\"confirm\":\"RESET\"}").status, 200);
    CHECK_EQ(r.snap()->config->zones.size(), 0u);
}

TEST("api: routing errors, body limits, rate limit, history") {
    EngineRig r;
    CHECK_EQ(r.get("/api/v1/nothing").status, 404);
    CHECK_EQ(r.get("/api/v1/zones/1/start").status, 404);
    CHECK_EQ(r.req("DELETE", "/api/v1/status").status, 405);
    CHECK_EQ(r.get("/other").status, 404);
    CHECK_EQ(r.post("/api/v1/zones/abc/stop").status, 404);
    CHECK_EQ(r.post("/api/v1/zones/1/stop", std::string(3000, ' ')).status, 413);
    CHECK_EQ(r.post("/api/v1/zones/1/stop", "{not json").status, 400);
    CHECK_EQ(r.get("/api/v1/sim/time").status, 404);  // simulator endpoints absent on device
    int limited = 0;
    for (int i = 0; i < 40; ++i) {
        if (r.post("/api/v1/zones/1/stop").status == 429) ++limited;
    }
    CHECK(limited > 0);
    CHECK_EQ(r.post("/api/v1/stop").status, 200);  // STOP is never rate limited
    HttpResponse h = r.get("/api/v1/history?since=0&limit=5");
    CHECK_EQ(h.status, 200);
    CHECK(h.body.find("\"events\"") != std::string::npos);
    CHECK_EQ(r.get("/api/v1/history?limit=0").status, 400);
    CHECK_EQ(r.get("/api/v1/history?since=-1").status, 400);
}

TEST("api: alarms list and acknowledge") {
    EngineRig r;
    r.post("/api/v1/arm", "{\"mode\":\"manual\"}");
    r.local.fail_writes(true);
    r.post("/api/v1/zones/1/start", "{\"request_id\":\"f1\"}");
    r.advance(100);
    r.local.fail_writes(false);
    r.advance(1500);
    auto s = r.snap();
    CHECK(s->mode == Mode::Fault);
    HttpResponse al = r.get("/api/v1/alarms");
    CHECK(al.body.find("critical") != std::string::npos);
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 409);
    CHECK_EQ(r.post("/api/v1/alarms/ack_all").status, 200);
    r.advance(1500);
    CHECK(r.snap()->mode == Mode::Disarmed);
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 200);
}

TEST("audit RACE-2: out-of-order request timestamps never expire live sessions") {
    EngineRig r(gctest::base_config(), true);
    uint64_t t = r.clock.mono_ms() + 1000;
    CHECK(r.auth.check(r.token, t));
    CHECK(r.auth.check(r.token, t - 5));  // older timestamp checked after a newer one (other thread)
    CHECK(r.auth.check(r.token, t));
}

TEST("audit API-3: foreign Origin/Host and non-JSON bodies are refused") {
    EngineRig r(gctest::base_config(), true);
    HttpRequest q;
    q.method = "POST";
    q.path = "/api/v1/auth/login";
    q.body = "{\"password\":\"wrong-password-1\"}";
    q.content_type = "text/plain";
    CHECK_EQ(r.api->handle(q).status, 415);
    q.content_type = "application/json";
    q.host = "192.168.1.20";
    q.origin = "http://evil.example";
    CHECK_EQ(r.api->handle(q).status, 403);
    q.origin = "http://192.168.1.20";
    CHECK_EQ(r.api->handle(q).status, 401);  // same origin: reaches authentication
    q.origin.clear();
    q.host = "attacker.example";
    CHECK_EQ(r.api->handle(q).status, 403);  // DNS rebinding
}

// ---- API tokens for GardenControl Server (docs/PROTOCOL.md, protocol 1) ----

TEST("api proto1: info reports protocol, capabilities and boot id") {
    EngineRig r;
    HttpResponse info = r.get("/api/v1/info", false);
    REQUIRE(info.status == 200);
    CHECK_EQ(jstr(info.body, "proto"), std::string("1"));
    CHECK_EQ(jstr(info.body, "boot_id"), std::string("0011223344556677"));
    CHECK(info.body.find("\"api_tokens\"") != std::string::npos);
    CHECK_EQ(jstr(r.get("/api/v1/status").body, "boot_id"), std::string("0011223344556677"));
}

TEST("api proto1: API token lifecycle, least privilege, persistence, revocation on password change") {
    EngineRig r;
    CHECK_EQ(r.get("/api/v1/auth/tokens", false).status, 401);
    CHECK_EQ(r.post("/api/v1/auth/tokens", "{\"name\":\"bad:name\"}").status, 400);
    CHECK_EQ(r.post("/api/v1/auth/tokens", "{\"name\":\"\"}").status, 400);
    HttpResponse cr = r.post("/api/v1/auth/tokens", "{\"name\":\"server\"}");
    REQUIRE(cr.status == 200);
    const std::string tok = jstr(cr.body, "token");
    CHECK_EQ(tok.size(), 68u);
    CHECK(tok.compare(0, 4, "gct_") == 0);
    CHECK_EQ(jstr(cr.body, "id"), std::string("1"));
    // Only the hash is stored.
    std::string rec;
    REQUIRE(r.auth_kv.get("api_tokens", rec));
    CHECK(rec.find(tok.substr(4)) == std::string::npos);
    CHECK(rec.find("server") != std::string::npos);
    // The token works for normal operation...
    const std::string session = r.token;
    r.token = tok;
    CHECK_EQ(r.get("/api/v1/status").status, 200);
    CHECK_EQ(r.get("/api/v1/config").status, 200);
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 200);
    CHECK_EQ(r.post("/api/v1/zones/1/start", "{\"request_id\":\"srv1\",\"duration_s\":5}").status, 200);
    CHECK_EQ(r.post("/api/v1/stop").status, 200);
    // ...but cannot manage credentials.
    CHECK_EQ(r.get("/api/v1/auth/tokens").status, 403);
    CHECK_EQ(r.post("/api/v1/auth/tokens", "{\"name\":\"more\"}").status, 403);
    CHECK_EQ(r.post("/api/v1/auth/tokens/1/revoke").status, 403);
    CHECK_EQ(r.post("/api/v1/auth/password", "{\"current\":\"correct horse battery\",\"new\":\"another long password\"}").status, 403);
    CHECK_EQ(r.post("/api/v1/secrets/mqtt", "{\"password\":\"x\"}").status, 403);
    // A forged token with the right shape is rejected.
    r.token = "gct_" + std::string(64, 'a');
    CHECK_EQ(r.get("/api/v1/status").status, 401);
    r.token = session;
    HttpResponse list = r.get("/api/v1/auth/tokens");
    REQUIRE(list.status == 200);
    CHECK(list.body.find("\"name\":\"server\"") != std::string::npos);
    CHECK(list.body.find(tok.substr(4)) == std::string::npos);
    // Limit of 4 tokens.
    for (int i = 2; i <= 4; ++i) CHECK_EQ(r.post("/api/v1/auth/tokens", "{\"name\":\"t" + std::to_string(i) + "\"}").status, 200);
    CHECK_EQ(jstr(r.post("/api/v1/auth/tokens", "{\"name\":\"t5\"}").body, "error"), std::string("token_limit"));
    // Persisted across a restart of the auth module (same KV).
    {
        Auth again(r.auth_kv, r.rng, 1000);
        again.init(0);
        CHECK(again.authenticate(tok, 0) == Principal::ApiToken);
        CHECK_EQ(again.api_tokens().size(), 4u);
    }
    // Revocation.
    CHECK_EQ(r.post("/api/v1/auth/tokens/4/revoke").status, 200);
    CHECK_EQ(r.post("/api/v1/auth/tokens/4/revoke").status, 404);
    CHECK_EQ(r.auth.api_tokens().size(), 3u);
    // Password change revokes every API token, also in storage.
    HttpResponse pc = r.post("/api/v1/auth/password", "{\"current\":\"correct horse battery\",\"new\":\"another long password\"}");
    REQUIRE(pc.status == 200);
    r.token = jstr(pc.body, "token");
    CHECK(r.auth.api_tokens().empty());
    CHECK(r.auth.authenticate(tok, 0) == Principal::None);
    Auth after(r.auth_kv, r.rng, 1000);
    after.init(0);
    CHECK(after.api_tokens().empty());
}

TEST("api proto1: corrupt token storage grants nothing") {
    MemKv kv;
    SeqRandom rng;
    kv.set("api_tokens", "t1:1:0:zz:server\ngarbage\nt1:0:0:" + std::string(64, '0') + ":x\n");
    Auth a(kv, rng, 1000);
    a.init(0);
    CHECK(a.api_tokens().empty());
    CHECK(a.authenticate("gct_" + std::string(64, '0'), 0) == Principal::None);
}

TEST("api proto1: token creation fails closed when storage fails") {
    EngineRig r;
    r.auth_kv.fail_writes(true);
    HttpResponse cr = r.post("/api/v1/auth/tokens", "{\"name\":\"server\"}");
    CHECK_EQ(cr.status, 500);
    CHECK(r.auth.api_tokens().empty());
    r.auth_kv.fail_writes(false);
}

// GET config -> {"expected_revision": rev, "config": <config after `edit`>} for PUT config.
static std::string config_put_body(EngineRig& r, const std::function<void(cJSON*)>& edit) {
    HttpResponse g = r.get("/api/v1/config");
    Json j = Json::parse(g.body);
    cJSON* cfg = cJSON_GetObjectItemCaseSensitive(j.get(), "config");
    edit(cfg);
    Json out = Json::object();
    cJSON_AddNumberToObject(out.get(), "expected_revision", cJSON_GetObjectItemCaseSensitive(j.get(), "revision")->valuedouble);
    cJSON_AddItemToObject(out.get(), "config", cJSON_Duplicate(cfg, 1));
    return out.dump();
}

static void set_str(cJSON* obj, const char* key, const char* v) {
    cJSON_ReplaceItemInObjectCaseSensitive(obj, key, cJSON_CreateString(v));
}

TEST("audit A-1/A-2: an API token cannot unmap a pressed STOP input, change master/limits/network/MQTT/power_loss or reset") {
    Config c = gctest::base_config();
    c.inputs[2].function = InputFunction::Stop;
    c.inputs[2].debounce_ms = 0;
    EngineRig r(c);
    HttpResponse cr = r.post("/api/v1/auth/tokens", "{\"name\":\"server\"}");
    REQUIRE(cr.status == 200);
    const std::string session = r.token;
    r.token = jstr(cr.body, "token");
    r.di.set(3, true);  // physical STOP pressed and held
    for (int i = 0; i < 10; ++i) r.advance(20);
    CHECK_EQ(jstr(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").body, "error"), std::string("stop_input_active"));
    // Audit scenario: unmap the STOP input with the token, then arm and start -> refused at the first step.
    HttpResponse p = r.req("PUT", "/api/v1/config", config_put_body(r, [](cJSON* cfg) {
        set_str(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(cfg, "inputs"), 2), "function", "none");
    }));
    CHECK_EQ(p.status, 403);
    CHECK_EQ(jstr(p.body, "error"), std::string("session_required"));
    CHECK_EQ(jstr(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").body, "error"), std::string("stop_input_active"));
    CHECK_EQ(r.local.physical(), 0u);
    // Every other session-only section, one at a time (MQTT host: the stored broker password would follow it).
    const std::vector<std::function<void(cJSON*)>> edits = {
        [](cJSON* cfg) { set_str(cJSON_GetObjectItemCaseSensitive(cfg, "mqtt"), "host", "203.0.113.9"); },
        [](cJSON* cfg) { set_str(cJSON_GetObjectItemCaseSensitive(cfg, "network"), "hostname", "other"); },
        [](cJSON* cfg) {
            cJSON* l = cJSON_GetObjectItemCaseSensitive(cfg, "limits");
            cJSON_ReplaceItemInObjectCaseSensitive(l, "gap_s", cJSON_CreateNumber(7));
        },
        [](cJSON* cfg) {
            cJSON* m = cJSON_GetObjectItemCaseSensitive(cfg, "master");
            cJSON_ReplaceItemInObjectCaseSensitive(m, "lead_s", cJSON_CreateNumber(3));
        },
        [](cJSON* cfg) {  // ADR-040: re-arming after a power loss is a local decision
            cJSON* pl = cJSON_GetObjectItemCaseSensitive(cfg, "power_loss");
            cJSON_ReplaceItemInObjectCaseSensitive(pl, "rearm", cJSON_CreateBool(1));
        },
    };
    for (const auto& e : edits) CHECK_EQ(r.req("PUT", "/api/v1/config", config_put_body(r, e)).status, 403);
    CHECK_EQ(r.post("/api/v1/config/reset", "{\"confirm\":\"RESET\",\"expected_revision\":0}").status, 403);
    // What the server legitimately edits still works with the token (session-only sections sent unchanged).
    p = r.req("PUT", "/api/v1/config", config_put_body(r, [](cJSON* cfg) {
        set_str(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(cfg, "zones"), 0), "name", "Lawn");
        cJSON_ReplaceItemInObjectCaseSensitive(cfg, "adjust_pct", cJSON_CreateNumber(80));
    }));
    CHECK_EQ(p.status, 200);
    // The local admin session may change them.
    r.token = session;
    p = r.req("PUT", "/api/v1/config", config_put_body(r, [](cJSON* cfg) {
        set_str(cJSON_GetObjectItemCaseSensitive(cfg, "network"), "hostname", "garden2");
    }));
    CHECK_EQ(p.status, 200);
}

TEST("audit A-5: API tokens do not survive the loss of the password record (re-provisioning)") {
    EngineRig r;
    HttpResponse cr = r.post("/api/v1/auth/tokens", "{\"name\":\"server\"}");
    REQUIRE(cr.status == 200);
    const std::string tok = jstr(cr.body, "token");
    r.auth_kv.set("auth", "corrupt");  // password record lost or unreadable
    r.auth.init(r.clock.mono_ms());
    r.token = tok;
    CHECK_EQ(r.get("/api/v1/status").status, 401);
    HttpResponse s = r.post("/api/v1/auth/setup",
                            "{\"code\":\"" + r.auth.setup_code() + "\",\"password\":\"a brand new password\"}", false);
    REQUIRE(s.status == 200);
    CHECK_EQ(r.get("/api/v1/config").status, 401);
    CHECK(r.auth.api_tokens().empty());
    std::string rec;
    CHECK(!r.auth_kv.get("api_tokens", rec) || rec.find("server") == std::string::npos);
}

TEST("api: device info carries the HIL report only for a validated build (ADR-037)") {
    gc::DeviceInfo d;
    d.device_id = "gc-test01";
    gc::Json plain = gc::device_json(d);
    CHECK_EQ(std::string(cJSON_GetObjectItemCaseSensitive(plain.get(), "hw_status")->valuestring),
             std::string("UNVERIFIED_HARDWARE"));
    CHECK(cJSON_GetObjectItemCaseSensitive(plain.get(), "hil_report") == nullptr);
    d.hw_status = "HIL_VALIDATED";
    d.hil_report = "0.4.0";
    gc::Json v = gc::device_json(d);
    CHECK_EQ(std::string(cJSON_GetObjectItemCaseSensitive(v.get(), "hil_report")->valuestring), std::string("0.4.0"));
}
