// Small RAII + validation helpers around cJSON.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "cJSON.h"

namespace gc {

class Json {
public:
    static constexpr int kMaxDepth = 16;  // documents deeper than this are rejected unparsed
    // ~40 B per cJSON node on ESP32: bounds the parse tree of any request (largest valid config ~2.5k).
    static constexpr size_t kMaxValues = 4096;
    Json() = default;
    explicit Json(cJSON* p) : p_(p) {}
    ~Json() { reset(); }
    Json(const Json&) = delete;
    Json& operator=(const Json&) = delete;
    Json(Json&& o) noexcept : p_(o.p_) { o.p_ = nullptr; }
    Json& operator=(Json&& o) noexcept {
        if (this != &o) {
            reset();
            p_ = o.p_;
            o.p_ = nullptr;
        }
        return *this;
    }
    static Json parse(const std::string& text);  // null on error
    static Json object() { return Json(cJSON_CreateObject()); }
    static Json array() { return Json(cJSON_CreateArray()); }
    cJSON* get() const { return p_; }
    cJSON* release() {
        cJSON* p = p_;
        p_ = nullptr;
        return p;
    }
    void reset() {
        if (p_) cJSON_Delete(p_);
        p_ = nullptr;
    }
    explicit operator bool() const { return p_ != nullptr; }
    std::string dump() const;

private:
    cJSON* p_ = nullptr;
};

std::string json_dump(const cJSON* j);

struct FieldError {
    std::string path;
    std::string code;  // stable code: required, type, range, length, duplicate, unknown_ref, format, ...
};
using Errors = std::vector<FieldError>;

// Typed getters with validation; append to errs on failure. Return true when a value was read.
bool jget_int(const cJSON* obj, const char* key, int64_t min, int64_t max, int64_t& out, Errors& errs,
              const std::string& path, bool required);
bool jget_num(const cJSON* obj, const char* key, double min, double max, double& out, Errors& errs, const std::string& path,
              bool required);
bool jget_bool(const cJSON* obj, const char* key, bool& out, Errors& errs, const std::string& path, bool required);
bool jget_str(const cJSON* obj, const char* key, size_t max_len, std::string& out, Errors& errs,
              const std::string& path, bool required, bool allow_empty = true);

bool utf8_valid(const std::string& s);
bool has_control_chars(const std::string& s);

// Builders.
void jadd_str(cJSON* o, const char* k, const std::string& v);
void jadd_int(cJSON* o, const char* k, int64_t v);
void jadd_num(cJSON* o, const char* k, double v);
void jadd_bool(cJSON* o, const char* k, bool v);
void jadd_null(cJSON* o, const char* k);

}  // namespace gc
