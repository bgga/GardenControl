// Firmware update (OTA, ADR-032): image kind scanner, health verdict, maintenance lock and the upload flow.
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "engine_rig.hpp"
#include "gc/crypto.hpp"
#include "gc/ota.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;
using namespace gctest;

namespace {

const std::string kCtrlMarker = std::string("GC-IMAGE-KIND:") + "controller;";
const std::string kCommMarker = std::string("GC-IMAGE-KIND:") + "commissioning;";

std::string image(const std::string& marker, size_t size = 20000, size_t at = 7000) {
    std::string s(size, '\xE9');
    for (size_t i = 0; i < size; ++i) s[i] = static_cast<char>((i * 31) & 0xFF);
    if (!marker.empty()) s.replace(at, marker.size(), marker);
    return s;
}

ImageKind scan(const std::string& data, size_t chunk) {
    ImageKindScanner sc;
    for (size_t off = 0; off < data.size(); off += chunk)
        sc.feed(reinterpret_cast<const uint8_t*>(data.data()) + off, std::min(chunk, data.size() - off));
    return sc.kind();
}

struct FakeOta {
    size_t begun = 0, written = 0;
    bool finished = false, activated = false, aborted = false;
    bool fail_finish = false;
    int restarts = 0;
    bool restart_result = true;
    // Flash timing (ADR-046): every write blocks for write_ms; the longest run of writes without a pause is kept.
    FakeClock* clock = nullptr;
    uint32_t write_ms = 0;
    uint64_t burst_ms = 0, longest_burst_ms = 0;
    uint32_t shortest_pause_ms = UINT32_MAX;
};

class FakeWriter : public OtaWriter {
public:
    explicit FakeWriter(FakeOta& s) : s_(s) {}
    bool begin(size_t size, std::string&) override { s_.begun = size; return true; }
    bool write(const uint8_t*, size_t n, std::string&) override {
        s_.written += n;
        if (s_.clock) s_.clock->advance_ms(s_.write_ms);
        s_.burst_ms += s_.write_ms;
        s_.longest_burst_ms = std::max(s_.longest_burst_ms, s_.burst_ms);
        return true;
    }
    void pause(uint32_t ms) override {
        if (s_.clock) s_.clock->advance_ms(ms);
        s_.shortest_pause_ms = std::min(s_.shortest_pause_ms, ms);
        s_.burst_ms = 0;
    }
    bool finish(std::string& version, std::string& err) override {
        if (s_.fail_finish) { err = "image_hash"; return false; }
        s_.finished = true;
        version = "9.9.9-test";
        return true;
    }
    bool activate(std::string&) override { s_.activated = true; return true; }
    void abort() override { s_.aborted = true; }

private:
    FakeOta& s_;
};

std::function<void(EngineRig&, ApiHooks&)> with_ota(FakeOta& s) {
    return [&s](EngineRig&, ApiHooks& h) {
        h.ota_writer = [&s]() { return std::unique_ptr<OtaWriter>(new FakeWriter(s)); };
        h.ota_max_size = []() { return static_cast<size_t>(3 * 1024 * 1024); };
        h.ota_restart = [&s]() { ++s.restarts; return s.restart_result; };
    };
}

HttpResponse upload(EngineRig& r, const std::string& body, const std::string& sha = "",
                    const std::string& type = "application/octet-stream") {
    HttpRequest q;
    q.method = "POST";
    q.path = ApiRouter::kOtaPath;
    q.body = body;
    q.content_type = type;
    q.authorization = "Bearer " + r.token;
    q.image_sha256 = sha;
    return r.api->handle(q);
}

std::string sha_hex(const std::string& s) {
    uint8_t d[32];
    sha256(s.data(), s.size(), d);
    return to_hex(d, sizeof d);
}

}  // namespace

TEST("ota: scanner finds the marker in any chunking, rejects missing and mixed markers") {
    std::string ctrl = image(kCtrlMarker);
    for (size_t chunk : {1u, 7u, 13u, 4096u, 100000u}) CHECK(scan(ctrl, chunk) == ImageKind::Controller);
    CHECK(scan(image(kCommMarker), 5) == ImageKind::Commissioning);
    CHECK(scan(image(""), 4096) == ImageKind::Unknown);
    // A prefix alone or a truncated marker is not a kind.
    CHECK(scan(image("GC-IMAGE-KIND:"), 3) == ImageKind::Unknown);
    CHECK(scan(image("GC-IMAGE-KIND:controller"), 3) == ImageKind::Unknown);
    std::string both = image(kCtrlMarker);
    both.replace(15000, kCommMarker.size(), kCommMarker);
    CHECK(scan(both, 64) == ImageKind::Ambiguous);
    // Marker split exactly at a chunk boundary.
    std::string edge = image(kCtrlMarker, 8192, 4096 - 10);
    CHECK(scan(edge, 4096) == ImageKind::Controller);
}

