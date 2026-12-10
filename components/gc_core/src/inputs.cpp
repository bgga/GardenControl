#include "gc/inputs.hpp"

namespace gc {

void InputProcessor::configure(const std::vector<InputCfg>& cfg, uint8_t channels, uint64_t now_ms) {
    st_.assign(channels, InputState{});
    tr_.assign(channels, Track{});
    for (uint8_t i = 0; i < channels; ++i) {
        st_[i].channel = static_cast<uint8_t>(i + 1);
        st_[i].changed_ms = now_ms;
    }
    for (const auto& c : cfg) {
        if (c.channel < 1 || c.channel > channels) continue;
        InputState& s = st_[c.channel - 1];
        s.configured = true;
        s.enabled = c.enabled;
        s.function = c.function;
        tr_[c.channel - 1].debounce_ms = c.debounce_ms;
        tr_[c.channel - 1].invert = c.invert;
    }
}

void InputProcessor::update(uint32_t raw_mask, bool ok, uint64_t now_ms, std::vector<InputChange>& changes) {
    for (size_t i = 0; i < st_.size(); ++i) {
        InputState& s = st_[i];
        Track& t = tr_[i];
        if (!ok) {
            s.valid = false;
            t.started = false;
            continue;
        }
        bool raw = (raw_mask >> i) & 1u;
        bool logical = t.invert ? !raw : raw;
        s.raw = raw;
        if (!s.valid) {
            // First valid sample after start/error: accept only once stable for debounce time.
            if (!t.started || logical != t.candidate) {
                t.started = true;
                t.candidate = logical;
                t.since_ms = now_ms;
            }
            if (now_ms - t.since_ms >= t.debounce_ms) {
                s.valid = true;
                s.active = logical;
                s.changed_ms = now_ms;
            }
            continue;
        }
        if (logical == s.active) {
            t.candidate = logical;
            t.since_ms = now_ms;
            continue;
        }
        if (logical != t.candidate) {
            t.candidate = logical;
            t.since_ms = now_ms;
        }
        if (now_ms - t.since_ms >= t.debounce_ms) {
            s.active = logical;
            s.changed_ms = now_ms;
            if (s.configured && s.enabled) changes.push_back({s.channel, s.active});
        }
    }
}

bool InputProcessor::function_active(InputFunction f) const {
    for (const auto& s : st_)
        if (s.configured && s.enabled && s.function == f && s.valid && s.active) return true;
    return false;
}

bool InputProcessor::function_active_or_unknown(InputFunction f) const {
    for (const auto& s : st_)
        if (s.configured && s.enabled && s.function == f && (!s.valid || s.active)) return true;
    return false;
}

bool InputProcessor::function_configured(InputFunction f) const {
    for (const auto& s : st_)
        if (s.configured && s.enabled && s.function == f) return true;
    return false;
}

}  // namespace gc
