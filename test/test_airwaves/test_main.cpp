#include <airwaves.h>
#include <names.h>
#include <rng.h>
#include <unity.h>

#include <cstring>
#include <vector>

using namespace core;
using Bytes = std::vector<uint8_t>;

void setUp() {}
void tearDown() {}

static Beacon read(const Bytes& b) { return readBeacon(b.data(), b.size()); }

static void test_names_and_makers()
{
    const Beacon b = read({2, 1, 6, 5, 9, 'L', 'a', 'm', 'p', 5, 0xFF, 0x75, 0x00, 1, 2});
    TEST_ASSERT_EQUAL_STRING("Lamp", b.name.c_str());
    TEST_ASSERT_EQUAL_STRING("Samsung", b.maker);
    TEST_ASSERT_EQUAL_STRING("", b.tracker);
}

static void test_trackers()
{
    Bytes air = {0x1E, 0xFF, 0x4C, 0x00, 0x12, 0x19};
    air.resize(31);
    TEST_ASSERT_EQUAL_STRING("AirTag or Find My", read(air).tracker);
    TEST_ASSERT_EQUAL_STRING("", read({6, 0xFF, 0x4C, 0x00, 0x12, 0x02, 0}).tracker);  // with its owner
    TEST_ASSERT_EQUAL_STRING("Tile", read({3, 3, 0xED, 0xFE}).tracker);
    TEST_ASSERT_EQUAL_STRING("Samsung SmartTag", read({4, 0x16, 0x5A, 0xFD, 1}).tracker);
    TEST_ASSERT_EQUAL_STRING("Google Find Hub tag", read({4, 0x16, 0xAA, 0xFE, 0x40}).tracker);
    TEST_ASSERT_EQUAL_STRING("", read({4, 0x16, 0xAA, 0xFE, 0x10}).tracker);  // an ordinary web beacon
}

static void test_hostile_input()
{
    TEST_ASSERT_EQUAL_STRING("", read({30, 9, 'x'}).name.c_str());  // says it is longer than it is
    TEST_ASSERT_EQUAL_STRING("a?b", read({4, 9, 'a', '\n', 'b'}).name.c_str());
    const uint8_t bad[] = {'a', 0xC3, 0xA9, 0xC3, 0xFF, 0xE2, 0x82};
    TEST_ASSERT_EQUAL_STRING("a\xC3\xA9????", cleanText(bad, sizeof bad).c_str());
    Rng rng(11);
    for (int i = 0; i < 200000; ++i) {
        Bytes b(rng.below(32));
        for (uint8_t& v : b) v = rng.below(256);
        TEST_ASSERT_LESS_THAN(32, read(b).name.size());
        isKick(b.data(), b.size());
        isEapol(b.data(), b.size());
    }
}

static void test_kicks()
{
    Bytes f(26);
    f[0] = 0xC0;
    TEST_ASSERT_TRUE(isKick(f.data(), f.size()));
    f[0] = 0xA0;
    TEST_ASSERT_TRUE(isKick(f.data(), f.size()));
    TEST_ASSERT_FALSE(isKick(f.data(), 10));
    f[0] = 0x80;
    TEST_ASSERT_FALSE(isKick(f.data(), f.size()));
}

static void test_eapol()
{
    // A plain data frame carrying LLC/SNAP and the EAPOL EtherType 0x888E.
    Bytes f(24, 0);
    f[0] = 0x08;  // data frame, not QoS
    for (uint8_t v : {0xAA, 0xAA, 0x03, 0x00, 0x00, 0x00, 0x88, 0x8E, 0x02, 0x03}) f.push_back(v);
    TEST_ASSERT_TRUE(isEapol(f.data(), f.size()));
    f[0] = 0x88;                              // QoS data: header is 2 bytes longer, so the SNAP is now in the wrong place
    TEST_ASSERT_FALSE(isEapol(f.data(), f.size()));
    f.insert(f.begin() + 24, {0x00, 0x00});   // add the QoS control field
    TEST_ASSERT_TRUE(isEapol(f.data(), f.size()));
    f[1] = 0x40;                              // Protected: body is encrypted, so unreadable
    TEST_ASSERT_FALSE(isEapol(f.data(), f.size()));
    f[1] = 0x00;
    f[32] = 0x08;                             // wrong EtherType (not 0x888E)
    TEST_ASSERT_FALSE(isEapol(f.data(), f.size()));
    Bytes mgmt(40, 0);
    mgmt[0] = 0x80;                           // a beacon, not a data frame
    TEST_ASSERT_FALSE(isEapol(mgmt.data(), mgmt.size()));
    TEST_ASSERT_FALSE(isEapol(f.data(), 20));  // too short
}

static void test_best_channel()
{
    Channels c;
    TEST_ASSERT_EQUAL(1, c.best());
    c.add(1, -40);
    c.add(6, -80);
    TEST_ASSERT_EQUAL(11, c.best());
    c.add(11, -40);
    TEST_ASSERT_EQUAL(6, c.best());
    c.add(99, -40);
    TEST_ASSERT_EQUAL_FLOAT(0, c.load(99));
}

static void test_flood_needs_many_at_once()
{
    Flood f(10, 3000);
    for (uint32_t t = 0; t < 60000; t += 1000) f.add(t, 1);  // normal life
    TEST_ASSERT_FALSE(f.on(60000));
    f.add(70000, 6);
    f.add(70500, 6);
    TEST_ASSERT_TRUE(f.on(70500));
    TEST_ASSERT_TRUE(f.on(75000));
    TEST_ASSERT_FALSE(f.on(90000));
}

