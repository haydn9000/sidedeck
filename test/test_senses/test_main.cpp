#include <battery.h>
#include <charge.h>
#include <glow.h>
#include <speech.h>
#include <synth.h>
#include <unity.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

using namespace core;

void setUp() {}
void tearDown() {}

static std::vector<float> render(Synth& s, Tone t)
{
    std::vector<float> all;
    s.start(t);
    while (s.active() && all.size() < Synth::RATE * 10) {
        float block[512] = {};
        s.mix(block, 256);
        for (int i = 0; i < 256; ++i) all.push_back(block[i * 2]);
    }
    return all;
}

// SOUNDS_OUT=folder also saves them as raw 16-bit sound, to listen to
static void test_every_sound_is_heard_ends_and_does_not_clip()
{
    for (int i = 0; i < static_cast<int>(Tone::COUNT); ++i) {
        if (static_cast<Tone>(i) == Tone::Boot) continue;  // a recording, see below
        std::vector<float> echo(Synth::ECHO);
        Synth s(echo.data());
        const auto v = render(s, static_cast<Tone>(i));
        float peak = 0, step = 0;
        for (size_t k = 0; k < v.size(); ++k) { peak = std::max(peak, fabsf(v[k])); if (k) step = std::max(step, fabsf(v[k] - v[k - 1])); }
        char msg[60];
        snprintf(msg, sizeof msg, "sound %d: peak %.2f, %.2f s", i, peak, v.size() / float(Synth::RATE));
        TEST_MESSAGE(msg);
        TEST_ASSERT_TRUE_MESSAGE(peak > .05f && peak < 1, msg);
        TEST_ASSERT_TRUE_MESSAGE(v.size() < Synth::RATE * 4u, msg);
        TEST_ASSERT_TRUE_MESSAGE(fabsf(v.back()) < .005f, msg);
        if (const char* dir = getenv("SOUNDS_OUT")) {
            FILE* f = fopen((std::string(dir) + "/" + std::to_string(i) + ".raw").c_str(), "wb");
            for (float x : v) { const short q = static_cast<short>(x * 32000); fwrite(&q, 2, 1, f); }
            fclose(f);
        }
    }
}

static void test_every_line_is_spoken_ends_and_does_not_clip()
{
    FILE* f = fopen("art/voice.bin", "rb");
    TEST_ASSERT_NOT_NULL(f);
    std::vector<uint8_t> file(1 << 20);
    file.resize(fread(file.data(), 1, file.size(), f));
    fclose(f);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Line::COUNT), file[0] | file[1] << 8);
    Speech s(file.data());
    size_t bytes = 2 + 4 * static_cast<int>(Line::COUNT);
    for (int i = 0; i < static_cast<int>(Line::COUNT); ++i) {
        s.start(static_cast<Line>(i));
        float peak = 0, last = 0, sum = 0;
        int n = 0;
        while (s.playing() && n < 10 * Synth::RATE) {
            float block[512] = {};
            s.mix(block, 256, 1);
            for (int k = 0; k < 256; ++k) { peak = std::max(peak, fabsf(block[k * 2])); sum += block[k * 2]; }
            last = block[510];
            n += 256;
        }
        char msg[60];
        snprintf(msg, sizeof msg, "line %d: peak %.2f, %.2f s", i, peak, n / float(Synth::RATE));
        TEST_ASSERT_TRUE_MESSAGE(peak > .8f && peak < 1, msg);
        TEST_ASSERT_TRUE_MESSAGE(n > Synth::RATE / 4 && n < Synth::RATE * (i < 2 ? 5 : 2), msg);
        TEST_ASSERT_TRUE_MESSAGE(fabsf(last) < .02f && fabsf(sum / n) < .02f, msg);
        const uint8_t* l = file.data() + 2 + i * 4;
        bytes += ((l[0] | l[1] << 8 | l[2] << 16) + 1) / 2;
    }
    TEST_ASSERT_EQUAL_UINT32(file.size(), bytes);
    s.start(Line::COUNT);
    TEST_ASSERT_FALSE(s.playing());
}

static void test_sound_works_without_echo_memory()
{
    Synth s(nullptr);
    TEST_ASSERT_TRUE(render(s, Tone::Win).size() > Synth::RATE);
    s.start(static_cast<Tone>(99));
    TEST_ASSERT_FALSE(s.active());
}

static bool runFor(Charge& c, float& v, float perMinute, int seconds, uint32_t& ms, bool computer = false)
{
    bool event = false;
    for (int i = 0; i < seconds / 2; ++i, ms += 2000) { v += perMinute / 30; event |= c.update(v + (i % 2 ? .004f : -.004f), computer, ms); }
    return event;
}

static void test_computer_means_charging_at_once()
{
    Charge c; float v = 3.8f; uint32_t ms = 0;
    TEST_ASSERT_TRUE(runFor(c, v, 0, 2, ms, true));
    TEST_ASSERT_TRUE(c.on());
    TEST_ASSERT_TRUE(runFor(c, v, 0, 2, ms));
    TEST_ASSERT_FALSE(c.on());
}

