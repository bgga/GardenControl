#include <sys/time.h>

#include <cstring>
#include <ctime>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/rmt_tx.h"
#include "esp_log.h"
#include "bootloader_random.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "gc/tz.hpp"
#include "gcp/drivers.hpp"
#include "nvs.h"
#include "sdkconfig.h"

namespace gcp {

static const char* TAG = "gc.drv";

// ---------------------------------------------------------------- I2C bus
esp_err_t I2cBus::init(int sda, int scl) {
    i2c_master_bus_config_t cfg = {};
    cfg.i2c_port = -1;
    cfg.sda_io_num = static_cast<gpio_num_t>(sda);
    cfg.scl_io_num = static_cast<gpio_num_t>(scl);
    cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    cfg.glitch_ignore_cnt = 7;
    cfg.flags.enable_internal_pullup = 1;  // board pull-ups expected; internal ones are harmless backup
    return i2c_new_master_bus(&cfg, &bus_);
}

esp_err_t I2cBus::add(uint16_t addr, uint32_t hz, i2c_master_dev_handle_t* out) {
    i2c_device_config_t dc = {};
    dc.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dc.device_address = addr;
    dc.scl_speed_hz = hz;
    return i2c_master_bus_add_device(bus_, &dc, out);
}

esp_err_t I2cBus::probe(uint16_t addr) {
    if (!bus_) return ESP_ERR_INVALID_STATE;
    return i2c_master_probe(bus_, addr, CONFIG_GC_I2C_TIMEOUT_MS);
}

// ---------------------------------------------------------------- TCA9554
esp_err_t Tca9554Relays::write_reg(uint8_t reg, uint8_t v) {
    uint8_t buf[2] = {reg, v};
    esp_err_t e = i2c_master_transmit(dev_, buf, 2, CONFIG_GC_I2C_TIMEOUT_MS);
    if (e != ESP_OK) ++errors_;
    return e;
}

esp_err_t Tca9554Relays::read_reg(uint8_t reg, uint8_t& v) {
    if (!dev_) return ESP_ERR_INVALID_STATE;
    esp_err_t e = i2c_master_transmit_receive(dev_, &reg, 1, &v, 1, CONFIG_GC_I2C_TIMEOUT_MS);
    if (e != ESP_OK) ++errors_;
    return e;
}

esp_err_t Tca9554Relays::safe_config() {
    // Order matters: the output latch powers up as 0xFF. Writing CONFIG first would drive all
    // relay pins high. Always clear OUTPUT before (re)configuring directions.
    esp_err_t e = write_reg(kRegOutput, 0x00);
    if (e != ESP_OK) return e;
    shadow_ = 0;
    e = write_reg(kRegPolarity, 0x00);
    if (e != ESP_OK) return e;
    e = write_reg(kRegConfig, 0x00);
    if (e != ESP_OK) return e;
    uint8_t out = 0xFF, cfg = 0xFF;
    if (read_reg(kRegOutput, out) != ESP_OK || read_reg(kRegConfig, cfg) != ESP_OK) return ESP_FAIL;
    if (out != 0x00 || cfg != 0x00) {
        ESP_LOGE(TAG, "TCA9554 verify failed out=0x%02x cfg=0x%02x", out, cfg);
        return ESP_ERR_INVALID_RESPONSE;
    }
    return ESP_OK;
}

esp_err_t Tca9554Relays::init(I2cBus& bus, uint8_t addr) {
    std::lock_guard<std::mutex> lk(mu_);
    esp_err_t e = bus.add(addr, CONFIG_GC_I2C_FREQ_HZ, &dev_);
    if (e != ESP_OK) {
        dev_ = nullptr;
        return e;
    }
    for (int attempt = 0; attempt < 3; ++attempt) {
        e = safe_config();
        if (e == ESP_OK) break;
    }
    init_ok_ = e == ESP_OK;
    return e;
}

gc::HalStatus Tca9554Relays::set(uint8_t channel, bool on) {
    if (channel < 1 || channel > 8) return gc::HalStatus::NotAvailable;
    std::lock_guard<std::mutex> lk(mu_);
    if (!dev_) return gc::HalStatus::NotAvailable;
    uint8_t bit = static_cast<uint8_t>(1u << (channel - 1));
    uint8_t next = on ? static_cast<uint8_t>(shadow_ | bit) : static_cast<uint8_t>(shadow_ & ~bit);
    esp_err_t e = write_reg(kRegOutput, next);
    if (e != ESP_OK && !on) e = write_reg(kRegOutput, next);  // OFF is retried once (safe direction)
    if (e != ESP_OK) return e == ESP_ERR_TIMEOUT ? gc::HalStatus::Timeout : gc::HalStatus::Error;
    shadow_ = next;
    return gc::HalStatus::Ok;
}

gc::HalStatus Tca9554Relays::all_off() {
    std::lock_guard<std::mutex> lk(mu_);
    if (!dev_) return gc::HalStatus::NotAvailable;
    esp_err_t e = write_reg(kRegOutput, 0x00);
    if (e != ESP_OK) e = write_reg(kRegOutput, 0x00);  // one retry: a single glitch must not defeat STOP
    if (e != ESP_OK) return gc::HalStatus::Error;
    shadow_ = 0;
    // Make sure pins are still outputs (expander might have been reset by a supply glitch).
    uint8_t cfg = 0xFF;
    if (read_reg(kRegConfig, cfg) != ESP_OK) return gc::HalStatus::Error;
    if (cfg != 0x00) {
        ++reinit_count_;
        if (safe_config() != ESP_OK) return gc::HalStatus::Error;
    }
    return gc::HalStatus::Ok;
}

gc::HalStatus Tca9554Relays::read_back(uint32_t& mask) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!dev_) return gc::HalStatus::NotAvailable;
    uint8_t cfg = 0xFF, out = 0, in = 0;
    (void)in;
    if (read_reg(kRegConfig, cfg) != ESP_OK) return gc::HalStatus::Error;
    if (cfg != 0x00) {
        // Expander lost its configuration (POR). Re-apply the safe sequence; outputs are now OFF,
        // which the engine detects as a mismatch if it believed a zone was on.
        ++reinit_count_;
        ESP_LOGE(TAG, "TCA9554 config lost (0x%02x) - re-initialising, outputs forced off", cfg);
        if (safe_config() != ESP_OK) return gc::HalStatus::Error;
        mask = 0;
        return gc::HalStatus::Ok;
    }
    if (read_reg(kRegOutput, out) != ESP_OK) return gc::HalStatus::Error;
    mask = out;
