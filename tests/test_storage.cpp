#include "gc/storage.hpp"
#include "testing.hpp"

using namespace gc;

TEST("storage: empty, save, load newest") {
    MemKv kv;
    ConfigStore s(kv);
    std::string p;
    uint32_t rev = 0;
    CHECK(s.load(p, rev) == ConfigStore::Load::Empty);
    REQUIRE(s.save("one", 1));
    REQUIRE(s.save("two", 2));
    REQUIRE(s.save("three", 3));
    CHECK(s.load(p, rev) == ConfigStore::Load::Ok);
    CHECK_EQ(p, std::string("three"));
    CHECK_EQ(rev, 3u);
}

TEST("storage: interrupted write keeps previous valid copy") {
    MemKv kv;
    ConfigStore s(kv);
    REQUIRE(s.save("{\"a\":1}", 1));
    REQUIRE(s.save("{\"a\":2}", 2));
    kv.tear_next_write();
    CHECK(!s.save("{\"a\":3}", 3));
    std::string p;
    uint32_t rev = 0;
    CHECK(s.load(p, rev) == ConfigStore::Load::Recovered);
    CHECK_EQ(rev, 2u);
    CHECK_EQ(p, std::string("{\"a\":2}"));
    // Next save must overwrite the damaged slot, not the surviving one.
    REQUIRE(s.save("{\"a\":3}", 3));
    CHECK(s.load(p, rev) == ConfigStore::Load::Ok);
    CHECK_EQ(rev, 3u);
}

TEST("storage: bit flip detected by CRC, both slots bad => corrupt") {
    MemKv kv;
    ConfigStore s(kv);
    REQUIRE(s.save("payload-1", 1));
    REQUIRE(s.save("payload-2", 2));
    std::string& b = kv.raw()["cfg_b"];
    b[b.size() - 1] ^= 0x01;
    std::string p;
    uint32_t rev = 0;
    CHECK(s.load(p, rev) == ConfigStore::Load::Recovered);
    CHECK_EQ(rev, 1u);
    std::string& a = kv.raw()["cfg_a"];
    a[0] ^= 0x01;  // magic
    CHECK(s.load(p, rev) == ConfigStore::Load::Corrupt);
}

TEST("storage: write failure reported") {
    MemKv kv;
    ConfigStore s(kv);
    kv.fail_writes(true);
    CHECK(!s.save("x", 1));
    std::string p;
    uint32_t rev = 0;
    CHECK(s.load(p, rev) == ConfigStore::Load::Empty);
}
