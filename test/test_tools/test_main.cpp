#include <coin.h>
#include <die.h>
#include <convert.h>
#include <cron.h>
#include <listen.h>
#include <scape.h>
#include <lamps.h>
#include <password.h>
#include <stations.h>
#include <subnet.h>
#include <unity.h>

#include <algorithm>
#include <random>
#include <set>
#include <vector>

using namespace core;
void setUp() {}
void tearDown() {}

static std::vector<int16_t> string(float hz, float loud, int n = 2048)  // with overtones and some noise, like a plucked one
{
    std::vector<int16_t> v(n);
    std::mt19937 r(5);
    for (int i = 0; i < n; ++i) {
        const float p = 6.283185f * hz * i / 22050;
        v[i] = 700 + loud * 12000 * (.5f * sinf(p) + .6f * sinf(2 * p + 1) + .3f * sinf(3 * p + 2) + .1f * sinf(5 * p)) + static_cast<int>(r() % 100) - 50;
    }
    return v;
}

static void test_stations_from_the_card()
{
    Station s;
    TEST_ASSERT_TRUE(readStation("  Night FM | jazz | http://example.org/live \r", s));
    TEST_ASSERT_EQUAL_STRING("Night FM", s.name.c_str());
    TEST_ASSERT_EQUAL_STRING("jazz", s.about.c_str());
    TEST_ASSERT_EQUAL_STRING("http://example.org/live", s.url.c_str());
    TEST_ASSERT_TRUE(readStation("\xEF\xBB\xBFTwo|https://example.org/a", s));
    TEST_ASSERT_EQUAL_STRING("Two", s.name.c_str());
    TEST_ASSERT_EQUAL_STRING("", s.about.c_str());
    for (const char* bad : {"", "   ", "|", "||", "# note | x | http://a.b", "No address", "A | b | ftp://a.b", "A | b | http://", "A | b | http://a b", " | b | http://a.b"})
        TEST_ASSERT_FALSE_MESSAGE(readStation(bad, s), bad);
    TEST_ASSERT_FALSE(readStation("A | b | http://" + std::string(200, 'x'), s));
    TEST_ASSERT_FALSE(readStation(std::string(5000, '|'), s));
    TEST_ASSERT_TRUE(readStation(std::string(39, 'x') + "\xC3\xA9 | b | http://a.b", s));
    TEST_ASSERT_EQUAL(39, s.name.size());  // the letter that did not fit is gone whole
}

static void test_lights_in_order()
{
    std::vector<Light> all = {{"light.a", "desk", false, true}, {"light.b", "Bed", true, true}, {"light.c", "attic", false, false}, {"light.d", "Zoo", false, true}};
    auto order = [&](LightSort how) { arrange(all, how, [](const Light& k) { return k.id == "light.d"; }); std::string o; for (const Light& k : all) o += k.id.back(); return o; };
    TEST_ASSERT_EQUAL_STRING("dcba", order(LightSort::Name).c_str());
    TEST_ASSERT_EQUAL_STRING("dabc", order(LightSort::NameDown).c_str());
    TEST_ASSERT_EQUAL_STRING("dbac", order(LightSort::OnFirst).c_str());
}

static void test_song_titles()
{
    TEST_ASSERT_EQUAL_STRING("A - B", songOf("A - B").c_str());
    TEST_ASSERT_EQUAL_STRING("Band - Song", songOf("Band - text=\"Song\" song_spot=\"M\" id=\"1\"").c_str());
    TEST_ASSERT_EQUAL_STRING("", songOf(" - text=\"Spot Block End\" length=\"0\"").c_str());
    TEST_ASSERT_EQUAL_STRING("Band - So", songOf("Band - text=\"So").c_str());  // cut off
}

