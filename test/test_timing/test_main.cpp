#include <sun.h>
#include <editor.h>
#include <timing.h>
#include <unity.h>

using namespace core;
void setUp() {}
void tearDown() {}

void test_stopwatch_adds_up_over_stops()
{
    Stopwatch w;
    TEST_ASSERT_EQUAL_UINT32(0, w.elapsed(5000));
    w.start(1000);
    w.start(1500);  // a second press changes nothing
    TEST_ASSERT_EQUAL_UINT32(2000, w.elapsed(3000));
    w.stop(4000);
    TEST_ASSERT_EQUAL_UINT32(3000, w.elapsed(90000));
    w.start(100000);
    TEST_ASSERT_EQUAL_UINT32(3500, w.elapsed(100500));
}

void test_laps_newest_first_and_the_oldest_go()
{
    Stopwatch w;
    w.start(0);
    w.lap(1000);
    w.lap(3000);
    TEST_ASSERT_EQUAL_UINT32(2000, w.took(0));
    TEST_ASSERT_EQUAL_UINT32(1000, w.took(1));
    TEST_ASSERT_EQUAL_UINT32(0, w.took(2));
    for (int i = 1; i <= 60; ++i) w.lap(3000 + i * i);
    TEST_ASSERT_EQUAL_INT(62, w.laps());
    TEST_ASSERT_EQUAL_INT(Stopwatch::LAPS, w.kept());
    TEST_ASSERT_EQUAL_UINT32(60 * 60 - 59 * 59, w.took(0));
}

void test_rounds_run_through_to_the_end()
{
    using E = Intervals::Event;
    Intervals i;
    i.start({10, 5, 2, 0}, 0);
    int work = 0, rest = 0, count = 0, done = 0;
    for (uint64_t t = 0; t <= 40000; t += 100) {
        const E e = i.step(t);
        work += e == E::Work; rest += e == E::Rest; count += e == E::Count;
        if (e == E::Done) { ++done; TEST_ASSERT_EQUAL_UINT32(25000, t); }
    }
    TEST_ASSERT_EQUAL_INT(1, work);  // the first began with start()
    TEST_ASSERT_EQUAL_INT(1, rest);  // none after the last round
    TEST_ASSERT_EQUAL_INT(9, count);
    TEST_ASSERT_EQUAL_INT(1, done);
    TEST_ASSERT_TRUE(i.phase() == Intervals::Phase::Off);
}

void test_late_steps_lose_no_time_and_pause_keeps_it()
{
    Intervals i;
    i.start({10, 5, 3, 5}, 0);
    TEST_ASSERT_TRUE(i.phase() == Intervals::Phase::Ready);
    TEST_ASSERT_TRUE(i.step(5700) == Intervals::Event::Work);
    TEST_ASSERT_FLOAT_WITHIN(.01f, 9.3f, i.left(5700));
    i.pause(6000);
    TEST_ASSERT_TRUE(i.step(99000) == Intervals::Event::None);
    TEST_ASSERT_FLOAT_WITHIN(.01f, 9, i.left(99000));
    i.resume(100000);
    TEST_ASSERT_FLOAT_WITHIN(.01f, 8, i.left(101000));
    TEST_ASSERT_EQUAL_INT(1, i.round());
}

void test_days_between_dates()
{
    TEST_ASSERT_EQUAL_INT(0, dayNumber(1970, 1, 1));
    TEST_ASSERT_EQUAL_INT(1, dayNumber(2027, 1, 1) - dayNumber(2026, 12, 31));
    TEST_ASSERT_EQUAL_INT(366, dayNumber(2029, 1, 1) - dayNumber(2028, 1, 1));
    TEST_ASSERT_EQUAL_INT(29, daysIn(2028, 2));
    TEST_ASSERT_EQUAL_INT(28, daysIn(2100, 2));
    TEST_ASSERT_EQUAL_INT(31, daysIn(2026, 12));
}

void test_breath_fills_holds_and_empties()
{
    const float box[4] = {4, 4, 4, 4}, calm[4] = {4, 7, 8, 0};
    TEST_ASSERT_EQUAL_INT(0, breathe(box, 1).phase);
    TEST_ASSERT_FLOAT_WITHIN(.01f, .5f, breathe(box, 2).size);
    TEST_ASSERT_FLOAT_WITHIN(.01f, 1, breathe(box, 6).size);
    TEST_ASSERT_EQUAL_INT(3, breathe(box, 13).phase);
    TEST_ASSERT_EQUAL_INT(2, breathe(calm, 18.9f).phase);
    TEST_ASSERT_EQUAL_INT(0, breathe(calm, 19.1f).phase);
}

