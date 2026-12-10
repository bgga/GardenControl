#include <atomic>
#include <thread>
#include <vector>

#include "gc/engine.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

TEST("engine: STOP is processed even when the command queue is full") {
    FakeClock clock;
    clock.set_wall(gctest::kMonday0500Local);
    FakeOutputDriver d{"local", 8, false};
    FakeInputDriver di{8};
    SafeOutputs so{{&d}};
    EventLog log;
    Engine e(clock, so, &di, log, 8);
    e.boot(std::make_shared<Config>(gctest::base_config()));
    Command arm;
    arm.type = CmdType::SetMode;
    arm.mode = Mode::Manual;
    e.bus().post(arm);
    Command s;
    s.type = CmdType::StartZone;
    s.id = 1;
    s.duration_s = 100;
    e.bus().post(s);
    e.step(0);
    CHECK(d.physical() & 1u);
    // Fill the queue completely.
    Command noop;
    int posted = 0;
    while (e.bus().post(noop)) ++posted;
    CHECK(posted > 0);
    CHECK(!e.bus().post(noop));
    clock.advance_ms(10);
    uint32_t gen = e.bus().request_stop(Origin::Mqtt, clock.mono_ms());
    clock.advance_ms(40);
    e.step(0);
    CHECK_EQ(d.physical(), 0u);
    CHECK(e.bus().wait_stop_done(gen, 0));
    CHECK(e.snapshot()->mode == Mode::Disarmed);
    CHECK_EQ(e.snapshot()->last_stop_latency_ms, 40u);
}

TEST("engine: concurrent producers, STOP latency and no overlapping outputs (real time)") {
    HostClock clock;
    FakeOutputDriver d{"local", 8, false};
    FakeInputDriver di{8};
    SafeOutputs so{{&d}};
    EventLog log;
    Engine e(clock, so, &di, log, 8);
    e.boot(std::make_shared<Config>(gctest::base_config()));
    std::atomic<bool> run{true};
    std::thread owner([&] {
        while (run) e.step(20);
    });
    Command arm;
    arm.type = CmdType::SetMode;
    arm.mode = Mode::Manual;
    CHECK(e.bus().call(arm, 1000).err == Err::Ok);

    std::vector<std::thread> producers;
    std::atomic<int> calls{0};
    for (int t = 0; t < 4; ++t) {
        producers.emplace_back([&, t] {
            for (int i = 0; i < 200; ++i) {
                Command c;
                c.type = (i % 3 == 0) ? CmdType::StopZone : CmdType::StartZone;
                c.id = static_cast<uint16_t>(1 + (i + t) % 3);
                c.duration_s = 1;
                c.origin = Origin::Web;
                e.bus().call(c, 500);
                calls++;
            }
        });
    }
    for (auto& p : producers) p.join();
    CHECK(calls.load() == 800);
    // STOP latency under load (software target <= 250 ms).
    uint64_t t0 = clock.mono_ms();
    uint32_t gen = e.bus().request_stop(Origin::Web, t0);
    CHECK(e.bus().wait_stop_done(gen, 1000));
    uint64_t dt = clock.mono_ms() - t0;
    CHECK(dt <= 250);
    CHECK_EQ(d.physical(), 0u);
    run = false;
    owner.join();
    CHECK(d.max_simultaneous() <= 1u);
}