static void test_home_assistant_input()
{
    TEST_ASSERT_EQUAL_STRING("http://homeassistant.local:8123", homeAddress(" HomeAssistant.local ").c_str());
    TEST_ASSERT_EQUAL_STRING("http://192.168.1.5:8123", homeAddress("192.168.1.5:8123/lovelace/0").c_str());
    TEST_ASSERT_EQUAL_STRING("http://10.0.0.2:80", homeAddress("http://10.0.0.2:80").c_str());
    TEST_ASSERT_EQUAL_STRING("https://my.example", homeAddress("https://my.example/?a=1").c_str());
    for (const char* bad : {"", "  ", "http://", "http://user@host", "host:0", "host:99999", "host:", "host:80a", "ftp://host", "ho st", "-x", "host\r\nX: y"})
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", homeAddress(bad).c_str(), bad);
    TEST_ASSERT_TRUE(lightId("light.kitchen_2"));
    for (const char* bad : {"", "light.", "switch.kitchen", "light.a/../b", "light.A", "light.a b"}) TEST_ASSERT_FALSE_MESSAGE(lightId(bad), bad);
    TEST_ASSERT_EQUAL_STRING("living room", lightName(" ", "light.living_room").c_str());
    TEST_ASSERT_EQUAL_STRING("A B", lightName("A\nB", "light.a").c_str());
    TEST_ASSERT_EQUAL(95, lightName(std::string(95, 'x') + "\xC3\xA9", "light.a").size());
    TEST_ASSERT_TRUE(homeKey("eyJhbGciOiJIUzI1NiJ9.abc-DEF_123"));
    TEST_ASSERT_FALSE(homeKey("short"));
    TEST_ASSERT_FALSE(homeKey("eyJhbGciOiJIUzI1NiJ9.abc\r\nX: y"));
}

