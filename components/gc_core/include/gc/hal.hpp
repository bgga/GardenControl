// Hardware abstraction interfaces. Implementations: TCA9554 (target), fake/simulated (host).
#pragma once

#include <cstdint>
#include <string>

#include "gc/common.hpp"

namespace gc {

class IOutputDriver {
public:
    virtual ~IOutputDriver() = default;
    virtual const char* id() const = 0;
    virtual uint8_t channel_count() const = 0;
    virtual bool simulated() const = 0;
    // Set a single channel (1-based). Must not change other channels' states.
    virtual HalStatus set(uint8_t channel, bool on) = 0;
    // Switch every channel of this driver off in one operation where possible.
    virtual HalStatus all_off() = 0;
    // Read back the driver's latched output register (bit i = channel i+1).
    // NOTE: a register readback is logical confirmation only, never proof of physical contact state.
    virtual HalStatus read_back(uint32_t& mask) = 0;
};

class IInputDriver {
public:
    virtual ~IInputDriver() = default;
    virtual uint8_t channel_count() const = 0;
    // Raw electrical level per channel (bit i = channel i+1), before NO/NC inversion.
    // For the Waveshare board the raw level is already converted to "active" (input energised).
    virtual HalStatus read(uint32_t& mask) = 0;
};

// Monotonic + wall clock source.
class IClock {
public:
    virtual ~IClock() = default;
    virtual uint64_t mono_ms() = 0;
    virtual WallTime wall() = 0;
};

}  // namespace gc