#if CONFIG_GC_TCA9554_VERIFY_PIN_LEVELS
    if (read_reg(kRegInput, in) != ESP_OK) return gc::HalStatus::Error;
    if (in != out) {
        // Pin level disagrees with the latch: report the pin level so the engine flags a mismatch.
        ESP_LOGW(TAG, "TCA9554 pin levels 0x%02x differ from latch 0x%02x", in, out);
        mask = in;
    }
#endif
    if (out != shadow_) {
        ESP_LOGW(TAG, "TCA9554 latch 0x%02x differs from shadow 0x%02x", out, shadow_);
    }
    return gc::HalStatus::Ok;
}

#if CONFIG_GC_COMMISSIONING || CONFIG_GC_BENCH_FAULT_INJECT
esp_err_t Tca9554Relays::retarget_for_test(uint16_t addr) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!dev_) return ESP_ERR_INVALID_STATE;
    return i2c_master_device_change_address(dev_, addr, CONFIG_GC_I2C_TIMEOUT_MS);
}
#endif

void Tca9554Relays::emergency_off() {
    if (!dev_) return;
    // No mutex: may be called from a shutdown handler while another task holds it.
    uint8_t buf[2] = {kRegOutput, 0x00};
    i2c_master_transmit(dev_, buf, 2, CONFIG_GC_I2C_TIMEOUT_MS);
}

// ---------------------------------------------------------------- DI
esp_err_t GpioInputs::init(int first_gpio, bool active_low) {
    first_ = first_gpio;
    active_low_ = active_low;
    gpio_config_t c = {};
    for (int i = 0; i < 8; ++i) c.pin_bit_mask |= 1ULL << (first_ + i);
    c.mode = GPIO_MODE_INPUT;
    c.pull_up_en = GPIO_PULLUP_ENABLE;
    c.pull_down_en = GPIO_PULLDOWN_DISABLE;
    c.intr_type = GPIO_INTR_DISABLE;
    esp_err_t e = gpio_config(&c);
    ok_ = e == ESP_OK;
    return e;
}

