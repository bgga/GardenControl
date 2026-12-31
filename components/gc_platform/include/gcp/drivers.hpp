// ESP-IDF drivers for the Waveshare ESP32-S3-ETH-8DI-8RO board profile.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

#include "driver/i2c_master.h"
#include "driver/pulse_cnt.h"
#include "driver/rmt_tx.h"
#include "esp_partition.h"
#include "gc/crypto.hpp"
#include "gc/hal.hpp"
#include "gc/history_store.hpp"
#include "gc/signals.hpp"
#include "gc/storage.hpp"
#include "sdkconfig.h"

namespace gcp {

// Shared I2C bus (TCA9554 + PCF85063). The IDF master driver serialises transactions per bus;
// we additionally bound every transaction with a short timeout.
class I2cBus {
public:
    esp_err_t init(int sda, int scl);
    i2c_master_bus_handle_t handle() const { return bus_; }
    esp_err_t add(uint16_t addr, uint32_t hz, i2c_master_dev_handle_t* out);
    esp_err_t probe(uint16_t addr);

private:
    i2c_master_bus_handle_t bus_ = nullptr;
};

// TCA9554 relay expander (relays 1..8 = P0..P7, active high per vendor docs; UNVERIFIED).
class Tca9554Relays : public gc::IOutputDriver {
public:
    static constexpr uint8_t kRegInput = 0x00;
    static constexpr uint8_t kRegOutput = 0x01;
    static constexpr uint8_t kRegPolarity = 0x02;
    static constexpr uint8_t kRegConfig = 0x03;

    // Safe init: OUTPUT=0x00 first, then CONFIG=0x00 (all outputs), then verify (SAFETY.md).
    esp_err_t init(I2cBus& bus, uint8_t addr);
    bool ready() const { return dev_ != nullptr && init_ok_; }

    const char* id() const override { return "local"; }
    uint8_t channel_count() const override { return 8; }
    bool simulated() const override { return false; }
    gc::HalStatus set(uint8_t channel, bool on) override;
    gc::HalStatus all_off() override;
    gc::HalStatus read_back(uint32_t& mask) override;
    uint32_t reset_count() const override { return reinit_count_.load(); }