TEST("ota: health verdict waits, confirms after the delay, gives up at the deadline") {
    OtaHealthInput in;
    in.relays_ok = in.storage_ok = in.config_ok = in.http_ok = in.engine_alive = true;
    in.uptime_ms = 10000;
    CHECK(ota_health(in, 60000, 120000) == OtaVerdict::Wait);
    in.uptime_ms = 60000;
    CHECK(ota_health(in, 60000, 120000) == OtaVerdict::Valid);
    in.http_ok = false;
    CHECK(ota_health(in, 60000, 120000) == OtaVerdict::Wait);
    in.uptime_ms = 120000;
    CHECK(ota_health(in, 60000, 120000) == OtaVerdict::Invalid);
    CHECK_EQ(std::string(to_string(OtaVerdict::Valid)), std::string("valid"));
}

TEST("ota: maintenance lock needs an idle disarmed controller, blocks arming and config, expires") {
    EngineRig r;
    Command on;
    on.type = CmdType::SetMaintenance;
    on.on = true;
    // Armed: refused.
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 200);
    CHECK(r.engine.bus().call(on, 2000).err == Err::MustDisarm);
    CHECK_EQ(r.post("/api/v1/disarm").status, 200);
    REQUIRE(r.engine.bus().call(on, 2000).err == Err::Ok);
    CHECK(r.engine.bus().call(on, 2000).err == Err::Maintenance);  // one update at a time
    CHECK(r.snap()->maintenance);
    CHECK_EQ(jstr(r.get("/api/v1/status").body, "maintenance"), std::string("true"));
    HttpResponse arm = r.post("/api/v1/arm", "{\"mode\":\"manual\"}");
    CHECK_EQ(arm.status, 409);
    CHECK(arm.body.find("maintenance") != std::string::npos);
    // STOP still works.
    CHECK_EQ(r.post("/api/v1/stop").status, 200);
    // A forgotten lock is released after kMaintenanceMaxMs.
    r.advance(Controller::kMaintenanceMaxMs + 1000);
    CHECK(!r.snap()->maintenance);
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 200);
}

TEST("ota: upload accepts a controller image, verifies SHA-256, activates and schedules a restart") {
    FakeOta s;
    EngineRig r(base_config(), true, 512, with_ota(s));
    std::string img = image(kCtrlMarker, 50000);
    HttpResponse ok = upload(r, img, sha_hex(img));
    REQUIRE(ok.status == 200);
    CHECK_EQ(jstr(ok.body, "version"), std::string("9.9.9-test"));
    CHECK_EQ(jstr(ok.body, "restarting"), std::string("true"));
    CHECK_EQ(s.begun, img.size());
    CHECK_EQ(s.written, img.size());
    CHECK(s.finished && s.activated && !s.aborted);
    CHECK_EQ(s.restarts, 1);
    // The lock stays until the restart: nothing can be armed in between.
    CHECK(r.snap()->maintenance);
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 409);
    bool started = false, applied = false;
    for (const Event& e : r.log.since(0, 200)) {
        if (e.code == "ota_started") started = true;
        if (e.code == "ota_applied" && e.detail == "9.9.9-test") applied = true;
    }
    CHECK(started && applied);
}

TEST("ota: the flash writes are paced, so the idle tasks feed the watchdog during an upload (ADR-046)") {
    FakeOta s;
    s.write_ms = 30;  // erase and program one 4 KB sector, as measured on the board (1.2 MB in 9 s)
    EngineRig r(base_config(), true, 512, with_ota(s));
    s.clock = &r.clock;
    std::string img = image(kCtrlMarker, 1230128);
    const uint64_t t0 = r.clock.mono_ms();
    REQUIRE(upload(r, img, sha_hex(img)).status == 200);
    CHECK_EQ(s.written, img.size());
    CHECK(s.longest_burst_ms <= ApiRouter::kOtaMaxBurstMs + s.write_ms);
    CHECK(s.shortest_pause_ms >= 10 && s.shortest_pause_ms <= 1000);
    CHECK(r.clock.mono_ms() - t0 < 15000);  // the pauses must not make the upload much longer
}

TEST("ota: wrong kind, bad checksum or invalid image are refused and release the lock") {
    FakeOta s;
    s.restart_result = false;
    EngineRig r(base_config(), true, 512, with_ota(s));
    HttpResponse comm = upload(r, image(kCommMarker));
    CHECK_EQ(comm.status, 422);
    CHECK(comm.body.find("ota_wrong_image") != std::string::npos);
    CHECK(s.aborted && !s.activated);
    CHECK(!r.snap()->maintenance);
    CHECK_EQ(upload(r, image("")).status, 422);
    std::string img = image(kCtrlMarker);
    HttpResponse bad = upload(r, img, std::string(64, '0'));
    CHECK_EQ(bad.status, 422);
    CHECK(bad.body.find("ota_sha256_mismatch") != std::string::npos);
    CHECK_EQ(upload(r, img, "nothex").status, 400);
    s.fail_finish = true;
    HttpResponse inv = upload(r, img);
    CHECK_EQ(inv.status, 422);
    CHECK(inv.body.find("ota_image_invalid") != std::string::npos);
    CHECK(!s.activated);
    CHECK(!r.snap()->maintenance);
    // Without a restart (simulator) a successful upload also releases the lock.
    s.fail_finish = false;
    CHECK_EQ(upload(r, img).status, 200);
    CHECK(!r.snap()->maintenance);
}