gc::HalStatus GpioInputs::read(uint32_t& mask) {
    if (!ok_) return gc::HalStatus::NotAvailable;
    uint32_t levels = 0, m = 0;
    for (int i = 0; i < 8; ++i) {
        int lv = gpio_get_level(static_cast<gpio_num_t>(first_ + i));
        if (lv) levels |= 1u << i;
        bool energised = active_low_ ? lv == 0 : lv != 0;
        if (energised) m |= 1u << i;
    }
    last_levels_ = levels;
    mask = m;
    return gc::HalStatus::Ok;
}

// ---------------------------------------------------------------- pulse counter
bool PulseCounter::select(uint8_t channel) {
    stop();
    if (channel == 0) return true;
    const esp_err_t e = channel <= in_.channel_count() ? start(channel) : ESP_ERR_INVALID_ARG;
    if (e == ESP_OK) return true;
    ESP_LOGE(TAG, "pulse counter on DI%u: %s", static_cast<unsigned>(channel), esp_err_to_name(e));
    stop();
    return false;
}

esp_err_t PulseCounter::start(uint8_t channel) {
    static constexpr int kLimit = 32767;  // the counter has 16 bits; accum_count extends it at every wrap
    pcnt_unit_config_t uc = {};
    uc.low_limit = -kLimit;
    uc.high_limit = kLimit;
    uc.flags.accum_count = 1;
    esp_err_t e = pcnt_new_unit(&uc, &unit_);
    if (e != ESP_OK) return e;
    // Near the longest the filter can do (12.8 us). A turbine sensor stays below 1 kHz, i.e. 500 us per level.
    pcnt_glitch_filter_config_t fc = {};
    fc.max_glitch_ns = 10000;
    e = pcnt_unit_set_glitch_filter(unit_, &fc);
    if (e != ESP_OK) return e;
    gpio_ = in_.gpio(channel);
    pcnt_chan_config_t cc = {};
    cc.edge_gpio_num = gpio_;
    cc.level_gpio_num = -1;
    e = pcnt_new_channel(unit_, &cc, &chan_);
    if (e != ESP_OK) return e;
    // One edge per pulse: the one that energises the input.
    const pcnt_channel_edge_action_t up = PCNT_CHANNEL_EDGE_ACTION_INCREASE, hold = PCNT_CHANNEL_EDGE_ACTION_HOLD;
    e = in_.active_low() ? pcnt_channel_set_edge_action(chan_, hold, up) : pcnt_channel_set_edge_action(chan_, up, hold);
    if (e == ESP_OK) e = pcnt_unit_add_watch_point(unit_, kLimit);
    if (e == ESP_OK) e = pcnt_unit_enable(unit_);
    if (e != ESP_OK) return e;
    enabled_ = true;
    e = pcnt_unit_clear_count(unit_);  // the limits take effect with it
    return e == ESP_OK ? pcnt_unit_start(unit_) : e;
}

void PulseCounter::stop() {
    if (enabled_) {
        pcnt_unit_stop(unit_);
        pcnt_unit_disable(unit_);
        enabled_ = false;
    }
    if (chan_) {
        pcnt_del_channel(chan_);
        chan_ = nullptr;
        gpio_pullup_en(static_cast<gpio_num_t>(gpio_));  // switched off by the driver, needed by the digital input
    }
    if (unit_) {
        pcnt_del_unit(unit_);
        unit_ = nullptr;
    }
}

bool PulseCounter::read(uint32_t& pulses) {
    int v = 0;
    if (!enabled_ || pcnt_unit_get_count(unit_, &v) != ESP_OK) return false;
    pulses = static_cast<uint32_t>(v);
    return true;
}

// ---------------------------------------------------------------- PCF85063
static uint8_t bcd2bin(uint8_t v) { return static_cast<uint8_t>((v >> 4) * 10 + (v & 0x0F)); }
static uint8_t bin2bcd(int v) { return static_cast<uint8_t>(((v / 10) << 4) | (v % 10)); }

esp_err_t Pcf85063::init(I2cBus& bus, uint8_t addr) {
    if (bus.probe(addr) != ESP_OK) return ESP_ERR_NOT_FOUND;
    return bus.add(addr, CONFIG_GC_I2C_FREQ_HZ, &dev_);
}