    // Best effort from any context except ISR (shutdown handler).
    void emergency_off();
    esp_err_t read_reg(uint8_t reg, uint8_t& v);
    uint32_t reinit_count() const { return reinit_count_.load(); }
    uint32_t error_count() const { return errors_; }
    uint8_t shadow() const { return shadow_; }
#if CONFIG_GC_COMMISSIONING || CONFIG_GC_BENCH_FAULT_INJECT
    // HIL-07 bench fault injection (commissioning image or bench test image, ADR-036): point the device handle at another 7-bit
    // address so every transaction NACKs, then back. The expander itself is untouched and keeps its latch.
    esp_err_t retarget_for_test(uint16_t addr);
#endif

private:
    esp_err_t write_reg(uint8_t reg, uint8_t v);
    esp_err_t safe_config();
    i2c_master_dev_handle_t dev_ = nullptr;
    uint8_t shadow_ = 0;
    bool init_ok_ = false;
    std::atomic<uint32_t> reinit_count_{0};
    uint32_t errors_ = 0;
    std::mutex mu_;
};

// Status RGB LED (one WS2812 via RMT) and buzzer (LEDC PWM). Informational only (ADR-030): failures are logged
// and reported in diagnostics, never escalated. Call from one task (the signals task, or the commissioning console).
class SignalHw : public gc::ISignalOutput {
public:
    // led_gpio < 0: no LED. The buzzer GPIO is already driven low by board_early_init().
    void init(int led_gpio, bool grb, int buzzer_gpio);
    void set_led(gc::Rgb c) override;
    void set_buzzer(uint16_t hz) override;
    bool led_ok() const { return led_ok_; }
    bool buzzer_ok() const { return buzzer_ok_; }
    uint32_t errors() const { return errors_; }

private:
    rmt_channel_handle_t chan_ = nullptr;
    rmt_encoder_handle_t enc_ = nullptr;
    uint8_t frame_[3] = {0, 0, 0};  // must stay valid until the RMT transfer is done
    bool grb_ = true;
    bool led_ok_ = false;
    bool buzzer_ok_ = false;
    int buzzer_gpio_ = -1;
    uint16_t hz_ = 0;
    uint32_t errors_ = 0;
};

// DI1..DI8 on consecutive GPIOs with pull-ups. Returns "energised" bits.
class GpioInputs : public gc::IInputDriver {
public:
    esp_err_t init(int first_gpio, bool active_low);
    uint8_t channel_count() const override { return 8; }
    gc::HalStatus read(uint32_t& mask) override;
    uint32_t raw_levels() const { return last_levels_; }
    int gpio(uint8_t channel) const { return first_ + channel - 1; }  // 1-based
    bool active_low() const { return active_low_; }

private:
    int first_ = 4;
    bool active_low_ = true;
    bool ok_ = false;
    uint32_t last_levels_ = 0;
};

// Pulses of one digital input, counted by the PCNT peripheral (flow meter, ADR-063). The input stays readable as a
// level at the same time. Call from one task.
class PulseCounter : public gc::IPulseCounter {
public:
    explicit PulseCounter(const GpioInputs& in) : in_(in) {}
    bool select(uint8_t channel) override;
    bool read(uint32_t& pulses) override;

private:
    esp_err_t start(uint8_t channel);
    void stop();
    const GpioInputs& in_;
    pcnt_unit_handle_t unit_ = nullptr;
    pcnt_channel_handle_t chan_ = nullptr;
    bool enabled_ = false;
    int gpio_ = -1;
};

// PCF85063A RTC. Time is UTC, year 2000-based. Oscillator-stop flag => invalid.
class Pcf85063 {
public:
    esp_err_t init(I2cBus& bus, uint8_t addr);
    bool present() const { return dev_ != nullptr; }
    // Returns ESP_OK and valid=false unless the time was written by GardenControl (RAM_byte marker), the
    // oscillator ran continuously, the clock is not stopped, in 24 h mode and every BCD field is valid.
    esp_err_t read(int64_t& utc, bool& valid);
    esp_err_t write(int64_t utc);

private:
    i2c_master_dev_handle_t dev_ = nullptr;
};

// Monotonic (esp_timer) + wall clock (system time once validated by SNTP or RTC).
class EspClock : public gc::IClock {
public:
    uint64_t mono_ms() override;
    gc::WallTime wall() override;
    void set_valid(bool v) { valid_ = v; }
    bool valid() const { return valid_; }

private:
    volatile bool valid_ = false;
};

// Hash-based DRBG seeded at boot while the hardware entropy source is enabled (no RF in use),
// re-mixed with esp_random() and timer jitter on every call.
class EspRandom : public gc::IRandom {
public:
    static void seed_at_boot();
    void fill(uint8_t* out, size_t n) override;
};

// NVS-backed key/value blobs in one namespace.
class NvsKv : public gc::IKvStore {
public:
    explicit NvsKv(const char* ns) : ns_(ns) {}
    bool get(const std::string& key, std::string& out) override;
    bool set(const std::string& key, const std::string& data) override;
    bool erase(const std::string& key) override;

private:
    const char* ns_;
};

// Raw data partition used by gc::HistoryStore (NOR semantics are those of the SPI flash itself).
// Note: erase/write briefly disable the flash cache; callers must not be time-critical tasks.
class PartitionFlash : public gc::IFlashRegion {
public:
    explicit PartitionFlash(const char* label);
    size_t size() const override { return p_ ? p_->size : 0; }
    size_t sector_size() const override { return 4096; }
    bool read(size_t offset, void* buf, size_t len) override;
    bool write(size_t offset, const void* buf, size_t len) override;
    bool erase_sector(size_t index) override;

private:
    const esp_partition_t* p_;
};

}  // namespace gcp
