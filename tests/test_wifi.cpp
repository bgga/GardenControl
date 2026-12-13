// Wi-Fi link configuration (ADR-033): network.mode / wifi_ssid, the write-only Wi-Fi password, token limits.
#include <string>

#include "engine_rig.hpp"
#include "gc/config.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;
using namespace gctest;

namespace {

bool has_field(const Errors& e, const char* path, const char* code) {
    for (const FieldError& f : e)
        if (f.path == path && f.code == code) return true;
    return false;
}

Errors check(const std::string& network_json) {
    // A complete, valid configuration with only the network section replaced.
    Json j = config_to_json(base_config());
    cJSON_DeleteItemFromObjectCaseSensitive(j.get(), "network");
    cJSON_AddItemToObject(j.get(), "network", cJSON_Parse(network_json.c_str()));
    Errors errs;
    Config c;
    config_from_json(j.get(), c, errs);
    Inventory inv;
    inv.outputs.push_back({"local", 8, false});
    inv.inputs = 8;
    if (errs.empty()) validate_config(c, inv, errs);
    return errs;
}

}  // namespace

TEST("wifi: defaults keep Ethernet only; old configurations without the fields load unchanged") {
    Config c;
    CHECK_EQ(c.network.mode, std::string("ethernet"));
    CHECK(network_uses_ethernet(c.network) && !network_uses_wifi(c.network));
    CHECK(check("{\"hostname\":\"garden\",\"dhcp\":true}").empty());
    Json out = config_to_json(base_config());
    const cJSON* n = cJSON_GetObjectItemCaseSensitive(out.get(), "network");
    REQUIRE(n != nullptr);
    CHECK_EQ(std::string(cJSON_GetObjectItemCaseSensitive(n, "mode")->valuestring), std::string("ethernet"));
}

TEST("wifi: mode and SSID validation") {
    CHECK(check("{\"mode\":\"wifi\",\"wifi_ssid\":\"Ogród\"}").empty());
    CHECK(check("{\"mode\":\"both\",\"wifi_ssid\":\"garden-ap\"}").empty());
    CHECK(has_field(check("{\"mode\":\"lte\"}"), "network.mode", "unsupported"));
    CHECK(has_field(check("{\"mode\":\"wifi\"}"), "network.wifi_ssid", "required"));
    CHECK(has_field(check("{\"mode\":\"wifi\",\"wifi_ssid\":\"a\\u0007b\"}"), "network.wifi_ssid", "format"));
    CHECK(!check("{\"wifi_ssid\":\"" + std::string(33, 'x') + "\"}").empty());
    Config c;
    c.network.mode = "wifi";
    CHECK(!network_uses_ethernet(c.network) && network_uses_wifi(c.network));
    c.network.mode = "both";
    CHECK(network_uses_ethernet(c.network) && network_uses_wifi(c.network));
}

TEST("wifi: password is write-only, session only, length checked") {
    std::string stored = "unset";
    EngineRig r(base_config(), true, 512, [&stored](EngineRig&, ApiHooks& h) {
        h.set_wifi_password = [&stored](const std::string& pw) { stored = pw; return true; };
        h.wifi_password_set = [&stored] { return !stored.empty() && stored != "unset"; };
    });
    CHECK(r.get("/api/v1/config").body.find("\"wifi_password_set\":false") != std::string::npos);
    CHECK_EQ(r.post("/api/v1/secrets/wifi", "{\"password\":\"short\"}").status, 400);
    CHECK_EQ(r.post("/api/v1/secrets/wifi", "{\"password\":\"" + std::string(65, 'a') + "\"}").status, 400);
    CHECK_EQ(r.post("/api/v1/secrets/wifi", "{\"password\":\"" + std::string(64, 'g') + "\"}").status, 400);
    CHECK_EQ(r.post("/api/v1/secrets/wifi", "{\"password\":\"" + std::string(64, 'a') + "\"}").status, 200);
    CHECK_EQ(r.post("/api/v1/secrets/wifi", "{\"password\":\"correct horse\"}").status, 200);
    CHECK_EQ(stored, std::string("correct horse"));
    HttpResponse cfg = r.get("/api/v1/config");
    CHECK(cfg.body.find("\"wifi_password_set\":true") != std::string::npos);
    CHECK(cfg.body.find("correct horse") == std::string::npos);
    // An API token may neither set the password nor change the network section.
    HttpResponse cr = r.post("/api/v1/auth/tokens", "{\"name\":\"server\"}");
    REQUIRE(cr.status == 200);
    r.token = jstr(cr.body, "token");
    CHECK_EQ(r.post("/api/v1/secrets/wifi", "{\"password\":\"another secret\"}").status, 403);
    CHECK_EQ(stored, std::string("correct horse"));
}

TEST("wifi: without platform support the password endpoint reports not implemented") {
    EngineRig r;
    CHECK_EQ(r.post("/api/v1/secrets/wifi", "{\"password\":\"correct horse\"}").status, 501);
}