static void test_tuner_hears_every_string()
{
    std::vector<float> work(1024);
    for (float hz : {41.2f, 55.f, 82.41f, 110.f, 146.83f, 196.f, 246.94f, 329.63f, 440.f, 659.26f, 987.8f})
        for (float off : {-30.f, 0.f, 12.f}) {
            const float want = hz * powf(2, off / 1200), got = pitch(string(want, .5f).data(), 2048, 22050, work.data());
            TEST_ASSERT_FLOAT_WITHIN(3, 0, 1200 * log2f(std::max(1.f, got) / want));  // cents
        }
}
static void test_tuner_stays_silent_on_noise_and_silence()
{
    std::vector<float> work(1024);
    std::vector<int16_t> v(2048, 300);
    TEST_ASSERT_EQUAL_FLOAT(0, pitch(v.data(), 2048, 22050, work.data()));
    std::mt19937 r(3);
    for (auto& x : v) x = r() % 20000 - 10000;
    TEST_ASSERT_EQUAL_FLOAT(0, pitch(v.data(), 2048, 22050, work.data()));
}
static void test_note_names()
{
    TEST_ASSERT_EQUAL(69, nearest(440).note);
    TEST_ASSERT_EQUAL_STRING("E", noteName(nearest(82.41f).note));
    TEST_ASSERT_FLOAT_WITHIN(.5f, 20, nearest(440 * powf(2, 20 / 1200.f)).cents);
    TEST_ASSERT_EQUAL(-1, nearest(0).note);
}
static void test_loudness()
{
    std::vector<int16_t> v(2205);
    for (int i = 0; i < 2205; ++i) v[i] = 32767 * sinf(6.283185f * i / 22.05f);
    TEST_ASSERT_FLOAT_WITHIN(.1f, -3.01f, loudness(v.data(), v.size()));
    for (auto& x : v) x = x / 10 + 2000;  // the offset must not count
    TEST_ASSERT_FLOAT_WITHIN(.2f, -23.01f, loudness(v.data(), v.size()));
}
static void test_soundscapes_play_fade_and_do_not_clip()
{
    FILE* f = fopen("art/scape.bin", "rb");
    TEST_ASSERT_NOT_NULL(f);
    std::vector<uint8_t> file(2 << 20);
    file.resize(fread(file.data(), 1, file.size(), f));
    fclose(f);
    size_t blocks = 0;
    for (int i = 0; i < Scape::RECORDED; ++i) blocks += u32(&file[i * 4]);
    TEST_ASSERT_EQUAL_UINT32(file.size(), Scape::RECORDED * 4 + blocks * 256);
    file.shrink_to_fit();
    for (int k = 1; k < Scape::COUNT; ++k) {
        Scape s(file.data(), 7 + k);
        s.want(static_cast<Scape::Kind>(k));
        float peak = 0, sum = 0;
        for (int b = 0; b < 172 * 60; ++b) {
            float out[512] = {};
            s.mix(out, 256);
            for (float v : out) { TEST_ASSERT_TRUE(std::isfinite(v)); peak = std::max(peak, fabsf(v)); sum += v * v; }
        }
        const float rms = sqrtf(sum / (172 * 60 * 512));
        printf("%s: peak %.2f, level %.3f\n", Scape::name(k), peak, rms);
        TEST_ASSERT_TRUE(peak < 1 && rms > .02f && rms < .3f);
        s.want(Scape::Quiet);
        for (int b = 0; b < 172 * 2; ++b) { float out[512] = {}; s.mix(out, 256); }
        TEST_ASSERT_FALSE(s.active());
    }
}
static void test_passwords()
{
    std::mt19937 r(9);
    std::set<std::string> all;
    for (int i = 0; i < 500; ++i) {
        const std::string s = makeSecret(Secret::Strong, 16, [&] { return static_cast<uint32_t>(r()); });
        TEST_ASSERT_EQUAL(16, s.size());
        TEST_ASSERT_TRUE(s.find_first_of("0123456789") != s.npos && s.find_first_of("!#$%&*+-=?@_") != s.npos);
        all.insert(s);
        const std::string e = makeSecret(Secret::Easy, 12, [&] { return static_cast<uint32_t>(r()); });
        TEST_ASSERT_TRUE(e.find_first_of("0Oo1lI!#$%") == e.npos);
    }
    TEST_ASSERT_EQUAL(500, all.size());
    int count[10] = {};
    for (char c : makeSecret(Secret::Pin, 20000, [&] { return static_cast<uint32_t>(r()); })) ++count[c - '0'];
    for (int n : count) TEST_ASSERT_INT_WITHIN(250, 2000, n);
    TEST_ASSERT_EQUAL(97, secretBits(Secret::Strong, 16));
}
static void test_units()
{
    auto is = [](int q, int a, int b, double v, const char* want) { char s[24]; neat(s, sizeof s, convert(QUANTITY[q], a, b, v)); TEST_ASSERT_EQUAL_STRING(want, s); };
    is(0, 4, 1, 1, "2.54");
    is(0, 7, 3, 1, "1.60934");
    is(1, 2, 0, 10, "4.53592");
    is(2, 1, 0, 212, "100");
    is(2, 1, 0, 32, "0");
    is(2, 0, 1, -40, "-40");
    is(2, 0, 2, 0, "273.15");
    is(3, 4, 0, 1, "236.588");
    is(4, 1, 0, 60, "96.5606");
    for (const auto& q : QUANTITY)
        for (int a = 0; a < q.count; ++a) for (int b = 0; b < q.count; ++b) TEST_ASSERT_TRUE(fabs(convert(q, b, a, convert(q, a, b, 7.5)) - 7.5) < 1e-6);
}
static void test_coin_lands_on_the_side_that_was_drawn()
{
    city::Toss t;
    for (const bool want : {true, false, false, true, true, false}) {
        t.start(want);
        int touches = 0, changes = 0;
        float top = 0, before = 0;
        for (int i = 0; i < 400 && t.flying(); ++i) {
            const bool side = t.showsHeads();
            touches += t.step(1 / 40.f);
            changes += side != t.showsHeads();
            top = std::max(top, t.height());
            TEST_ASSERT_TRUE(t.height() >= 0 && t.height() <= 1);
            if (i > 1 && t.flying()) TEST_ASSERT_TRUE(fabsf(t.angle() - before) < 1.4f);  // never so fast that it seems to turn back
            before = t.angle();
        }
        TEST_ASSERT_FALSE(t.flying());
        TEST_ASSERT_EQUAL(want, t.heads());
        TEST_ASSERT_EQUAL(want, t.showsHeads());
        TEST_ASSERT_EQUAL(3, touches);
        TEST_ASSERT_TRUE(top > .97f && changes >= 7);
    }
}

static void test_dice_settle_on_what_was_drawn()
{
    for (int i = 0; i < 120; ++i) {
        const int want = i % 6 + 1;
        city::Throw t;
        t.start(want, i * 31, i % 3 * .07f);
        int touches = 0;
        for (int k = 0; k < 200 && t.moving(); ++k) { touches += t.step(1 / 45.f); TEST_ASSERT_TRUE(t.height() >= 0 && t.height() <= 1); }
        TEST_ASSERT_FALSE(t.moving());
        TEST_ASSERT_EQUAL(3, touches);
        TEST_ASSERT_EQUAL(want, t.value());
        TEST_ASSERT_EQUAL(want, city::Die::shows(t.pose()));
        TEST_ASSERT_EQUAL(want, city::Die::shows(t.pose(.1f)));  // while it sways
    }
}

