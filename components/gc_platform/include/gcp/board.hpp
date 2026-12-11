// Board bring-up shared by the controller and commissioning firmware.
#pragma once

#include <memory>
#include <string>

#include "gc/config.hpp"
#include "gc/controller.hpp"
#include "gcp/drivers.hpp"

namespace gcp {

struct Board {
    I2cBus i2c;
    Tca9554Relays relays;
    GpioInputs inputs;
    Pcf85063 rtc;
    EspClock clock;
    EspRandom rng;
    SignalHw signals;  // status LED + buzzer (informational, ADR-030)
    bool i2c_ok = false;
    bool relays_ok = false;
    bool inputs_ok = false;
    bool rtc_present = false;
    bool rtc_valid = false;
    bool nvs_ok = false;
    std::string reset_reason;
    bool reset_abnormal = false;
};

// Must be the first thing app_main calls: drives the buzzer pin low, initialises I2C and forces all
// relays OFF using the safe TCA9554 sequence, registers a shutdown handler, switches the status LED off
// (a WS2812 keeps its colour across an MCU reset) and keeps the buzzer silent, initialises NVS,
// seeds the RNG and restores system time from the RTC when valid.
Board& board_early_init();
Board& board();

gc::Inventory board_inventory();
const char* reset_reason_str(int reason);

// Bench test only (reset_test restart_raw): esp_restart() without the relays-off shutdown handler.
void board_disable_shutdown_off();

}  // namespace gcp
