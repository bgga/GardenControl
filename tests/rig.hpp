// Deterministic test rig: fake clock + fake drivers + controller.
#pragma once

#include <memory>
#include <string>

#include "gc/controller.hpp"
#include "gc/fake_hal.hpp"
#include "testing.hpp"

namespace gctest {

// 2026-06-01 (Monday) 03:00:00 UTC = 05:00 CEST
constexpr int64_t kMonday0500Local = 1780282800;

inline gc::Config base_config() {
    gc::Config c;
    for (uint16_t i = 1; i <= 3; ++i) {
        gc::Zone z;
        z.id = i;
        z.name = "Zone " + std::to_string(i);
        z.output = {"local", static_cast<uint8_t>(i)};
        z.default_s = 60;
        z.max_s = 300;
        c.zones.push_back(z);
    }
    gc::Program p;
    p.id = 1;
    p.name = "Morning";
    p.enabled = true;
    p.steps = {{1, 60}, {2, 120}};
    p.weekdays = 0x7F;
    p.start_minutes = {6 * 60};
    c.programs.push_back(p);
    for (uint8_t i = 1; i <= 8; ++i) {
        gc::InputCfg in;
        in.channel = i;
        in.name = "DI" + std::to_string(i);
        c.inputs.push_back(in);
    }
    return c;
}

struct Rig {
    gc::FakeClock clock;
    gc::FakeOutputDriver local{"local", 8, false};
    gc::FakeInputDriver di{8};
    gc::SafeOutputs outs{{&local}};
    gc::EventLog log{1024};
    std::unique_ptr<gc::Controller> ctl;
    gc::Config cfg;

    explicit Rig(bool valid_time = true, gc::Config c = base_config()) : cfg(std::move(c)) {
        if (valid_time) clock.set_wall(kMonday0500Local);
        boot();
    }

    void boot(gc::BootInfo info = gc::BootInfo{}) {
        ctl.reset(new gc::Controller(outs, log, 8));
        info.config_loaded = true;
        ctl->boot(std::make_shared<gc::Config>(cfg), info, clock.mono_ms(), clock.wall());
    }

    gc::CommandResult cmd(gc::Command c) { return ctl->handle(c, clock.mono_ms(), clock.wall()); }

    gc::CommandResult arm(gc::Mode m = gc::Mode::Manual) {
        gc::Command c;
        c.type = gc::CmdType::SetMode;
        c.mode = m;
        c.origin = gc::Origin::Web;
        return cmd(c);
    }
    gc::CommandResult start_zone(uint16_t id, uint32_t dur, const std::string& req = "") {
        gc::Command c;
        c.type = gc::CmdType::StartZone;
        c.id = id;
        c.duration_s = dur;
        c.origin = gc::Origin::Web;
        c.request_id = req;
        return cmd(c);
    }
    gc::CommandResult start_program(uint16_t id) {
        gc::Command c;
        c.type = gc::CmdType::StartProgram;
        c.id = id;
        c.origin = gc::Origin::Web;
        return cmd(c);
    }
    gc::CommandResult stop_zone(uint16_t id) {
        gc::Command c;
        c.type = gc::CmdType::StopZone;
        c.id = id;
        c.origin = gc::Origin::Web;
        return cmd(c);
    }
    void stop_all() { ctl->stop_all(gc::Origin::Web, "test", clock.mono_ms(), clock.wall()); }
    void tick() { ctl->tick(clock.mono_ms(), clock.wall()); }
    void run_ms(uint64_t ms, uint64_t step = 100) {
        uint64_t done = 0;
        while (done < ms) {
            uint64_t s = ms - done < step ? ms - done : step;
            clock.advance_ms(s);
            done += s;
            ctl->update_inputs(0, true, clock.mono_ms(), clock.wall());
            tick();
        }
    }
    bool on(uint8_t ch) const { return (local.physical() >> (ch - 1)) & 1u; }
    uint32_t phys() const { return local.physical(); }
    int count_events(gc::EventType t, const std::string& code = "") const {
        int n = 0;
        for (const auto& e : log.since(0, 100000))
            if (e.type == t && (code.empty() || e.code == code)) ++n;
        return n;
    }
};

}  // namespace gctest