static void sees(const char* line, uint32_t network, uint32_t from, uint32_t to, uint32_t hosts)
{
    Subnet n;
    TEST_ASSERT_TRUE_MESSAGE(readSubnet(line, n), line);
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(network, n.network(), line);
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(from, n.from(), line);
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(to, n.to(), line);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(hosts, n.hosts(), line);
}

void test_subnets()
{
    sees("192.168.1.77/24", 0xC0A80100, 0xC0A80101, 0xC0A801FE, 254);
    sees("10.20.30.40/20", 0x0A141000, 0x0A141001, 0x0A141FFE, 4094);
    sees("172.16.5.9/30", 0xAC100508, 0xAC100509, 0xAC10050A, 2);
    sees("10.0.0.3/31", 0x0A000002, 0x0A000002, 0x0A000003, 2);
    sees("10.0.0.3/32", 0x0A000003, 0x0A000003, 0x0A000003, 1);
    sees("1.2.3.4/0", 0, 1, 0xFFFFFFFE, 4294967294u);
    Subnet n{0x01020304, 9};
    for (const char* bad : {"", "1.2.3", "1.2.3.256", "1.2.3.4/33", "1.2.3.4/", "1.2.3.4/8x", "1.2.3.4.5", "1..3.4", " 1.2.3.4", "0001.2.3.4", "1.2.3.4/-1"}) TEST_ASSERT_FALSE_MESSAGE(readSubnet(bad, n), bad);
    TEST_ASSERT_EQUAL_HEX32(0x01020304, n.ip);
    TEST_ASSERT_TRUE(readSubnet("9.8.7.6", n));
    TEST_ASSERT_EQUAL(9, n.prefix);
    char b[16];
    addressText(b, 0xFFFFFFFF);
    TEST_ASSERT_EQUAL_STRING("255.255.255.255", b);
}

static void says(const char* line, const char* words)
{
    Cron c;
    TEST_ASSERT_EQUAL_MESSAGE(-1, c.read(line), line);
    TEST_ASSERT_EQUAL_STRING(line, c.line().c_str());
    TEST_ASSERT_EQUAL_STRING_MESSAGE(words, c.words().c_str(), line);
}

void test_cron_in_words()
{
    says("* * * * *", "Every minute, every day");
    says("30 7 * * 1-5", "At 07:30, Monday to Friday");
    says("*/15 2-4 * * 0", "Every 15 minutes, from 02:00 to 04:45, Sunday");
    says("*/15 2-4 * * 7", "Every 15 minutes, from 02:00 to 04:45, Sunday");
    says("0 * * * *", "Every hour, on the hour, every day");
    says("5 */6 * * SAT,sun", "At 00:05, 06:05, 12:05 and 18:05, Saturday and Sunday");
    says("0 */2 * * *", "On the hour, every 2 hours, every day");
    says("*/40 * * * *", "At minute 0 and 40 of every hour, every day");
    says("0 0 1,15 jan-mar *", "At 00:00, on day 1 and 15 of the month, in January to March");
    says("0 9 13 * 5", "At 09:00, on day 13 of the month, and also every Friday");
    says("0 9 */2 * 5", "At 09:00, on day 1 to 31 in steps of 2 of the month, but only on Friday");
}

void test_cron_refuses()
{
    Cron c;
    c.read("1 2 3 4 5");
    const struct { const char* line; int part; } BAD[] = {{"", 5}, {"* * * *", 5}, {"* * * * * *", 5}, {"60 * * * *", 0}, {"* 24 * * *", 1}, {"* * 0 * *", 2}, {"* * 32 * *", 2}, {"* * * 13 *", 3}, {"* * * * 8", 4},
        {"5-1 * * * *", 0}, {"*/0 * * * *", 0}, {"1, * * * *", 0}, {",1 * * * *", 0}, {"5/10 * * * *", 0}, {"*5 * * * *", 0}, {"1- * * * *", 0}, {"*/ * * * *", 0}, {"mon * * * *", 0}, {"* * * * mo", 4}, {"* * * * fri-mon", 4}, {"99999999999 * * * *", 0}};
    for (const auto& b : BAD) TEST_ASSERT_EQUAL_MESSAGE(b.part, c.read(b.line), b.line);
    TEST_ASSERT_EQUAL_STRING("1 2 3 4 5", c.line().c_str());
}