static void label(Bytes& b, const char* s) { b.push_back(strlen(s)); b.insert(b.end(), s, s + strlen(s)); }
static void put(Bytes& b, std::initializer_list<int> v) { for (int k : v) { b.push_back(k >> 8); b.push_back(k); } }
static Named dns(const Bytes& b) { Named n; readDns(b.data(), b.size(), n); return n; }

static void test_names_from_the_router()
{
    uint8_t q[ASK];
    const size_t n = askName(q, 0x0501A8C0, 0x5A05);  // 192.168.1.5
    TEST_ASSERT_EQUAL(12 + 27 + 4 - 1, n);
    TEST_ASSERT_EQUAL_MEMORY("\x01" "5\x01" "1\x03" "168\x03" "192\x07" "in-addr\x04" "arpa", q + 12, 26 - 1);
    Bytes a(q, q + n);
    a[2] = 0x81; a[3] = 0x80; a[7] = 1;
    put(a, {0xC00C, 12, 1, 0, 60, 12});
    label(a, "my-phone"); label(a, "x"); a.push_back(0);
    TEST_ASSERT_EQUAL_STRING("my-phone", dns(a).name.c_str());
    a[3] = 0x83;  // no such name
    TEST_ASSERT_EQUAL_STRING("", dns(a).name.c_str());
}

static void test_names_from_services()
{
    uint8_t q[ASK];
    TEST_ASSERT_LESS_THAN(ASK, askServices(q));
    Bytes a;
    put(a, {0, 0x8400, 0, 2, 0, 0});
    label(a, "_googlecast"); label(a, "_tcp"); label(a, "local"); a.push_back(0);
    put(a, {12, 1, 0, 60, 9});
    label(a, "Cast-1"); put(a, {0xC00C});
    put(a, {0xC02E, 16, 0x8001, 0, 60, 19});  // its text, under the name just read
    label(a, "id=1"); label(a, "fn=Kitchen \n!");
    TEST_ASSERT_EQUAL_HEX8(6, a[0x2E]);
    TEST_ASSERT_EQUAL_STRING("Kitchen ?!", dns(a).name.c_str());

    Bytes s;
    put(s, {0, 0x8400, 0, 1, 0, 0});
    label(s, "_sonos"); label(s, "_tcp"); label(s, "local"); s.push_back(0);
    put(s, {12, 1, 0, 60, 12});
    label(s, "R1@Den room");
    TEST_ASSERT_EQUAL_STRING("", dns(s).name.c_str());  // cut off
    s.push_back(0);
    s[s.size() - 14] = 13;
    TEST_ASSERT_EQUAL_STRING("Den room", dns(s).name.c_str());
}

static void test_better_names_win()
{
    Named n;
    n.offer("192.168.1.5", 2);
    n.offer("  ", 2);
    n.offer("A0B1C2D3E4F5", 3);
    TEST_ASSERT_EQUAL(0, n.rank);
    n.offer("host", 1); n.offer("Desk lamp", 3); n.offer("other", 2);
    TEST_ASSERT_EQUAL_STRING("Desk lamp", n.name.c_str());
    n.offer(std::string(39, 'x') + "\xC3\xA9", 4);
    TEST_ASSERT_EQUAL(39, n.name.size());
}

static void test_names_from_netbios()
{
    uint8_t q[ASK];
    TEST_ASSERT_EQUAL(50, askNetbios(q, 7));
    Bytes a(q, q + 50);
    a[2] = 0x84;
    put(a, {0, 0, 40});
    a.push_back(2);
    for (const char* s : {"HOME           ", "DESK-PC        "}) { a.insert(a.end(), s, s + 15); a.push_back(0); put(a, {*s == 'H' ? 0x8400 : 0x0400}); }
    Named n;
    readNetbios(a.data(), a.size(), n);
    TEST_ASSERT_EQUAL_STRING("DESK-PC", n.name.c_str());
}

static void test_hostile_answers()
{
    Bytes loop;
    put(loop, {0, 0x8400, 0, 1, 0, 0, 0xC00C, 12, 1, 0, 60, 2, 0xC00C});
    TEST_ASSERT_EQUAL_STRING("", dns(loop).name.c_str());
    Rng rng(5);
    uint8_t q[ASK];
    const size_t asked = askServices(q);
    for (int i = 0; i < 60000; ++i) {
        Bytes b(i % 2 ? rng.below(200) : asked);
        for (uint8_t& v : b) v = rng.below(256);
        if (!(i % 2)) { std::copy(q, q + asked, b.begin()); for (int k = 0; k < 12; ++k) b[rng.below(asked)] = rng.below(256); }
        if (b.size() > 8) { b[2] = 0x84; b[3] = 0; b[6] = 0; b[7] = 9; }
        const Bytes tight(b);  // its end is the end of its memory
        Named n;
        readDns(tight.data(), tight.size(), n);
        if (b.size() > 57 && i % 3 == 0) { b[12] = 32; b[46] = 0; b[47] = 0x21; readNetbios(b.data(), b.size(), n); }
        TEST_ASSERT_LESS_OR_EQUAL(40, n.name.size());
        for (char c : n.name) TEST_ASSERT_TRUE(static_cast<unsigned char>(c) >= 32);
    }
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_names_and_makers);
    RUN_TEST(test_trackers);
    RUN_TEST(test_hostile_input);
    RUN_TEST(test_kicks);
    RUN_TEST(test_eapol);
    RUN_TEST(test_best_channel);
    RUN_TEST(test_flood_needs_many_at_once);
    RUN_TEST(test_names_from_the_router);
    RUN_TEST(test_names_from_services);
    RUN_TEST(test_better_names_win);
    RUN_TEST(test_names_from_netbios);
    RUN_TEST(test_hostile_answers);
    return UNITY_END();
}
