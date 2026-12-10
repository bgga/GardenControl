#include "gc/json.hpp"

#include <cmath>
#include <cstdlib>

namespace gc {

Json Json::parse(const std::string& text) {
    return Json(cJSON_ParseWithLength(text.data(), text.size()));
}

std::string json_dump(const cJSON* j) {
    if (!j) return "null";
    char* s = cJSON_PrintUnformatted(j);
    if (!s) return "null";
    std::string r(s);
    cJSON_free(s);
    return r;
}

std::string Json::dump() const { return json_dump(p_); }

static std::string join(const std::string& path, const char* key) {
    return path.empty() ? std::string(key) : path + "." + key;
}

bool jget_int(const cJSON* obj, const char* key, int64_t min, int64_t max, int64_t& out, Errors& errs,
              const std::string& path, bool required) {
    const cJSON* it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!it || cJSON_IsNull(it)) {
        if (required) errs.push_back({join(path, key), "required"});
        return false;
    }
    if (!cJSON_IsNumber(it)) {
        errs.push_back({join(path, key), "type"});
        return false;
    }
    double d = it->valuedouble;
    if (!std::isfinite(d) || d != std::floor(d)) {
        errs.push_back({join(path, key), "type"});
        return false;
    }
    if (d < static_cast<double>(min) || d > static_cast<double>(max)) {
        errs.push_back({join(path, key), "range"});
        return false;
    }
    out = static_cast<int64_t>(d);
    return true;
}

bool jget_bool(const cJSON* obj, const char* key, bool& out, Errors& errs, const std::string& path, bool required) {
    const cJSON* it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!it || cJSON_IsNull(it)) {
        if (required) errs.push_back({join(path, key), "required"});
        return false;
    }
    if (!cJSON_IsBool(it)) {
        errs.push_back({join(path, key), "type"});
        return false;
    }
    out = cJSON_IsTrue(it);
    return true;
}

bool jget_str(const cJSON* obj, const char* key, size_t max_len, std::string& out, Errors& errs,
              const std::string& path, bool required, bool allow_empty) {
    const cJSON* it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!it || cJSON_IsNull(it)) {
        if (required) errs.push_back({join(path, key), "required"});
        return false;
    }
    if (!cJSON_IsString(it) || !it->valuestring) {
        errs.push_back({join(path, key), "type"});
        return false;
    }
    std::string v = it->valuestring;
    if (v.size() > max_len || (!allow_empty && v.empty())) {
        errs.push_back({join(path, key), "length"});
        return false;
    }
    if (!utf8_valid(v) || has_control_chars(v)) {
        errs.push_back({join(path, key), "format"});
        return false;
    }
    out = v;
    return true;
}

bool utf8_valid(const std::string& s) {
    size_t i = 0, n = s.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len;
        uint32_t cp;
        if (c < 0x80) {
            ++i;
            continue;
        } else if ((c & 0xE0) == 0xC0) {
            len = 2;
            cp = c & 0x1F;
        } else if ((c & 0xF0) == 0xE0) {
            len = 3;
            cp = c & 0x0F;
        } else if ((c & 0xF8) == 0xF0) {
            len = 4;
            cp = c & 0x07;
        } else {
            return false;
        }
        if (i + len > n) return false;
        for (size_t k = 1; k < len; ++k) {
            unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
            (cp >= 0xD800 && cp <= 0xDFFF)) {
            return false;
        }
        i += len;
    }
    return true;
}

bool has_control_chars(const std::string& s) {
    for (unsigned char c : s) {
        if (c < 0x20 || c == 0x7F) return true;
    }
    return false;
}

void jadd_str(cJSON* o, const char* k, const std::string& v) { cJSON_AddStringToObject(o, k, v.c_str()); }
void jadd_int(cJSON* o, const char* k, int64_t v) { cJSON_AddNumberToObject(o, k, static_cast<double>(v)); }
void jadd_bool(cJSON* o, const char* k, bool v) { cJSON_AddBoolToObject(o, k, v); }
void jadd_null(cJSON* o, const char* k) { cJSON_AddNullToObject(o, k); }

}  // namespace gc
