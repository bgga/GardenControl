#include "gc/ota.hpp"

#include <algorithm>

#include "gc/controller.hpp"

namespace gc {

namespace {

constexpr uint8_t kXor = 0x5A;
// "GC-IMAGE-KIND:controller;" and "GC-IMAGE-KIND:commissioning;", each byte XOR 0x5A (see header).
constexpr uint8_t kCtrl[] = {0x1d, 0x19, 0x77, 0x13, 0x17, 0x1b, 0x1d, 0x1f, 0x77, 0x11, 0x13, 0x14, 0x1e,
                             0x60, 0x39, 0x35, 0x34, 0x2e, 0x28, 0x35, 0x36, 0x36, 0x3f, 0x28, 0x61};
constexpr uint8_t kComm[] = {0x1d, 0x19, 0x77, 0x13, 0x17, 0x1b, 0x1d, 0x1f, 0x77, 0x11, 0x13, 0x14, 0x1e, 0x60,
                             0x39, 0x35, 0x37, 0x37, 0x33, 0x29, 0x29, 0x33, 0x35, 0x34, 0x33, 0x34, 0x3d, 0x61};

std::string decode(const uint8_t* p, size_t n) {
    std::string s(n, '\0');
    for (size_t i = 0; i < n; ++i) s[i] = static_cast<char>(p[i] ^ kXor);
    return s;
}

}  // namespace

const char* to_string(ImageKind k) {
    switch (k) {
        case ImageKind::Controller: return "controller";
        case ImageKind::Commissioning: return "commissioning";
        case ImageKind::Ambiguous: return "ambiguous";
        default: return "unknown";
    }
}

const char* to_string(OtaVerdict v) {
    switch (v) {
        case OtaVerdict::Valid: return "valid";
        case OtaVerdict::Invalid: return "invalid";
        default: return "wait";
    }
}

ImageKindScanner::ImageKindScanner() {
    markers_[0] = decode(kCtrl, sizeof kCtrl);
    markers_[1] = decode(kComm, sizeof kComm);
}

void ImageKindScanner::feed(const uint8_t* data, size_t len) {
    if (len == 0) return;
    // Search the previous tail plus the new chunk, so a marker split across chunks is found.
    std::string window = tail_;
    window.append(reinterpret_cast<const char*>(data), len);
    for (int i = 0; i < 2; ++i) {
        if (!found_[i] && window.find(markers_[i]) != std::string::npos) found_[i] = true;
    }
    const size_t keep = markers_[1].size() - 1;  // the longest marker
    tail_ = window.size() > keep ? window.substr(window.size() - keep) : window;
}

ImageKind ImageKindScanner::kind() const {
    if (found_[0] && found_[1]) return ImageKind::Ambiguous;
    if (found_[0]) return ImageKind::Controller;
    if (found_[1]) return ImageKind::Commissioning;
    return ImageKind::Unknown;
}

OtaHealthInput ota_health_input(const StatusSnapshot* snap, uint64_t now_ms, bool relays_initialised, bool storage_ok,
                                bool http_ok) {
    constexpr uint64_t kSnapshotMaxAgeMs = 5000;  // the engine publishes at least once per second
    OtaHealthInput in;
    in.uptime_ms = now_ms;
    in.relays_ok = relays_initialised && snap &&
                   std::none_of(snap->outputs.begin(), snap->outputs.end(),
                                [](const OutputChannelState& c) { return c.state == OutState::Unknown; });
    in.storage_ok = storage_ok;
    in.config_ok = snap && !snap->boot.config_corrupt;
    in.http_ok = http_ok;
    // Published by another thread: it may be newer than now_ms.
    in.engine_alive = snap && (snap->taken_ms >= now_ms || now_ms - snap->taken_ms < kSnapshotMaxAgeMs);
    return in;
}

OtaVerdict ota_health(const OtaHealthInput& in, uint64_t confirm_after_ms, uint64_t deadline_ms) {
    const bool healthy = in.relays_ok && in.storage_ok && in.config_ok && in.http_ok && in.engine_alive;
    if (healthy && in.uptime_ms >= confirm_after_ms) return OtaVerdict::Valid;
    if (!healthy && in.uptime_ms >= deadline_ms) return OtaVerdict::Invalid;
    return OtaVerdict::Wait;
}

}  // namespace gc
