// SH1106 / SSD1306 128x64 panel on an I2C bus of its own (ADR-061), never the bus of the relays and the RTC. The bus is
// opened on the first use: with the display switched off its pins stay untouched.
#pragma once

#include "driver/i2c_master.h"
#include "gc/display.hpp"

namespace gcp {

struct App;

class OledPanel : public gc::IDisplayPanel {
public:
    bool begin(gc::DisplayChip chip, uint8_t address, bool rotate, uint8_t& found) override;
    bool write_page(uint8_t page, const uint8_t* data) override;
    bool set_contrast(uint8_t value) override;
    bool set_power(bool on) override;
    void end() override;

private:
    bool commands(const uint8_t* cmd, size_t n);

    i2c_master_bus_handle_t bus_ = nullptr;
    i2c_master_dev_handle_t dev_ = nullptr;
    uint8_t column_offset_ = 0;
};

// Controller firmware: task below every other one. nullptr before start.
void display_start(App& a);
gc::DisplayRunner* display_runner();
uint32_t display_stack_free();

}  // namespace gcp
