// Digital input processing: NO/NC inversion and debounce. Pure logic, engine-owned.
#pragma once

#include <cstdint>
#include <vector>

#include "gc/config.hpp"

namespace gc {

struct InputState {
    uint8_t channel = 0;
    bool configured = false;
    bool enabled = false;
    bool raw = false;       // electrical "active" level from the driver
    bool active = false;    // debounced logical state after NO/NC inversion
    bool valid = false;     // false until the first stable read / after read errors
    InputFunction function = InputFunction::None;
    uint64_t changed_ms = 0;
};

struct InputChange {
    uint8_t channel;
    bool active;
};

class InputProcessor {
public:
    void configure(const std::vector<InputCfg>& cfg, uint8_t channels, uint64_t now_ms);
    // Feed one raw sample. `ok == false` invalidates all inputs (read failure).
    void update(uint32_t raw_mask, bool ok, uint64_t now_ms, std::vector<InputChange>& changes);
    const std::vector<InputState>& states() const { return st_; }
    bool function_active(InputFunction f) const;
    bool function_configured(InputFunction f) const;
    // How long an input with this function has been active without a break (0 = none is active or readable).
    uint64_t function_active_ms(InputFunction f, uint64_t now_ms) const;
    // True when an enabled input with this function is active OR its state is unknown (fail-safe).
    bool function_active_or_unknown(InputFunction f) const;
    // True when every enabled input with a function has a debounced state (after start or a read error).
    bool all_valid() const;

private:
    struct Track {
        bool candidate = false;
        bool started = false;
        uint64_t since_ms = 0;
        uint16_t debounce_ms = 50;
        bool invert = false;
    };
    std::vector<InputState> st_;
    std::vector<Track> tr_;
};

}  // namespace gc
