#include "gc/power_state.hpp"

#include <limits>

#include "gc/json.hpp"

namespace gc {

namespace {
constexpr int kFormat = 1;

Json item_json(const RunItem& it) {
    Json o = Json::object();
    jadd_int(o.get(), "z", it.zone_id);
    jadd_int(o.get(), "p", it.program_id);
    jadd_int(o.get(), "r", it.program_run);
    jadd_int(o.get(), "o", static_cast<int>(it.origin));
    jadd_int(o.get(), "d", it.duration_s);
    // Cycle & Soak (ADR-042): optional keys, absent in records of older firmware (which ignores them).
    if (it.cycles > 1) {
        jadd_int(o.get(), "c", it.cycle);
        jadd_int(o.get(), "n", it.cycles);
        jadd_int(o.get(), "s", it.soak_s);
    }
    if (it.interleave) jadd_bool(o.get(), "i", true);
    return o;
}

bool item_from(const cJSON* o, RunItem& it, Errors& errs) {
    if (!cJSON_IsObject(o)) return false;
    int64_t z = 0, p = 0, r = 0, org = 0, d = 0;
    bool ok = jget_int(o, "z", 1, kMaxId, z, errs, "", true);
    ok = jget_int(o, "p", 0, kMaxId, p, errs, "", true) && ok;
    ok = jget_int(o, "r", 0, std::numeric_limits<uint32_t>::max(), r, errs, "", true) && ok;
    ok = jget_int(o, "o", 0, static_cast<int>(Origin::System), org, errs, "", true) && ok;
    ok = jget_int(o, "d", 1, kHardZoneMaxS, d, errs, "", true) && ok;
    // Optional cycle fields: absent = not split; present but malformed = the record is rejected.
    int64_t c = 0, n = 0, soak = 0;
    bool il = false;
    const size_t errs_before = errs.size();
    jget_int(o, "c", 0, kMaxQueue, c, errs, "", false);
    jget_int(o, "n", 0, kMaxQueue, n, errs, "", false);
    jget_int(o, "s", 0, kHardSoakMaxS, soak, errs, "", false);
    jget_bool(o, "i", il, errs, "", false);
    if (!ok || errs.size() != errs_before || c > n) return false;
    it = RunItem{};
    it.cycle = static_cast<uint8_t>(c);
    it.cycles = static_cast<uint8_t>(n);
    it.soak_s = static_cast<uint32_t>(soak);
    it.interleave = il;
    it.zone_id = static_cast<uint16_t>(z);
    it.program_id = static_cast<uint16_t>(p);
    it.program_run = static_cast<uint32_t>(r);
    it.origin = static_cast<Origin>(org);
    it.duration_s = static_cast<uint32_t>(d);
    return true;
}
}  // namespace

std::string encode_power_state(const PowerState& s) {
    Json o = Json::object();
    cJSON* r = o.get();
    jadd_int(r, "v", kFormat);
    jadd_str(r, "mode", to_string(s.mode));
    jadd_int(r, "rev", s.config_revision);
    jadd_int(r, "utc", s.utc);
    jadd_int(r, "resumes", s.resumes);
    jadd_bool(r, "pending", s.pending);
    jadd_int(r, "op", s.open_program);
    if (s.has_current) {
        Json c = item_json(s.current);
        jadd_int(c.get(), "e", s.elapsed_s);
        jadd_bool(c.get(), "w", s.watering);
        cJSON_AddItemToObject(r, "cur", c.release());
    }
    Json q = Json::array();
    for (const RunItem& it : s.queue) cJSON_AddItemToArray(q.get(), item_json(it).release());
    cJSON_AddItemToObject(r, "q", q.release());
    return o.dump();
}

bool decode_power_state(const std::string& text, PowerState& out) {
    Json j = Json::parse(text);
    const cJSON* r = j.get();
    if (!cJSON_IsObject(r)) return false;
    Errors errs;
    int64_t v = 0, rev = 0, utc = 0, resumes = 0, op = 0;
    std::string mode;
    if (!jget_int(r, "v", kFormat, kFormat, v, errs, "", true)) return false;
    bool ok = jget_str(r, "mode", 16, mode, errs, "", true);
    ok = jget_int(r, "rev", 0, std::numeric_limits<uint32_t>::max(), rev, errs, "", true) && ok;
    ok = jget_int(r, "utc", 0, int64_t{1} << 40, utc, errs, "", true) && ok;
    ok = jget_int(r, "resumes", 0, 255, resumes, errs, "", true) && ok;
    ok = jget_int(r, "op", 0, kMaxId, op, errs, "", true) && ok;
    PowerState s;
    ok = jget_bool(r, "pending", s.pending, errs, "", true) && ok;
    if (!ok) return false;
    if (mode == "fault") s.mode = Mode::Fault;
    else if (!parse_mode(mode, s.mode)) return false;
    s.config_revision = static_cast<uint32_t>(rev);
    s.utc = utc;
    s.resumes = static_cast<uint8_t>(resumes);
    s.open_program = static_cast<uint16_t>(op);
    if (const cJSON* c = cJSON_GetObjectItemCaseSensitive(r, "cur")) {
        int64_t e = 0;
        if (!item_from(c, s.current, errs) || !jget_int(c, "e", 0, kHardZoneMaxS, e, errs, "", true) ||
            !jget_bool(c, "w", s.watering, errs, "", true))
            return false;
        s.has_current = true;
        s.elapsed_s = static_cast<uint32_t>(e);
    }
    const cJSON* q = cJSON_GetObjectItemCaseSensitive(r, "q");
    if (!cJSON_IsArray(q) || cJSON_GetArraySize(q) > kMaxQueue) return false;
    const cJSON* it = nullptr;
    cJSON_ArrayForEach(it, q) {
        RunItem x;
        if (!item_from(it, x, errs)) return false;
        s.queue.push_back(x);
    }
    out = std::move(s);
    return true;
}

bool is_power_loss_reset(const std::string& reset_reason) {
    return reset_reason == "poweron" || reset_reason == "brownout";
}

}  // namespace gc
