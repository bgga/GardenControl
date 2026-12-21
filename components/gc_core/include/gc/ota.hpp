// Firmware update (OTA) logic shared by the device, the simulator and the host tests (ADR-032).
// The platform writes the flash; this file decides what is accepted and when a new image is confirmed.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace gc {

struct StatusSnapshot;

// Every GardenControl image embeds one marker "GC-IMAGE-KIND:<kind>;" (controller or commissioning). The scanner
// finds it in the uploaded byte stream. It keeps its own copies of the markers obfuscated, so the plaintext marker
// of the *other* kind never appears in an image.
enum class ImageKind : uint8_t { Unknown, Controller, Commissioning, Ambiguous };
const char* to_string(ImageKind k);

class ImageKindScanner {
public:
    ImageKindScanner();
    void feed(const uint8_t* data, size_t len);
    // Unknown: no marker; Ambiguous: both markers (never valid).
    ImageKind kind() const;

private:
    std::string tail_;
    std::string markers_[2];
    bool found_[2] = {false, false};
};

// Decision after booting a new image that the bootloader runs on trial (pending verification).
struct OtaHealthInput {
    uint64_t uptime_ms = 0;
    bool relays_ok = false;     // relay expander initialised and no output in an unknown state
    bool storage_ok = false;    // NVS usable
    bool config_ok = false;     // configuration loaded (or empty on first start), not corrupt
    bool http_ok = false;       // local web server started (the only way to upload a fix)
    bool engine_alive = false;  // engine snapshot refreshed recently
};
// Judges a running image from the engine's snapshot (nullptr: nothing published yet). An output that is on is no fault:
// the user may be watering during the trial, and a rollback would close the valve and drop the new version (audit F-2).
OtaHealthInput ota_health_input(const StatusSnapshot* snap, uint64_t now_ms, bool relays_initialised, bool storage_ok,
                                bool http_ok);
enum class OtaVerdict : uint8_t { Wait, Valid, Invalid };
const char* to_string(OtaVerdict v);
// Valid once every check holds for confirm_after_ms of uptime; Invalid when a check still fails at the deadline.
// Network link is not required: a cable may legitimately be unplugged.
OtaVerdict ota_health(const OtaHealthInput& in, uint64_t confirm_after_ms, uint64_t deadline_ms);

}  // namespace gc