// PCF85063A registers: 00h Control_1 (bit5 STOP, bit1 12_24, bit0 CAP_SEL), 03h RAM_byte, 04h..0Ah time.
static constexpr uint8_t kCtl1Stop = 0x20, kCtl1Mode12h = 0x02, kCtl1CapSel = 0x01;
// RAM_byte marker: the time was written by GardenControl (UTC, base year 2000). The vendor demo stores
// local time with base year 1970, which would otherwise decode as a plausible but wrong 20xx date.
static constexpr uint8_t kRtcMarker = 0xA5;
#ifdef CONFIG_GC_PCF85063_CAP_12P5
static constexpr uint8_t kCtl1Cap = kCtl1CapSel;
#else
static constexpr uint8_t kCtl1Cap = 0;
#endif

static bool bcd_ok(uint8_t v) { return (v & 0x0F) <= 9 && (v >> 4) <= 9; }

esp_err_t Pcf85063::read(int64_t& utc, bool& valid) {
    valid = false;
    if (!dev_) return ESP_ERR_INVALID_STATE;
    uint8_t reg = 0x00, b[11] = {};
    esp_err_t e = i2c_master_transmit_receive(dev_, &reg, 1, b, sizeof b, CONFIG_GC_I2C_TIMEOUT_MS);
    if (e != ESP_OK) return e;
    const uint8_t ctl1 = b[0], ram = b[3];
    const uint8_t* t = b + 4;
    bool osc_stopped = t[0] & 0x80;
    uint8_t s = t[0] & 0x7F, mi = t[1] & 0x7F, h = t[2] & 0x3F, d = t[3] & 0x3F, mo = t[5] & 0x1F, y = t[6];
    if (ram != kRtcMarker || (ctl1 & (kCtl1Stop | kCtl1Mode12h)) || osc_stopped || !bcd_ok(s) || !bcd_ok(mi) ||
        !bcd_ok(h) || !bcd_ok(d) || !bcd_ok(mo) || !bcd_ok(y)) {
        return ESP_OK;
    }
    int sec = bcd2bin(s), min = bcd2bin(mi), hour = bcd2bin(h), day = bcd2bin(d), mon = bcd2bin(mo);
    int year = 2000 + bcd2bin(y);
    static const uint8_t kDays[12] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (sec > 59 || min > 59 || hour > 23 || mon < 1 || mon > 12 || day < 1 || day > kDays[mon - 1] ||
        year < 2025 || year > 2099) {
        return ESP_OK;
    }
    utc = gc::days_from_civil(year, mon, day) * 86400 + hour * 3600 + min * 60 + sec;
    if (gc::civil_from_unix(utc).day != day) return ESP_OK;  // e.g. 29 Feb in a non-leap year
    valid = true;
    return ESP_OK;
}

esp_err_t Pcf85063::write(int64_t utc) {
    if (!dev_) return ESP_ERR_INVALID_STATE;
    gc::CivilTime c = gc::civil_from_unix(utc);
    if (c.year < 2025 || c.year > 2099) return ESP_ERR_INVALID_ARG;
    // Power-loss safe sequence: freeze the clock (STOP=1), write marker + time, release STOP. A write torn
    // by a power loss leaves STOP=1, which read() treats as invalid (never a plausible wrong time).
    // Writing seconds clears the oscillator-stop flag (bit 7 = 0); Control_1 also forces 24 h mode.
    uint8_t stop[2] = {0x00, static_cast<uint8_t>(kCtl1Stop | kCtl1Cap)};
    esp_err_t e = i2c_master_transmit(dev_, stop, sizeof stop, CONFIG_GC_I2C_TIMEOUT_MS);
    if (e != ESP_OK) return e;
    uint8_t buf[9] = {0x03,
                      kRtcMarker,
                      bin2bcd(c.second),
                      bin2bcd(c.minute),
                      bin2bcd(c.hour),
                      bin2bcd(c.day),
                      static_cast<uint8_t>(c.wday % 7),  // 0 = Sunday
                      bin2bcd(c.month),
                      bin2bcd(c.year - 2000)};
    e = i2c_master_transmit(dev_, buf, sizeof buf, CONFIG_GC_I2C_TIMEOUT_MS);
    if (e != ESP_OK) return e;
    uint8_t run[2] = {0x00, kCtl1Cap};
    return i2c_master_transmit(dev_, run, sizeof run, CONFIG_GC_I2C_TIMEOUT_MS);
}

