#include "gc/usage.hpp"

#include <algorithm>

#include "gc/json.hpp"

namespace gc {

namespace {
constexpr int kFormat = 1;
constexpr int64_t kMaxOnMs = 1000000000000000LL;  // ~31 700 years: anything above is a corrupt record
constexpr size_t kMaxRefLen = 24;

Json counter_json(const UsageCounter& c) {
    Json o = Json::object();
    jadd_int(o.get(), "n", c.count);
    jadd_int(o.get(), "t", static_cast<int64_t>(c.on_ms));
    jadd_int(o.get(), "s", c.since_utc);
    return o;
}

bool counter_from(const cJSON* o, UsageCounter& c, Errors& errs) {
    if (!cJSON_IsObject(o)) return false;
    int64_t n = 0, t = 0, s = 0;
    bool ok = jget_int(o, "n", 0, 0xFFFFFFFFLL, n, errs, "", true);
    ok = jget_int(o, "t", 0, kMaxOnMs, t, errs, "", true) && ok;
    ok = jget_int(o, "s", 0, 0x7FFFFFFFFFFFLL, s, errs, "", true) && ok;
    if (!ok) return false;
    c.count = static_cast<uint32_t>(n);
    c.on_ms = static_cast<uint64_t>(t);
    c.since_utc = s;
    return true;
}
}  // namespace

bool parse_usage_target(const std::string& s, UsageTarget& out) {
    if (s == "all") out = UsageTarget::All;
    else if (s == "output") out = UsageTarget::Output;
    else if (s == "zone") out = UsageTarget::Zone;
    else if (s == "master") out = UsageTarget::Master;
    else return false;
    return true;
}

void UsageCounters::touched() {
    dirty_ = true;
    snap_stale_ = true;
}

UsageCounter& UsageCounters::fresh(UsageCounter& c) {
    if (c.count == 0 && c.on_ms == 0 && c.since_utc == 0) {
        c.since_utc = now_utc_;
        if (now_utc_ == 0) undated_ = true;
    }
    return c;
}

void UsageCounters::switched_on(const OutputChannelState& c, uint64_t now_ms) {
    (void)now_ms;
    const std::string ref = c.ref.str();
    if (outputs_.count(ref) || outputs_.size() < kMaxOutputEntries) ++fresh(outputs_[ref]).count;
    if (c.role == OutRole::Zone && c.zone_id) {
        if (zones_.count(c.zone_id) || zones_.size() < kMaxZoneEntries) ++fresh(zones_[c.zone_id]).count;
    } else if (c.role == OutRole::Master) {
        has_master_ = true;
        ++fresh(master_).count;
    }
    touched();
}

void UsageCounters::switched_off(const OutputChannelState& c, uint64_t on_ms, uint64_t now_ms) {
    (void)now_ms;
    auto o = outputs_.find(c.ref.str());
    if (o != outputs_.end()) o->second.on_ms += on_ms;
    if (c.role == OutRole::Zone && c.zone_id) {
        auto z = zones_.find(c.zone_id);
        if (z != zones_.end()) z->second.on_ms += on_ms;
    } else if (c.role == OutRole::Master && has_master_) {
        master_.on_ms += on_ms;
    }
    touched();
}

void UsageCounters::set_time(const WallTime& wt) {
    if (!wt.valid || wt.utc <= 0) return;
    now_utc_ = wt.utc;
    if (!undated_) return;
    undated_ = false;
    auto date = [&](UsageCounter& c) {
        if (c.since_utc == 0) c.since_utc = wt.utc;
    };
    for (auto& e : outputs_) date(e.second);
    for (auto& e : zones_) date(e.second);
    if (has_master_) date(master_);
    touched();
}

bool UsageCounters::reset(UsageTarget t, const std::string& ref, uint16_t zone_id, const WallTime& wt) {
    const int64_t since = wt.valid ? wt.utc : 0;
    auto zero = [&](UsageCounter& c) {
        c = UsageCounter{};
        c.since_utc = since;
        if (since == 0) undated_ = true;
    };
    switch (t) {
        case UsageTarget::All:
            for (auto& e : outputs_) zero(e.second);
            for (auto& e : zones_) zero(e.second);
            if (has_master_) zero(master_);
            break;
        case UsageTarget::Output: {
            auto o = outputs_.find(ref);
            if (o == outputs_.end()) return false;
            zero(o->second);
            break;
        }
        case UsageTarget::Zone: {
            auto z = zones_.find(zone_id);
            if (z == zones_.end()) return false;
            zero(z->second);
            break;
        }
        case UsageTarget::Master:
            if (!has_master_) return false;
            zero(master_);
            break;
    }
    touched();
    return true;
}

void UsageCounters::prune(const std::vector<uint16_t>& configured_zones) {
    for (auto it = zones_.begin(); it != zones_.end() && zones_.size() > kMaxZoneEntries / 2;) {
        if (std::find(configured_zones.begin(), configured_zones.end(), it->first) == configured_zones.end()) {
            it = zones_.erase(it);
            touched();
        } else {
            ++it;
        }
    }
}

bool UsageCounters::import_state(const std::string& text) {
    Json root = Json::parse(text);
    const cJSON* r = root.get();
    if (!r || !cJSON_IsObject(r)) return false;
    Errors errs;
    int64_t v = 0;
    if (!jget_int(r, "v", kFormat, kFormat, v, errs, "", true)) return false;
    std::map<std::string, UsageCounter> outs;
    std::map<uint16_t, UsageCounter> zones;
    UsageCounter master;
    bool has_master = false;
    const cJSON* o = cJSON_GetObjectItemCaseSensitive(r, "o");
    const cJSON* z = cJSON_GetObjectItemCaseSensitive(r, "z");
    if (!cJSON_IsArray(o) || !cJSON_IsArray(z)) return false;
    if (cJSON_GetArraySize(o) > static_cast<int>(kMaxOutputEntries) ||
        cJSON_GetArraySize(z) > static_cast<int>(kMaxZoneEntries))
        return false;
    const cJSON* e;
    cJSON_ArrayForEach(e, o) {
        std::string ref;
        UsageCounter c;
        if (!jget_str(e, "k", kMaxRefLen, ref, errs, "", true, false) || !counter_from(e, c, errs)) return false;
        outs[ref] = c;
    }
    cJSON_ArrayForEach(e, z) {
        int64_t id = 0;
        UsageCounter c;
        if (!jget_int(e, "k", 1, kMaxId, id, errs, "", true) || !counter_from(e, c, errs)) return false;
        zones[static_cast<uint16_t>(id)] = c;
    }
    if (const cJSON* m = cJSON_GetObjectItemCaseSensitive(r, "m")) {
        if (!counter_from(m, master, errs)) return false;
        has_master = true;
    }
    outputs_ = std::move(outs);
    zones_ = std::move(zones);
    master_ = master;
    has_master_ = has_master;
    restored_ = true;
    undated_ = false;
    auto undated = [](const UsageCounter& c) { return c.since_utc == 0; };
    for (const auto& x : outputs_) undated_ = undated_ || undated(x.second);
    for (const auto& x : zones_) undated_ = undated_ || undated(x.second);
    if (has_master_) undated_ = undated_ || undated(master_);
    snap_stale_ = true;
    return true;
}

std::string UsageCounters::export_state(uint64_t now_ms) {
    Json root = Json::object();
    cJSON* r = root.get();
    jadd_int(r, "v", kFormat);
    Json o = Json::array();
    for (const auto& x : outputs_) {
        Json e = counter_json(x.second);
        jadd_str(e.get(), "k", x.first);
        cJSON_AddItemToArray(o.get(), e.release());
    }
    cJSON_AddItemToObject(r, "o", o.release());
    Json z = Json::array();
    for (const auto& x : zones_) {
        Json e = counter_json(x.second);
        jadd_int(e.get(), "k", x.first);
        cJSON_AddItemToArray(z.get(), e.release());
    }
    cJSON_AddItemToObject(r, "z", z.release());
    if (has_master_) cJSON_AddItemToObject(r, "m", counter_json(master_).release());
    dirty_ = false;
    saved_ms_ = now_ms;
    return root.dump();
}

std::shared_ptr<const UsageSnapshot> UsageCounters::snapshot() const {
    if (snap_stale_ || !snap_) {
        auto s = std::make_shared<UsageSnapshot>();
        s->outputs.assign(outputs_.begin(), outputs_.end());
        s->zones.assign(zones_.begin(), zones_.end());
        s->has_master = has_master_;
        s->master = master_;
        s->restored = restored_;
        snap_ = std::move(s);
        snap_stale_ = false;
    }
    return snap_;
}

}  // namespace gc
