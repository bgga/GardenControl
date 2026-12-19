// Bench monitor of a Modbus RTU relay module (ADR-023, CONFIG_GC_MODBUS_ENABLE, off in release images).
//
// External (Modbus) outputs are LOCKED in this firmware: the worker only reads the module (coil status,
// version) and never writes to the bus; the module is not registered in SafeOutputs, so no zone can be
// mapped to it. Unlocking requires a code change after the hardware gate (HIL-13) has passed.
// While this option is on, the monitor owns the RS485 port and the RS485 manager (ADR-052) is unavailable.
#pragma once

struct cJSON;

namespace gcp {

class EspClock;

// Starts the monitor-only Modbus worker task when CONFIG_GC_MODBUS_ENABLE is set. Safe to call once.
void modbus_start(EspClock& clock);
// Adds a "modbus" object to the diagnostics JSON (enabled=false when the feature is off).
void modbus_diag(cJSON* o);

}  // namespace gcp