TEST("ota: only a local session, only when idle and disarmed, only octet-stream within the slot size") {
    FakeOta s;
    EngineRig r(base_config(), true, 512, with_ota(s));
    std::string img = image(kCtrlMarker);
    // API token (GardenControl Server) may not update firmware.
    HttpResponse cr = r.post("/api/v1/auth/tokens", "{\"name\":\"server\"}");
    REQUIRE(cr.status == 200);
    const std::string session = r.token;
    r.token = jstr(cr.body, "token");
    HttpResponse tok = upload(r, img);
    CHECK_EQ(tok.status, 403);
    CHECK(tok.body.find("session_required") != std::string::npos);
    r.token = "";
    CHECK_EQ(upload(r, img).status, 401);
    r.token = session;
    CHECK_EQ(upload(r, img, "", "application/json").status, 415);
    CHECK_EQ(upload(r, "").status, 400);
    // While watering: refused before anything is written.
    CHECK_EQ(r.post("/api/v1/arm", "{\"mode\":\"manual\"}").status, 200);
    CHECK_EQ(r.post("/api/v1/zones/1/start", "{\"request_id\":\"ota1\",\"duration_s\":60}").status, 200);
    r.advance(50);
    HttpResponse busy = upload(r, img);
    CHECK_EQ(busy.status, 409);
    CHECK(busy.body.find("must_disarm") != std::string::npos);
    CHECK_EQ(s.begun, 0u);
    CHECK_EQ(r.post("/api/v1/stop").status, 200);
    CHECK_EQ(upload(r, img).status, 200);
}

TEST("ota: without platform support the endpoint reports not implemented") {
    EngineRig r;
    CHECK_EQ(upload(r, image(kCtrlMarker)).status, 501);
    CHECK(!r.snap()->maintenance);
}

TEST("ota: an API token with the firmware permission may update; the permission persists, plain tokens stay t1") {
    FakeOta s;
    s.restart_result = false;
    EngineRig r(base_config(), true, 512, with_ota(s));
    CHECK(r.get("/api/v1/info", false).body.find("\"ota_v1\"") != std::string::npos);
    HttpResponse plain = r.post("/api/v1/auth/tokens", "{\"name\":\"plain\"}");
    HttpResponse fw = r.post("/api/v1/auth/tokens", "{\"name\":\"server\",\"firmware\":true}");
    REQUIRE(plain.status == 200 && fw.status == 200);
    CHECK_EQ(jstr(fw.body, "firmware"), std::string("true"));
    CHECK_EQ(r.post("/api/v1/auth/tokens", "{\"name\":\"x\",\"firmware\":1}").status, 400);
    HttpResponse list = r.get("/api/v1/auth/tokens");
    CHECK(list.body.find("\"firmware\":true") != std::string::npos);
    CHECK(list.body.find("\"firmware\":false") != std::string::npos);
    // Storage: the plain token keeps the 0.3.x record format, the permission uses t2.
    std::string rec;
    REQUIRE(r.auth_kv.get("api_tokens", rec));
    CHECK(rec.find("t1:1:") != std::string::npos);
    CHECK(rec.find("t2:2:") != std::string::npos);
    // Reload from storage keeps the permission.
    Auth again(r.auth_kv, r.rng, 1000);
    again.init(r.clock.mono_ms());
    bool may = false;
    CHECK(again.authenticate(jstr(fw.body, "token"), r.clock.mono_ms(), &may) == Principal::ApiToken);
    CHECK(may);
    CHECK(again.authenticate(jstr(plain.body, "token"), r.clock.mono_ms(), &may) == Principal::ApiToken);
    CHECK(!may);
    // Upload: plain token refused, firmware token accepted.
    const std::string session = r.token;
    std::string img = image(kCtrlMarker);
    r.token = jstr(plain.body, "token");
    CHECK_EQ(upload(r, img).status, 403);
    r.token = jstr(fw.body, "token");
    CHECK_EQ(upload(r, img).status, 200);
    // The permission cannot be granted by a token.
    CHECK_EQ(r.post("/api/v1/auth/tokens", "{\"name\":\"more\",\"firmware\":true}").status, 403);
    r.token = session;
    bool via_token = false;
    for (const Event& e : r.log.since(0, 300))
        if (e.code == "ota_started" && e.detail == "api_token") via_token = true;
    CHECK(via_token);
}