void test_cron_from_taps()
{
    std::mt19937 r(3);
    for (int i = 0; i < 20000; ++i) {  // whatever is tapped, the line must mean the same
        Cron c, d;
        for (int p = 0; p < Cron::PARTS; ++p) {
            uint64_t v = (uint64_t{r()} << 32 | r()) & (i % 3 ? (uint64_t{r()} << 32 | r()) & (uint64_t{r()} << 32 | r()) : ~uint64_t{0});
            if (i % 5 == 0) v = Cron::every(static_cast<Cron::Part>(p), 1 + r() % 12);
            c.set(static_cast<Cron::Part>(p), v);
        }
        TEST_ASSERT_EQUAL_MESSAGE(-1, d.read(c.line()), c.line().c_str());
        for (int p = 0; p < Cron::PARTS; ++p) TEST_ASSERT_TRUE_MESSAGE(c.values(static_cast<Cron::Part>(p)) == d.values(static_cast<Cron::Part>(p)), c.line().c_str());
    }
    Cron c;
    c.set(Cron::Minute, Cron::every(Cron::Minute, 15));
    c.set(Cron::Hour, 0x3FE00);
    c.set(Cron::Weekday, 0x3E);
    TEST_ASSERT_EQUAL_STRING("*/15 9-17 * * 1-5", c.line().c_str());
    c.set(Cron::Hour, 0);
    TEST_ASSERT_EQUAL_STRING("*/15 * * * 1-5", c.line().c_str());
}

static void runs(const char* line, Cron::Moment t, std::vector<std::string> want)
{
    Cron c;
    TEST_ASSERT_EQUAL(-1, c.read(line));
    for (const auto& w : want) {
        char b[64];
        TEST_ASSERT_TRUE_MESSAGE(c.next(t), line);
        snprintf(b, sizeof b, "%d-%02d-%02d %02d:%02d", t.year, t.month, t.day, t.hour, t.minute);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(w.c_str(), b, line);
    }
}

void test_cron_next_runs()
{
    runs("30 7 * * 1-5", {2026, 12, 30, 7, 30}, {"2026-12-31 07:30", "2027-01-01 07:30", "2027-01-04 07:30"});
    runs("*/15 23 * * *", {2026, 12, 31, 23, 40}, {"2026-12-31 23:45", "2027-01-01 23:00"});
    runs("0 0 29 2 *", {2026, 1, 1, 0, 0}, {"2028-02-29 00:00", "2032-02-29 00:00"});
    runs("0 0 29 2 */7", {2096, 3, 1, 0, 0}, {"2128-02-29 00:00"});  // a Sunday, past the missing one in 2100
    runs("0 9 13 * 5", {2026, 3, 1, 0, 0}, {"2026-03-06 09:00", "2026-03-13 09:00", "2026-03-20 09:00"});
    runs("0 9 13 * 1", {2026, 3, 10, 0, 0}, {"2026-03-13 09:00", "2026-03-16 09:00"});  // one of the two is enough
    Cron c;
    c.read("0 0 31 2,4 *");
    Cron::Moment t{2026, 1, 1, 0, 0};
    TEST_ASSERT_FALSE(c.next(t));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_stations_from_the_card);
    RUN_TEST(test_lights_in_order);
    RUN_TEST(test_song_titles);
    RUN_TEST(test_home_assistant_input);
    RUN_TEST(test_tuner_hears_every_string);
    RUN_TEST(test_tuner_stays_silent_on_noise_and_silence);
    RUN_TEST(test_note_names);
    RUN_TEST(test_loudness);
    RUN_TEST(test_soundscapes_play_fade_and_do_not_clip);
    RUN_TEST(test_passwords);
    RUN_TEST(test_units);
    RUN_TEST(test_subnets);
    RUN_TEST(test_cron_in_words);
    RUN_TEST(test_cron_refuses);
    RUN_TEST(test_cron_from_taps);
    RUN_TEST(test_cron_next_runs);
    RUN_TEST(test_dice_settle_on_what_was_drawn);
    RUN_TEST(test_coin_lands_on_the_side_that_was_drawn);
    return UNITY_END();
}