static void test_plain_charger_by_its_jump()
{
    Charge c; float v = 3.7f; uint32_t ms = 0;
    TEST_ASSERT_FALSE(runFor(c, v, -.001f, 700, ms));
    TEST_ASSERT_FALSE(c.on());
    v += .06f;
    TEST_ASSERT_TRUE(runFor(c, v, .003f, 10, ms));
    TEST_ASSERT_TRUE(c.on());
    runFor(c, v, .003f, 1200, ms);
    runFor(c, v, 0, 1200, ms);  // nearly full: the voltage stands still
    TEST_ASSERT_TRUE(c.on());
    v -= .06f;
    TEST_ASSERT_TRUE(runFor(c, v, -.002f, 10, ms));
    TEST_ASSERT_FALSE(c.on());
}

static void test_plain_charger_by_its_climb_and_a_wrong_guess_corrects_itself()
{
    Charge c; float v = 3.7f; uint32_t ms = 0;
    runFor(c, v, .0012f, 960, ms);
    TEST_ASSERT_TRUE(c.on());
    runFor(c, v, -.001f, 660, ms);
    TEST_ASSERT_FALSE(c.on());
    runFor(c, v, 0, 600, ms);
    v += .03f;  // the screen went off: less load, not a charger
    TEST_ASSERT_FALSE(runFor(c, v, -.001f, 20, ms));
    TEST_ASSERT_FALSE(c.on());
}

static int bright(uint32_t c) { return std::max<int>(std::max(c >> 16 & 255, c >> 8 & 255), c & 255); }

static void test_light_is_dark_when_it_should_be()
{
    Glow g;
    Glow::Scene s;
    s.strength = 0;
    g.spark(Tone::Win);
    for (int i = 0; i < 100; ++i) TEST_ASSERT_EQUAL(0, g.step(s, .03f));
    s.strength = 100;
    s.screen = false;  // screen off on battery: save it
    for (int i = 0; i < 100; ++i) g.step(s, .03f);
    TEST_ASSERT_EQUAL(0, g.step(s, .03f));
    s.charging = true;
    s.battery = 95;
    uint32_t most = 0;
    for (int i = 0; i < 200; ++i) { const uint32_t c = g.step(s, .03f); if (bright(c) > bright(most)) most = c; }
    TEST_ASSERT_TRUE((most >> 8 & 255) > (most >> 16 & 255));  // nearly full is green
}

// Fast flashing can hurt people. Count swings from dark to bright in any one second.
static void test_light_never_flashes_more_than_three_times_a_second()
{
    for (int mode = 0; mode < 8; ++mode) {
        Glow g;
        Glow::Scene s;
        s.strength = 100;
        s.battery = mode == 1 ? 10 : 60;
        s.ringing = mode == 2;
        s.recording = mode == 4;
        if (mode == 3) s.look = Glow::Look::Siren;
        s.charging = mode == 5;
        if (mode == 5) s.screen = false;
        if (mode == 6) g.spark(Tone::Boot);
        if (mode == 7) g.spark(Tone::Plug);
        std::vector<int> ups;
        bool high = false;
        for (int i = 0; i < 6000; ++i) {
            const int b = bright(g.step(s, .01f));
            if (!high && b > 100) { high = true; ups.push_back(i); }
            if (high && b < 40) high = false;
        }
        for (size_t k = 3; k < ups.size(); ++k) TEST_ASSERT_TRUE_MESSAGE(ups[k] - ups[k - 3] >= 100, std::to_string(mode).c_str());
    }
}

static void test_battery_log_speed()
{
    TEST_ASSERT_EQUAL(0, batteryPercent(3.0f));
    TEST_ASSERT_EQUAL(0, batteryPercent(NAN));
    TEST_ASSERT_EQUAL(100, batteryPercent(4.3f));
    TEST_ASSERT_FLOAT_WITHIN(.6f, 50, batteryPercent(3.83f));
    BatteryLog l;
    float s;
    for (int i = 0; i < 30; ++i) l.add(50 + i, true, true);
    TEST_ASSERT_TRUE(l.speed(s));
    TEST_ASSERT_FLOAT_WITHIN(1, 60, s);
    l.add(80, false, true);
    TEST_ASSERT_EQUAL(1, l.run());
    TEST_ASSERT_FALSE(l.speed(s));  // a new run starts learning again
    for (int i = 1; i < 300; ++i) l.add(80 - i / 6.f, false, true);  // 10% an hour, and more than it can keep
    TEST_ASSERT_TRUE(l.speed(s));
    TEST_ASSERT_FLOAT_WITHIN(.5f, -10, s);
    l.add(30, false, false);  // the screen went off
    TEST_ASSERT_FALSE(l.speed(s));
}