// ---------------------------------------------------------------- clock / random / NVS
uint64_t EspClock::mono_ms() { return static_cast<uint64_t>(esp_timer_get_time() / 1000); }

gc::WallTime EspClock::wall() {
    gc::WallTime w;
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    w.utc = tv.tv_sec;
    w.valid = valid_ && tv.tv_sec > 1735689600;  // >= 2025-01-01
    return w;
}

static uint8_t s_seed[32];
static uint64_t s_counter = 0;
static std::mutex s_rng_mu;

void EspRandom::seed_at_boot() {
    uint8_t raw[64];
    bootloader_random_enable();
    esp_fill_random(raw, sizeof raw);
    bootloader_random_disable();
    gc::sha256(raw, sizeof raw, s_seed);
    std::memset(raw, 0, sizeof raw);
}

void EspRandom::fill(uint8_t* out, size_t n) {
    std::lock_guard<std::mutex> lk(s_rng_mu);
    size_t done = 0;
    while (done < n) {
        uint8_t block[32];
        uint32_t hw = esp_random();
        int64_t t = esp_timer_get_time();
        gc::Sha256 h;
        h.update(s_seed, sizeof s_seed);
        h.update(&s_counter, sizeof s_counter);
        h.update(&hw, sizeof hw);
        h.update(&t, sizeof t);
        h.finish(block);
        ++s_counter;
        size_t k = n - done < sizeof block ? n - done : sizeof block;
        std::memcpy(out + done, block, k);
        done += k;
    }
    // Ratchet the seed forward (backtracking resistance).
    gc::Sha256 r;
    r.update(s_seed, sizeof s_seed);
    r.update("ratchet", 7);
    r.finish(s_seed);
}

bool NvsKv::get(const std::string& key, std::string& out) {
    nvs_handle_t h;
    if (nvs_open(ns_, NVS_READONLY, &h) != ESP_OK) return false;
    size_t len = 0;
    bool ok = nvs_get_blob(h, key.c_str(), nullptr, &len) == ESP_OK;
    if (ok) {
        out.assign(len, '\0');
        ok = nvs_get_blob(h, key.c_str(), out.data(), &len) == ESP_OK;
    }
    nvs_close(h);
    return ok;
}

