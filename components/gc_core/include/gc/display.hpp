// Status display at the controller (ADR-061): which screen is due, drawing it, and the link to the panel.
// Informational only. The runner reads the engine snapshot and the event log from its own lowest-priority task or thread
// and never touches the engine; a missing or broken display ends in a pause between attempts, never in a wait.
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "gc/config.hpp"
#include "gc/controller.hpp"
#include "gc/display_canvas.hpp"
#include "gc/events.hpp"
#include "gc/sensors.hpp"
#include "gc/tz.hpp"

namespace gc {

// Hardware sink: SH1106/SSD1306 on the device, a recorder in the simulator and in tests. Every call returns within a
// short time limit; false = the panel did not answer.
class IDisplayPanel {
public:
    virtual ~IDisplayPanel() = default;
    // Opens the bus and initialises the controller with an empty, switched-off image. address 0 = look for it.
    virtual bool begin(DisplayChip chip, uint8_t address, bool rotate, uint8_t& found) = 0;
    virtual bool write_page(uint8_t page, const uint8_t* data) = 0;  // Canvas::kWidth bytes
    virtual bool set_contrast(uint8_t value) = 0;
    virtual bool set_power(bool on) = 0;
    virtual void end() = 0;  // releases the bus; safe to call at any time
};

enum class DisplayScreen : uint8_t {
    None, Test, Alarm, Rain, Watering, Queue, Soak, Disarmed,
    Next, Sensor, Upcoming, Clock, Info, Sensors, Zones, Last, Inputs, Adjust
};
const char* to_string(DisplayScreen s);
DisplayScreen idle_screen(DisplayPage p);

struct DisplayNet {
    std::string link;  // "Wi-Fi", "LAN", empty = no address
    std::string ip;
    bool mqtt_enabled = false;
    bool mqtt_connected = false;
};

// The last watering seen since the start of the controller.
struct LastRun {
    bool valid = false;
    uint16_t program_id = 0;  // 0 = a zone started by hand
    uint16_t zone_id = 0;
    int64_t start_utc = 0;    // 0 = the clock was not set
    int64_t end_utc = 0;
    size_t zones_done = 0;
    std::string code;         // reason code of the end
};

// Values of one sensor for the chart, one per column. RAM only: empty after a restart.
struct SensorTrend {
    static constexpr size_t kPoints = Canvas::kWidth;
    static constexpr uint32_t kStepMs = 2 * 60 * 1000;  // about 4 h in the whole width
    struct Point {
        bool valid = false;
        int64_t value = 0;
    };
    uint16_t sensor = 0;
    std::vector<Point> points;  // oldest first
};

struct DisplayModel {
    const StatusSnapshot* snap = nullptr;  // with a configuration
    CivilTime local;                       // valid when snap->wall.valid
    PosixTz tz;
    std::vector<SensorView> sensors;
    const SensorTrend* trend = nullptr;
    LastRun last;
    DisplayNet net;
    std::string version;
    size_t run_pos = 0;    // zone (or cycle) of the running program, 1-based; 0 = not a program
    size_t run_total = 0;
    size_t alarm = 0;      // which of the open alarms
};

// Alarms the display shows: not acknowledged, and critical or still active.
std::vector<const Alarm*> display_alarms(const StatusSnapshot& s);
const SensorView* trend_sensor(const DisplayCfg& c, const std::vector<SensorView>& views);
bool screen_available(DisplayScreen s, const DisplayModel& m);
void draw_screen(Canvas& c, DisplayScreen s, const DisplayModel& m);

enum class DisplayState : uint8_t { Off, Ok, Error };
const char* to_string(DisplayState s);

struct DisplayStatus {
    DisplayState state = DisplayState::Off;
    DisplayChip chip = DisplayChip::Sh1106;
    uint8_t address = 0;       // where it answered, 0 = nowhere
    DisplayScreen screen = DisplayScreen::None;
    bool asleep = false;
    uint8_t brightness_pct = 0;
    uint32_t errors = 0;       // failed transfers and failed starts since boot
    uint32_t starts = 0;       // successful initialisations since boot
    Canvas::Frame frame{};     // what the panel shows, or would show if it answered
};
Json display_json(const DisplayStatus& s, bool simulated);

struct DisplaySources {
    std::function<std::vector<SensorView>()> sensors;
    std::function<DisplayNet()> net;
    std::string version;
};

class DisplayRunner {
public:
    static constexpr uint32_t kPeriodMs = 250;
    static constexpr uint32_t kSourcePeriodMs = 1000;
    static constexpr uint32_t kRetryMs = 30000;   // pause after a failure
    static constexpr uint32_t kMaxFailures = 3;   // failed images in a row before the pause
    static constexpr uint32_t kTestMs = 10000;

    DisplayRunner(IDisplayPanel& panel, DisplaySources sources) : panel_(panel), src_(std::move(sources)) {}
    // One thread, about every kPeriodMs.
    void step(uint64_t now, const std::shared_ptr<const StatusSnapshot>& snap, const EventLog& log);
    void request_next() { next_req_.store(true); }  // any thread, like the three below
    void request_test() { test_req_.store(true); }
    void restart() { restart_req_.store(true); }    // simulated reboot
    DisplayStatus status() const;

private:
    void read_events(const EventLog& log);
    void track_run(const StatusSnapshot& s);
    void track_trend(uint64_t now, const DisplayCfg& c);
    bool activity(const StatusSnapshot& s);  // something a person wants to see just happened
    std::vector<DisplayScreen> candidates(uint64_t now, const DisplayModel& m) const;
    void output(uint64_t now, const DisplayCfg& c, bool awake, uint8_t pct);
    void fail(uint64_t now, bool at_once);
    void stop_panel();

    IDisplayPanel& panel_;
    DisplaySources src_;
    // Configuration in use
    ConfigPtr cfg_seen_;
    std::string cfg_json_;
    PosixTz tz_;
    // Content
    uint64_t sources_ms_ = 0;
    std::vector<SensorView> sensors_;
    DisplayNet net_;
    SensorTrend trend_;
    uint64_t trend_ms_ = 0;
    uint32_t event_seq_ = 0;
    LastRun last_, open_run_;
    std::set<uint16_t> open_zones_;
    uint32_t run_id_ = 0;
    size_t run_total_ = 0;
    size_t run_pos_ = 0;
    // Choice of the screen
    std::vector<DisplayScreen> list_;
    size_t pos_ = 0;
    size_t turn_ = 0;
    uint64_t slot_ms_ = 0;
    uint64_t wake_ms_ = 0;
    uint64_t test_until_ = 0;
    uint32_t prev_alarm_ = 0;
    // Panel
    Canvas canvas_;
    Canvas::Frame sent_{};
    int contrast_ = -1;
    uint32_t failures_ = 0;
    uint64_t retry_ms_ = 0;

    // Flags together: the class stays small
    bool have_sources_ = false;
    bool started_ = false;
    bool prev_busy_ = false;
    bool prev_arm_ = false;
    Mode prev_mode_ = Mode::Disarmed;
    bool sent_valid_ = false;
    bool panel_up_ = false;
    bool powered_ = false;
    uint8_t address_ = 0;
    std::atomic<bool> next_req_{false};
    std::atomic<bool> test_req_{false};
    std::atomic<bool> restart_req_{false};

    mutable std::mutex mu_;
    DisplayStatus status_;
};

}  // namespace gc
