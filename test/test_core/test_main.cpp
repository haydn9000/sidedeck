#include <alarm.h>
#include <forecast.h>
#include <hopper.h>
#include <unity.h>

using namespace core;

void setUp() {}
void tearDown() {}

static void test_forecast_works_for_a_week_without_internet()
{
    Forecast f;
    Forecast::View v;
    TEST_ASSERT_FALSE(f.at(1798243200, v));  // none yet
    f.start = 1798243200;
    f.lat = 51.5f; f.lon = -.12f;
    for (int i = 0; i < Forecast::HOURS; ++i) f.temp[i] = i % 100;
    TEST_ASSERT_FALSE(f.at(f.start - 1, v));
    TEST_ASSERT_TRUE(f.at(f.start + 25 * 3600 + 1800, v));
    TEST_ASSERT_EQUAL(25, v.hour);
    TEST_ASSERT_EQUAL(1, v.day);
    TEST_ASSERT_EQUAL(1, v.hour0);
    TEST_ASSERT_EQUAL(32, v.next[7]);
    TEST_ASSERT_TRUE(f.at(f.start + 168 * 3600 - 1, v));  // its last hour repeats
    TEST_ASSERT_EQUAL(6, v.day);
    TEST_ASSERT_EQUAL(67, v.next[7]);
    TEST_ASSERT_FALSE(f.at(f.start + 168 * 3600, v));
    TEST_ASSERT_TRUE(f.isFor(51.501f, -.121f));
    TEST_ASSERT_FALSE(f.isFor(48.85f, 2.35f));
}

static void test_alarm_rings_once_and_survives_skipped_minutes()
{
    Alarm a;
    TEST_ASSERT_FALSE(a.due(true, 420, 1, 418));
    TEST_ASSERT_TRUE(a.due(true, 420, 1, 422));  // 420 was never seen exactly
    TEST_ASSERT_FALSE(a.due(true, 420, 1, 422));
    TEST_ASSERT_FALSE(a.due(true, 420, 2, 419));
    TEST_ASSERT_TRUE(a.due(true, 420, 2, 420));
}

static void test_alarm_does_not_ring_when_switched_on_late_or_off()
{
    Alarm a;
    TEST_ASSERT_FALSE(a.due(true, 420, 1, 420));  // switched on during that minute
    TEST_ASSERT_FALSE(a.due(false, 420, 2, 420));
    TEST_ASSERT_FALSE(a.due(true, 420, 2, 421));
    TEST_ASSERT_FALSE(a.due(true, 420, 3, 700));  // the clock jumped hours ahead
}

static void test_alarm_across_midnight()
{
    Alarm a;
    TEST_ASSERT_FALSE(a.due(true, 0, 1, 1439));
    TEST_ASSERT_TRUE(a.due(true, 0, 2, 0));
    TEST_ASSERT_EQUAL(1, Alarm::minutesUntil(0, 1439));
    TEST_ASSERT_EQUAL(1440, Alarm::minutesUntil(420, 420));
}

// A simple player that jumps near each edge must survive: every gap is possible.
static void test_every_gap_can_be_jumped()
{
    for (uint32_t seed = 1; seed <= 40; ++seed) {
        Hopper h(seed);
        h.tap();
        for (int i = 0; i < 40 * 60 && h.state() == Hopper::State::Running; ++i) {
            const float x = h.distance() + Hopper::PLAYER_X;
            for (const auto& r : h.roofs())
                if (x > r.x && x < r.x + r.w && r.x + r.w - x < h.speed() * .05f) h.tap();
            h.step(1 / 40.f);
        }
        TEST_ASSERT_TRUE_MESSAGE(h.state() == Hopper::State::Running, "a roof gap was impossible");
        TEST_ASSERT_LESS_THAN(20, h.roofs().size());
    }
}

static void test_one_boost_per_jump_goes_higher_and_further()
{
    float top[2], far[2];
    for (int boost = 0; boost < 2; ++boost) {
        Hopper h(1);
        h.tap();
        h.tap();
        TEST_ASSERT_FALSE(h.boosted());
        top[boost] = h.y();
        for (int i = 0; i < 200 && h.airborne(); ++i) {
            h.step(1 / 60.f);
            if (boost && h.falling() > 0 && !h.boosted()) h.tap();
            else if (boost && h.boosted() && h.falling() < 0) { const float v = h.falling(); h.tap(); TEST_ASSERT_EQUAL_FLOAT(v, h.falling()); }  // only once
            top[boost] = std::min(top[boost], h.y());
        }
        far[boost] = h.distance();
        TEST_ASSERT_FALSE(h.boosted());  // the next jump has its own
    }
    TEST_ASSERT_TRUE(top[1] < top[0] - 40 && far[1] > far[0] * 1.4f);
}

static void test_not_jumping_loses()
{
    Hopper h(3);
    h.step(1);
    TEST_ASSERT_TRUE(h.state() == Hopper::State::Ready);
    h.tap();
    for (int i = 0; i < 400; ++i) h.step(1 / 30.f);
    TEST_ASSERT_TRUE(h.state() == Hopper::State::Over);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_forecast_works_for_a_week_without_internet);
    RUN_TEST(test_alarm_rings_once_and_survives_skipped_minutes);
    RUN_TEST(test_alarm_does_not_ring_when_switched_on_late_or_off);
    RUN_TEST(test_alarm_across_midnight);
    RUN_TEST(test_every_gap_can_be_jumped);
    RUN_TEST(test_one_boost_per_jump_goes_higher_and_further);
    RUN_TEST(test_not_jumping_loses);
    return UNITY_END();
}