static void test_week_of_battery()
{
    WeekLog w;
    constexpr int NOW = WeekLog::KEEP - 1, H = 499000;
    TEST_ASSERT_EQUAL(-1, w.at(NOW));
    TEST_ASSERT_TRUE(w.add(H, 90, false));
    TEST_ASSERT_FALSE(w.add(H, 88, true));  // the same hour: the latest counts
    TEST_ASSERT_EQUAL(88, w.at(NOW));
    TEST_ASSERT_TRUE(w.chargingAt(NOW));
    TEST_ASSERT_TRUE(w.add(H + 5, 0, false));
    TEST_ASSERT_EQUAL(0, w.at(NOW));
    TEST_ASSERT_EQUAL(-1, w.at(NOW - 1));  // asleep
    TEST_ASSERT_EQUAL(88, w.at(NOW - 5));
    w.add(H + 4, 50, false);  // a clock corrected by a minute
    TEST_ASSERT_EQUAL(0, w.at(NOW));
    w.add(H + 5 + WeekLog::KEEP - 1, 40, false);
    TEST_ASSERT_EQUAL(0, w.at(0));
    TEST_ASSERT_EQUAL(-1, w.at(1));
    w.add(H - 100, 30, false);  // set back: the old hours lie in the future
    TEST_ASSERT_EQUAL(30, w.at(NOW));
    TEST_ASSERT_EQUAL(-1, w.at(NOW - 1));
    w.add(H + 100000, 20, false);
    TEST_ASSERT_EQUAL(-1, w.at(NOW - 1));
}

static void test_what_a_sleep_used()
{
    Slept r;
    TEST_ASSERT_TRUE(judgeSleep(3.87f, 3.83f, 10 * 3600, r));  // 60% to 50%
    TEST_ASSERT_TRUE(r.sure());
    TEST_ASSERT_FLOAT_WITHIN(.1f, 1, r.perHour());  // of 3000 mAh: 30 mA
    TEST_ASSERT_TRUE(judgeSleep(3.87f, 3.83f, 5 * 3600, r));
    TEST_ASSERT_FALSE(r.sure());  // too short
    TEST_ASSERT_TRUE(judgeSleep(3.87f, 3.865f, 10 * 3600, r));
    TEST_ASSERT_FALSE(r.sure());  // too small
    const Slept before = r;
    TEST_ASSERT_FALSE(judgeSleep(3.83f, 3.87f, 10 * 3600, r));  // charged
    TEST_ASSERT_FALSE(judgeSleep(3.87f, 3.83f, -5, r));
    TEST_ASSERT_EQUAL(before.seconds, r.seconds);  // the old one stays
    TEST_ASSERT_TRUE(judgeSleep(4.2f, 4.18f, 10 * 3600, r));  // still full
    TEST_ASSERT_FALSE(r.sure());
}

static void test_empty_battery_turns_off_but_not_for_a_dip()
{
    EmptyBattery e;
    TEST_ASSERT_FALSE(e.update(3.35f, false, 1000));
    TEST_ASSERT_FALSE(e.update(3.35f, false, 20000));
    TEST_ASSERT_FALSE(e.update(3.45f, false, 20500));  // it was only a loud sound
    TEST_ASSERT_FALSE(e.update(3.35f, false, 30000));
    TEST_ASSERT_TRUE(e.update(3.35f, false, 50000));
    TEST_ASSERT_FALSE(e.update(3.35f, true, 50001));  // plugged into a computer
    TEST_ASSERT_FALSE(e.update(0.1f, false, 60000));
    TEST_ASSERT_FALSE(e.update(0.1f, false, 99000));  // no battery at all
}

static void test_idle_counts_from_the_last_time_it_was_busy()
{
    Idle i;
    TEST_ASSERT_FALSE(i.update(false, 30, 1000));
    TEST_ASSERT_FALSE(i.update(true, 30, 1000 + 1799999));
    TEST_ASSERT_TRUE(i.update(true, 30, 1000 + 1800000));
    TEST_ASSERT_FALSE(i.update(false, 30, 1900000));  // music
    TEST_ASSERT_FALSE(i.update(true, 30, 1900001));
    TEST_ASSERT_FALSE(i.update(true, 0, 90000000));  // never
    TEST_ASSERT_FALSE(i.update(false, 10, 0xFFFFFF00u));
    TEST_ASSERT_TRUE(i.update(true, 10, 600000));  // across the clock's turn
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_every_sound_is_heard_ends_and_does_not_clip);
    RUN_TEST(test_every_line_is_spoken_ends_and_does_not_clip);
    RUN_TEST(test_sound_works_without_echo_memory);
    RUN_TEST(test_computer_means_charging_at_once);
    RUN_TEST(test_plain_charger_by_its_jump);
    RUN_TEST(test_plain_charger_by_its_climb_and_a_wrong_guess_corrects_itself);
    RUN_TEST(test_light_is_dark_when_it_should_be);
    RUN_TEST(test_light_never_flashes_more_than_three_times_a_second);
    RUN_TEST(test_battery_log_speed);
    RUN_TEST(test_week_of_battery);
    RUN_TEST(test_what_a_sleep_used);
    RUN_TEST(test_empty_battery_turns_off_but_not_for_a_dip);
    RUN_TEST(test_idle_counts_from_the_last_time_it_was_busy);
    return UNITY_END();
}
