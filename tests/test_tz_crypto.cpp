#include "gc/crypto.hpp"
#include "gc/tz.hpp"
#include "testing.hpp"

using namespace gc;

TEST("tz: parse Europe/Warsaw POSIX rule") {
    PosixTz tz;
    REQUIRE(parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0/3", tz));
    CHECK_EQ(tz.std_offset_s, 3600);
    CHECK_EQ(tz.dst_offset_s, 7200);
    CHECK(tz.has_dst);
    CHECK_EQ(tz.start.month, 3);
    CHECK_EQ(tz.end.time_s, 3 * 3600);
    PosixTz u;
    CHECK(parse_posix_tz("UTC0", u));
    CHECK(!u.has_dst);
    CHECK(!parse_posix_tz("", u));
    CHECK(!parse_posix_tz("CET-1CEST", u));        // implicit rules not supported
    CHECK(!parse_posix_tz("CET-1CEST,M13.5.0,M10.5.0", u));
    CHECK(!parse_posix_tz("X", u));
}

TEST("tz: DST transitions 2026 (Warsaw)") {
    PosixTz tz;
    parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0/3", tz);
    // Spring forward: 2026-03-29 01:00 UTC
    CHECK_EQ(utc_offset_at(tz, 1774746000 - 1), 3600);
    CHECK_EQ(utc_offset_at(tz, 1774746000), 7200);
    // Fall back: 2026-10-25 01:00 UTC
    CHECK_EQ(utc_offset_at(tz, 1792890000 - 1), 7200);
    CHECK_EQ(utc_offset_at(tz, 1792890000), 3600);
    CivilTime c = to_local(tz, 1774746000);
    CHECK_EQ(c.hour, 3);
    CHECK_EQ(c.wday, 7);  // Sunday
}

TEST("tz: local_to_utc gap and overlap") {
    PosixTz tz;
    parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0/3", tz);
    int64_t out[2];
    CHECK_EQ(local_to_utc(tz, 2026, 3, 29, 2 * 3600 + 30 * 60, out), 0);  // 02:30 does not exist
    CHECK_EQ(local_to_utc(tz, 2026, 3, 29, 3 * 3600, out), 1);
    CHECK_EQ(out[0], int64_t(1774746000));
    CHECK_EQ(local_to_utc(tz, 2026, 10, 25, 2 * 3600 + 30 * 60, out), 2);  // 02:30 twice
    CHECK_EQ(out[0], int64_t(1792888200));
    CHECK_EQ(out[1], int64_t(1792888200 + 3600));
    CHECK_EQ(local_to_utc(tz, 2026, 6, 1, 6 * 3600, out), 1);
    CHECK_EQ(out[0], int64_t(1780282800 + 3600));
    CHECK_EQ(format_local_iso(tz, 1780282800), std::string("2026-06-01T05:00:00+02:00"));
    CHECK_EQ(format_utc_iso(0), std::string("1970-01-01T00:00:00Z"));
}

TEST("tz: civil date round trip") {
    for (int64_t d = -1000; d < 30000; d += 37) {
        int y, m, dd;
        civil_from_days(d, y, m, dd);
        CHECK_EQ(days_from_civil(y, m, dd), d);
    }
    CHECK_EQ(iso_weekday(0), 4);  // 1970-01-01 Thursday
}

static std::string hexof(const uint8_t* p, size_t n) { return to_hex(p, n); }

TEST("crypto: SHA-256 vectors") {
    uint8_t h[32];
    sha256("abc", 3, h);
    CHECK_EQ(hexof(h, 32), std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    sha256("", 0, h);
    CHECK_EQ(hexof(h, 32), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    std::string m = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    sha256(m.data(), m.size(), h);
    CHECK_EQ(hexof(h, 32), std::string("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
}

TEST("crypto: HMAC-SHA256 RFC 4231") {
    uint8_t key[20];
    for (auto& k : key) k = 0x0b;
    uint8_t out[32];
    hmac_sha256(key, 20, "Hi There", 8, out);
    CHECK_EQ(hexof(out, 32), std::string("b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"));
    const char* jefe = "Jefe";
    const char* msg = "what do ya want for nothing?";
    hmac_sha256(reinterpret_cast<const uint8_t*>(jefe), 4, msg, 28, out);
    CHECK_EQ(hexof(out, 32), std::string("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
}

TEST("crypto: PBKDF2-HMAC-SHA256 vectors") {
    const uint8_t* pw = reinterpret_cast<const uint8_t*>("password");
    const uint8_t* salt = reinterpret_cast<const uint8_t*>("salt");
    uint8_t out[32];
    pbkdf2_hmac_sha256(pw, 8, salt, 4, 1, out, 32);
    CHECK_EQ(hexof(out, 32), std::string("120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b"));
    pbkdf2_hmac_sha256(pw, 8, salt, 4, 2, out, 32);
    CHECK_EQ(hexof(out, 32), std::string("ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43"));
    pbkdf2_hmac_sha256(pw, 8, salt, 4, 4096, out, 32);
    CHECK_EQ(hexof(out, 32), std::string("c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a"));
}

// Expected values from Python hashlib (an independent implementation).
TEST("crypto: SHA-256 padding boundaries") {
    struct { size_t len; const char* hex; } cases[] = {
        {55, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"},
        {56, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"},
        {63, "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34"},
        {64, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
        {65, "635361c48bb9eab14198e76ea8ab7f1a41685d6ad62aa9146d301d4f17eb0ae0"},
        {119, "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb"},
        {120, "2f3d335432c70b580af0e8e1b3674a7c020d683aa5f73aaaedfdc55af904c21c"},
    };
    for (const auto& c : cases) {
        std::string m(c.len, 'a');
        uint8_t h[32];
        sha256(m.data(), m.size(), h);
        CHECK_EQ(hexof(h, 32), std::string(c.hex));
    }
}

TEST("crypto: PBKDF2 at the login setting, long password, long output") {
    const uint8_t* salt = reinterpret_cast<const uint8_t*>("0123456789abcdef");
    uint8_t out[80];
    // Passwords stored by earlier firmware must keep working.
    pbkdf2_hmac_sha256(reinterpret_cast<const uint8_t*>("correct horse"), 13, salt, 16, 10000, out, 32);
    CHECK_EQ(hexof(out, 32), std::string("4c8da0aedbd5d475b99f3dab058e2d72d96b98e8f96d9b34770f63f0d1e94517"));
    std::string pw(100, 'p');  // longer than a SHA-256 block: hashed first
    pbkdf2_hmac_sha256(reinterpret_cast<const uint8_t*>(pw.data()), pw.size(), salt, 16, 3, out, 80);
    CHECK_EQ(hexof(out, 80),
             std::string("07786a783a0f13e88cd68ccf4fc6cc08de7293b1be200e2fd9f3b7154b1d9f6cc266558623bbecdd"
                         "376e43e4c0788becf047240c8fd9dd34f96789f4b9c42f15f3e1ee5bad8d8eb712edd73ec79fd99d"));
}

TEST("crypto: CRC32, hex, constant-time compare") {
    CHECK_EQ(crc32("123456789", 9), 0xCBF43926u);
    uint8_t b[3] = {0x00, 0xab, 0xff};
    CHECK_EQ(to_hex(b, 3), std::string("00abff"));
    uint8_t r[3];
    CHECK(from_hex("00ABff", r, 3));
    CHECK(r[1] == 0xab);
    CHECK(!from_hex("zz00ff", r, 3));
    CHECK(ct_equal(std::string("abc"), std::string("abc")));
    CHECK(!ct_equal(std::string("abc"), std::string("abd")));
    CHECK(!ct_equal(std::string("abc"), std::string("abcd")));
}
