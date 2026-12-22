#include "gcp/oled.hpp"

#include <algorithm>
#include <cstring>

#include "esp_log.h"
#include "sdkconfig.h"

namespace gcp {

static const char* TAG = "gc.oled";

// Commands common to both controllers, from the SSD1306 driver of ESP-IDF (esp_lcd_panel_ssd1306.c) and the generic
// sequences of u8g2 (u8x8_d_ssd1306_128x64_noname.c). Page addressing is the only mode the SH1106 has. HIL-39.
bool OledPanel::begin(gc::DisplayChip chip, uint8_t address, bool rotate, uint8_t& found) {
    end();
    i2c_master_bus_config_t bc = {};
    bc.i2c_port = -1;
    bc.sda_io_num = static_cast<gpio_num_t>(CONFIG_GC_OLED_SDA_GPIO);
    bc.scl_io_num = static_cast<gpio_num_t>(CONFIG_GC_OLED_SCL_GPIO);
    bc.clk_source = I2C_CLK_SRC_DEFAULT;
    bc.glitch_ignore_cnt = 7;
    bc.flags.enable_internal_pullup = 1;  // the modules have their own; harmless backup
    esp_err_t e = i2c_new_master_bus(&bc, &bus_);
    if (e != ESP_OK) {
        ESP_LOGW(TAG, "bus: %s", esp_err_to_name(e));
        bus_ = nullptr;
        return false;
    }
    for (const uint8_t a : {uint8_t{0x3C}, uint8_t{0x3D}}) {
        if ((address != 0 && address != a) || i2c_master_probe(bus_, a, CONFIG_GC_OLED_TIMEOUT_MS) != ESP_OK) continue;
        i2c_device_config_t dc = {};
        dc.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        dc.device_address = a;
        dc.scl_speed_hz = CONFIG_GC_OLED_FREQ_HZ;
        if (i2c_master_bus_add_device(bus_, &dc, &dev_) != ESP_OK) dev_ = nullptr;
        found = a;
        break;
    }
    if (!dev_) {
        end();
        return false;
    }
    const bool sh1106 = chip == gc::DisplayChip::Sh1106;
    column_offset_ = sh1106 ? 2 : 0;  // the SH1106 has 132 columns, the panel shows the middle 128
    const uint8_t init[] = {
        0xAE,                                             // off while the settings change
        0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,         // clock, 64 rows, no offset, first line 0
        static_cast<uint8_t>(rotate ? 0xA0 : 0xA1),       // columns
        static_cast<uint8_t>(rotate ? 0xC0 : 0xC8),       // rows
        0xDA, 0x12, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6};  // pins, pre-charge, VCOMH, image from RAM, not inverted
    const uint8_t supply_sh1106[] = {0xAD, 0x8B};              // DC-DC converter on
    const uint8_t supply_ssd1306[] = {0x8D, 0x14, 0x20, 0x02};  // charge pump on, page addressing
    const bool ok = commands(init, sizeof init) && (sh1106 ? commands(supply_sh1106, sizeof supply_sh1106) : commands(supply_ssd1306, sizeof supply_ssd1306));
    if (!ok) end();
    return ok;
}

bool OledPanel::commands(const uint8_t* cmd, size_t n) {
    uint8_t buf[32] = {0x00};  // control byte: only commands follow
    if (!dev_ || n >= sizeof buf) return false;
    std::memcpy(buf + 1, cmd, n);
    return i2c_master_transmit(dev_, buf, n + 1, CONFIG_GC_OLED_TIMEOUT_MS) == ESP_OK;
}

bool OledPanel::write_page(uint8_t page, const uint8_t* data) {
    const uint8_t at[] = {static_cast<uint8_t>(0xB0 | page), static_cast<uint8_t>(column_offset_ & 0x0F), static_cast<uint8_t>(0x10 | column_offset_ >> 4)};
    if (!commands(at, sizeof at)) return false;
    uint8_t buf[1 + gc::Canvas::kWidth] = {0x40};  // control byte: only image data follows
    std::memcpy(buf + 1, data, gc::Canvas::kWidth);
    return i2c_master_transmit(dev_, buf, sizeof buf, CONFIG_GC_OLED_TIMEOUT_MS) == ESP_OK;
}

bool OledPanel::set_contrast(uint8_t value) {
    const uint8_t c[] = {0x81, value};
    return commands(c, sizeof c);
}

bool OledPanel::set_power(bool on) {
    const uint8_t c[] = {static_cast<uint8_t>(on ? 0xAF : 0xAE)};
    return commands(c, sizeof c);
}

void OledPanel::end() {
    if (dev_) i2c_master_bus_rm_device(dev_);
    if (bus_) i2c_del_master_bus(bus_);
    dev_ = nullptr;
    bus_ = nullptr;
}

}  // namespace gcp