bool NvsKv::set(const std::string& key, const std::string& data) {
    nvs_handle_t h;
    if (nvs_open(ns_, NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_blob(h, key.c_str(), data.data(), data.size()) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool NvsKv::erase(const std::string& key) {
    nvs_handle_t h;
    if (nvs_open(ns_, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t e = nvs_erase_key(h, key.c_str());
    bool ok = (e == ESP_OK || e == ESP_ERR_NVS_NOT_FOUND) && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

// ---------------------------------------------------------------- PartitionFlash
PartitionFlash::PartitionFlash(const char* label)
    : p_(esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, label)) {
    if (!p_) ESP_LOGW("gc.flash", "partition '%s' not found", label);
}

bool PartitionFlash::read(size_t offset, void* buf, size_t len) {
    return p_ && esp_partition_read(p_, offset, buf, len) == ESP_OK;
}

bool PartitionFlash::write(size_t offset, const void* buf, size_t len) {
    return p_ && esp_partition_write(p_, offset, buf, len) == ESP_OK;
}

bool PartitionFlash::erase_sector(size_t index) {
    return p_ && (index + 1) * sector_size() <= p_->size &&
           esp_partition_erase_range(p_, index * sector_size(), sector_size()) == ESP_OK;
}

// ---- status LED (WS2812, RMT) and buzzer (LEDC) ---------------------------------------------------------------
// WS2812 bit timing from the ESP-IDF v5.5 example led_strip_simple_encoder: T0H 0.3 us / T0L 0.9 us,
// T1H 0.9 us / T1L 0.3 us at a 10 MHz RMT resolution; the line idles low between frames (reset >= 280 us,
// frames are >= 20 ms apart). One LED => 3 bytes, MSB first, colour order GRB per datasheet (Kconfig option).
static constexpr uint32_t kRmtHz = 10 * 1000 * 1000;
static constexpr ledc_mode_t kBzMode = LEDC_LOW_SPEED_MODE;
static constexpr ledc_timer_t kBzTimer = LEDC_TIMER_0;
static constexpr ledc_channel_t kBzChannel = LEDC_CHANNEL_0;
static constexpr uint32_t kBzHalfDuty = 1u << 9;  // 50 % of 10-bit

void SignalHw::init(int led_gpio, bool grb, int buzzer_gpio) {
    grb_ = grb;
    if (led_gpio >= 0 && !led_ok_) {
        rmt_tx_channel_config_t tc = {};
        tc.gpio_num = static_cast<gpio_num_t>(led_gpio);
        tc.clk_src = RMT_CLK_SRC_DEFAULT;
        tc.resolution_hz = kRmtHz;
        tc.mem_block_symbols = 48;  // one RMT memory block on the ESP32-S3 (SOC_RMT_MEM_WORDS_PER_CHANNEL)
        tc.trans_queue_depth = 2;
        rmt_bytes_encoder_config_t bc = {};
        bc.bit0.level0 = 1;
        bc.bit0.duration0 = 3;
        bc.bit0.level1 = 0;
        bc.bit0.duration1 = 9;
        bc.bit1.level0 = 1;
        bc.bit1.duration0 = 9;
        bc.bit1.level1 = 0;
        bc.bit1.duration1 = 3;
        bc.flags.msb_first = 1;
        esp_err_t e = rmt_new_tx_channel(&tc, &chan_);
        if (e == ESP_OK) e = rmt_new_bytes_encoder(&bc, &enc_);
        if (e == ESP_OK) e = rmt_enable(chan_);
        led_ok_ = e == ESP_OK;
        if (!led_ok_) ESP_LOGW(TAG, "status LED (GPIO%d) unavailable: %s", led_gpio, esp_err_to_name(e));
    }
    if (buzzer_gpio >= 0 && !buzzer_ok_) {
        ledc_timer_config_t lt = {};
        lt.speed_mode = kBzMode;
        lt.duty_resolution = LEDC_TIMER_10_BIT;
        lt.timer_num = kBzTimer;
        lt.freq_hz = CONFIG_GC_BUZZER_FREQ_HZ;
        lt.clk_cfg = LEDC_AUTO_CLK;
        ledc_channel_config_t lc = {};
        lc.gpio_num = buzzer_gpio;
        lc.speed_mode = kBzMode;
        lc.channel = kBzChannel;
        lc.timer_sel = kBzTimer;
        lc.duty = 0;  // silent; the pin stays low as set by board_early_init()
        lc.hpoint = 0;
        esp_err_t e = ledc_timer_config(&lt);
        if (e == ESP_OK) e = ledc_channel_config(&lc);
        buzzer_ok_ = e == ESP_OK;
        hz_ = CONFIG_GC_BUZZER_FREQ_HZ;
        buzzer_gpio_ = buzzer_gpio;
        if (!buzzer_ok_) ESP_LOGW(TAG, "buzzer (GPIO%d) unavailable: %s", buzzer_gpio, esp_err_to_name(e));
    }
}

void SignalHw::set_led(gc::Rgb c) {
    if (!led_ok_) return;
    // The previous frame (72 us) is long done at our update rate; never rewrite a buffer still being sent.
    if (rmt_tx_wait_all_done(chan_, 10) != ESP_OK) {
        ++errors_;
        return;
    }
    if (grb_) {
        frame_[0] = c.g;
        frame_[1] = c.r;
    } else {
        frame_[0] = c.r;
        frame_[1] = c.g;
    }
    frame_[2] = c.b;
    rmt_transmit_config_t tx = {};
    tx.loop_count = 0;
    if (rmt_transmit(chan_, enc_, frame_, sizeof frame_, &tx) != ESP_OK) ++errors_;
}

void SignalHw::set_buzzer(uint16_t hz) {
    if (!buzzer_ok_) return;
    esp_err_t e = ESP_OK;
    if (hz == 0) {
        e = ledc_set_duty(kBzMode, kBzChannel, 0);
    } else {
        if (hz != hz_) {
            e = ledc_set_freq(kBzMode, kBzTimer, hz);
            if (e == ESP_OK) hz_ = hz;
        }
        if (e == ESP_OK) e = ledc_set_duty(kBzMode, kBzChannel, kBzHalfDuty);
    }
    if (e == ESP_OK) e = ledc_update_duty(kBzMode, kBzChannel);
    if (e != ESP_OK) ++errors_;
}

}  // namespace gcp