void test_backspace_takes_whole_letters()
{
    std::string s = "a\xC3\xA9\xE2\x82\xAC";
    dropLetter(s);
    TEST_ASSERT_EQUAL_STRING("a\xC3\xA9", s.c_str());
    dropLetter(s);
    TEST_ASSERT_EQUAL_STRING("a", s.c_str());
    dropLetter(s);
    dropLetter(s);
    TEST_ASSERT_TRUE(s.empty());
}

void test_sun_in_london_and_beyond()
{
    const Sun summer = sunOf(51.5f, -.12f, 171, 60), winter = sunOf(51.5f, -.12f, 354, 0);
    TEST_ASSERT_INT_WITHIN(4, 4 * 60 + 43, summer.rise);
    TEST_ASSERT_INT_WITHIN(4, 21 * 60 + 21, summer.set);
    TEST_ASSERT_INT_WITHIN(4, 8 * 60 + 4, winter.rise);
    TEST_ASSERT_INT_WITHIN(4, 15 * 60 + 53, winter.set);
    TEST_ASSERT_EQUAL_FLOAT(0, skyHour(720, sunOf(78, 15, 354, 60)));   // polar night
    TEST_ASSERT_EQUAL_FLOAT(12, skyHour(0, sunOf(78, 15, 171, 120)));  // midnight sun
}

void test_the_sky_is_dark_when_it_is_dark_outside()
{
    const Sun winter{8 * 60, 16 * 60};
    TEST_ASSERT_TRUE(skyHour(12 * 60, winter) > 8 && skyHour(12 * 60, winter) < 17.5f);
    TEST_ASSERT_EQUAL_FLOAT(18.7f, skyHour(16 * 60, winter));
    TEST_ASSERT_TRUE(skyHour(17 * 60, winter) >= 20);
    TEST_ASSERT_TRUE(skyHour(7 * 60, winter) < 5.5f);
    TEST_ASSERT_TRUE(skyHour(20 * 60, {5 * 60, 21 * 60}) <= 17.5f);  // a light summer evening
    for (const Sun s : {winter, Sun{4 * 60, 22 * 60}, Sun{}}) for (int m = 1; m < 1440; ++m) TEST_ASSERT_TRUE(skyHour(m, s) > skyHour(m - 1, s));
}

void test_writing()
{
    Editor e("buy red milk");
    e.place(5);
    e.word();
    TEST_ASSERT_EQUAL(4, e.from());
    TEST_ASSERT_EQUAL(7, e.to());
    e.put('2', 12);  // full, but it takes the place of a word
    TEST_ASSERT_EQUAL_STRING("buy 2 milk", e.text().c_str());
    TEST_ASSERT_EQUAL(5, e.at());
    TEST_ASSERT_TRUE(e.undoes());
    e.undo();
    TEST_ASSERT_EQUAL_STRING("buy red milk", e.text().c_str());
    TEST_ASSERT_FALSE(e.undoes());
    TEST_ASSERT_FALSE(e.put('x', 12));
    e.word();  // behind the last one
    e.erase();
    TEST_ASSERT_EQUAL_STRING("buy red ", e.text().c_str());
    e.all();
    e.all();
    TEST_ASSERT_FALSE(e.selected());
    e.all();
    e.erase();
    TEST_ASSERT_TRUE(e.text().empty());
    e.erase();  // nothing left: the way back stays
    e.all();
    e.word();
    TEST_ASSERT_FALSE(e.selected());
    e.undo();
    TEST_ASSERT_EQUAL_STRING("buy red ", e.text().c_str());
    e.place(3);
    e.erase();
    e.put('n', 20);
    TEST_ASSERT_EQUAL_STRING("bun red ", e.text().c_str());
    TEST_ASSERT_FALSE(e.undoes());
    e.place(1);
    e.word();
    e.turn();
    e.place(5, true);  // slid on, from the word's end
    TEST_ASSERT_EQUAL(3, e.from());
    TEST_ASSERT_EQUAL(5, e.to());
    e.place(99);
    TEST_ASSERT_EQUAL(8, e.at());
    Editor u("a\xC3\xA9z");
    u.place(3);
    u.erase();
    TEST_ASSERT_EQUAL_STRING("az", u.text().c_str());
    TEST_ASSERT_EQUAL(1, u.at());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_writing);
    RUN_TEST(test_stopwatch_adds_up_over_stops);
    RUN_TEST(test_laps_newest_first_and_the_oldest_go);
    RUN_TEST(test_rounds_run_through_to_the_end);
    RUN_TEST(test_late_steps_lose_no_time_and_pause_keeps_it);
    RUN_TEST(test_days_between_dates);
    RUN_TEST(test_breath_fills_holds_and_empties);
    RUN_TEST(test_backspace_takes_whole_letters);
    RUN_TEST(test_sun_in_london_and_beyond);
    RUN_TEST(test_the_sky_is_dark_when_it_is_dark_outside);
    return UNITY_END();
}
