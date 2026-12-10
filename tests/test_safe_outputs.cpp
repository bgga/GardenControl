#include "gc/safe_outputs.hpp"
#include "rig.hpp"
#include "testing.hpp"

using namespace gc;

struct SoRig {
    FakeOutputDriver d{"local", 8, false};
    SafeOutputs so{{&d}};
    SoRig() {
        Config c = gctest::base_config();
        c.master.enabled = true;
        c.master.output = {"local", 8};
        so.configure(c);
        so.all_off(0);
    }
};

TEST("safe outputs: interlocks") {
    SoRig r;
    CHECK(r.so.turn_on({"local", 1}, false, 0) == Err::Disarmed);
    CHECK(r.so.turn_on({"local", 5}, true, 0) == Err::NotAllowed);   // unassigned
    CHECK(r.so.turn_on({"local", 9}, true, 0) == Err::OutputUnavailable);
    CHECK(r.so.turn_on({"local", 1}, true, 0) == Err::Ok);
    CHECK(r.so.turn_on({"local", 1}, true, 10) == Err::Ok);          // idempotent
    CHECK(r.so.turn_on({"local", 2}, true, 0) == Err::Busy);         // one zone at a time
    CHECK(r.so.turn_on({"local", 8}, true, 0) == Err::Ok);           // master allowed with zone
    CHECK(r.so.turn_off({"local", 1}, 0) == Err::Ok);
    CHECK(r.so.turn_on({"local", 2}, true, 0) == Err::Ok);
    CHECK_EQ(r.d.max_simultaneous(), 2u);  // zone + master only
}

TEST("safe outputs: unknown state blocks every other start") {
    SoRig r;
    r.d.fail_writes(true);
    CHECK(r.so.turn_off({"local", 3}, 0) == Err::HalError);
    CHECK(r.so.state({"local", 3}) == OutState::Unknown);
    r.d.fail_writes(false);
    CHECK(r.so.turn_on({"local", 1}, true, 0) == Err::OutputUnknown);
    CHECK(r.so.all_off(0));
    CHECK(r.so.turn_on({"local", 1}, true, 0) == Err::Ok);
}

TEST("safe outputs: supervisor forces off after hard limit") {
    SoRig r;  // zone max 300 s + 5 s margin
    REQUIRE(r.so.turn_on({"local", 1}, true, 1000) == Err::Ok);
    std::vector<SupervisorViolation> v;
    r.so.supervise(1000 + 305000, v);
    CHECK(v.empty());
    r.so.supervise(1000 + 305001, v);
    REQUIRE(v.size() == 1u);
    CHECK_EQ(std::string(v[0].code), std::string("on_too_long"));
    CHECK(!(r.d.physical() & 1u));
}

TEST("safe outputs: master without zone is closed by supervisor") {
    SoRig r;
    REQUIRE(r.so.turn_on({"local", 8}, true, 0) == Err::Ok);
    std::vector<SupervisorViolation> v;
    r.so.supervise(1000, v);
    r.so.supervise(30000, v);
    REQUIRE(!v.empty());
    CHECK_EQ(std::string(v.back().code), std::string("master_without_zone"));
    CHECK_EQ(r.d.physical(), 0u);
}

TEST("safe outputs: write failure on turn_on tries to force off") {
    SoRig r;
    r.d.fail_writes(true);
    CHECK(r.so.turn_on({"local", 1}, true, 0) == Err::HalError);
    CHECK(r.so.state({"local", 1}) == OutState::Unknown);
    CHECK(!r.so.all_confirmed_off());
}
