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
    // Asynchronous drivers (Modbus worker): true while an accepted command is not yet applied and
    // verified on the device. Until then nothing else may be switched on (break-before-make).
    virtual bool pending() { return false; }
    // Outputs on a field bus (Modbus): they can stay latched when the bus or the controller fails, so
    // zones on them require a local master valve (docs/SAFETY.md, ADR-023).
    virtual bool remote() const { return false; }
    // Times the driver found its hardware reset (e.g. I/O expander POR) and re-initialised it.
    virtual uint32_t reset_count() const { return 0; }
};

class IInputDriver {
public:
    virtual ~IInputDriver() = default;
    virtual uint8_t channel_count() const = 0;
    // Raw electrical level per channel (bit i = channel i+1), before NO/NC inversion.
    // For the Waveshare board the raw level is already converted to "active" (input energised).
    virtual HalStatus read(uint32_t& mask) = 0;
};

// Counts the pulses of one digital input in hardware (flow meter, ADR-063). Used by one thread.
class IPulseCounter {
public:
    virtual ~IPulseCounter() = default;
    // Starts counting on an input (1-based), 0 = stops. false = not possible.
    virtual bool select(uint8_t channel) = 0;
    // Pulses counted since select(), modulo 2^32. Never waits.
    virtual bool read(uint32_t& pulses) = 0;
};

// Monotonic + wall clock source.
class IClock {
public:
    virtual ~IClock() = default;
    virtual uint64_t mono_ms() = 0;
    virtual WallTime wall() = 0;
};

}  // namespace gc
