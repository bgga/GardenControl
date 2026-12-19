// The part of the sensors that needs a memory (ADR-057): smoothing and information alarms.
//
// Driven by the RS485 worker, once per new sample: while (bus.wait()) { bus.run_once(); monitor.tick(); }
// It therefore works without a browser, and neither GET status nor MQTT can advance a filter or repeat an alarm.
// Alarms go to the controller as warnings through the command bus, at most one command per tick. A warning never blocks
// arming, watering or STOP (docs/SAFETY.md), and nothing here waits for the engine.
#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "gc/commands.hpp"
#include "gc/sensors.hpp"

namespace gc {

class SensorMonitor {
public:
    SensorMonitor(const Rs485Manager& bus, CommandBus& commands) : bus_(bus), commands_(commands) {}

    // Any thread. A sensor keeps its filter and alarm only while what it measures stays the same (input, scale, unit).
    void configure(const std::vector<SensorCfg>& sensors);
    void restart();  // simulated reboot: forget everything, the alarm table of the controller is empty again
    std::vector<SensorView> read() const { return read(bus_.status()); }
    std::vector<SensorView> read(const Rs485Status& bus) const;

    // RS485 worker only.
    void tick();

private:
    struct Track {
        SensorCfg cfg;
        uint32_t sample = 0;     // last one taken into account
        uint64_t sample_ms = 0;
        bool has_avg = false;
        double avg = 0;          // counts; a fraction is needed, or a slow filter would never reach the value
        SensorAlarm alarm = SensorAlarm::None;     // by the last measurement; silence does not change it
        SensorAlarm reported = SensorAlarm::None;  // what the controller was told
        std::string detail;                        // of the reported alarm
    };
    static void update(Track& t, const Rs485Status& bus);
    bool deliver();  // one command; true = something is (or may be) left
    bool send(CmdType type, SensorAlarm alarm, const std::string& detail);

    const Rs485Manager& bus_;
    CommandBus& commands_;
    mutable std::mutex mu_;
    std::vector<Track> tracks_;
    std::vector<std::pair<SensorAlarm, std::string>> retired_;  // reported alarms of removed sensors, to be cleared
    uint32_t polls_ = 0;
    bool dirty_ = false;
};

}  // namespace gc
