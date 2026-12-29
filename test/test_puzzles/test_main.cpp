#include <puzzles.h>
#include <unity.h>

#include <algorithm>

using namespace core;

void setUp() {}
void tearDown() {}

static void test_sudoku_has_one_solution_and_hints_lead_to_it()
{
    for (int level = 0; level < 3; ++level)
        for (uint32_t seed = 1; seed < 25; ++seed) {
            Sudoku s;
            s.make(seed, static_cast<Sudoku::Level>(level));
            uint8_t grid[81];
            int given = 0;
            for (int i = 0; i < 81; ++i) { grid[i] = s.at(i); given += s.given(i); TEST_ASSERT_FALSE(s.clash(i)); }
            TEST_ASSERT_EQUAL(1, Sudoku::count(grid, 2));
            TEST_ASSERT_TRUE(level == 0 ? given == 42 : level == 1 ? given == 34 : given >= 27 && given <= 32);
            TEST_ASSERT_EQUAL(81 - given, s.missing());
            while (s.hint(-1) >= 0) {}
            TEST_ASSERT_TRUE(s.solved());
        }
}

static void test_sudoku_input()
{
    Sudoku s;
    s.make(3, Sudoku::Level::Easy);
    int open = 0, fixed = 0;
    while (s.given(open)) ++open;
    while (!s.given(fixed)) ++fixed;
    TEST_ASSERT_FALSE(s.put(fixed, 1));
    TEST_ASSERT_TRUE(s.mark(open, 4));
    TEST_ASSERT_TRUE(s.note(open, 4));
    TEST_ASSERT_TRUE(s.put(open, 7));
    TEST_ASSERT_FALSE(s.note(open, 4));
    TEST_ASSERT_FALSE(s.mark(open, 4));
    s.put(open, 7);
    TEST_ASSERT_EQUAL(0, s.at(open));
    // A digit that is in the row already is a clash
    const int row = open / 9 * 9;
    int other = row;
    while (!s.given(other)) ++other;
    s.put(open, s.at(other));
    TEST_ASSERT_TRUE(s.clash(open) && s.clash(other));
    TEST_ASSERT_EQUAL(open, s.hint(open));  // a wrong digit gets put right
    TEST_ASSERT_FALSE(s.clash(open));
}

static void test_pixels_need_no_guessing()
{
    const auto c = Pixels::clue(0b11101101);
    TEST_ASSERT_EQUAL(3, c.count);
    TEST_ASSERT_EQUAL(1, c.run[0]);
    TEST_ASSERT_EQUAL(2, c.run[1]);
    TEST_ASSERT_EQUAL(3, c.run[2]);
    const uint8_t cross[8] = {1, 2, 0, 0, 0, 0, 0, 0};  // two cells on a diagonal: the other diagonal looks the same
    TEST_ASSERT_FALSE(Pixels::logical(cross, cross));
    for (uint32_t seed = 1; seed < 60; ++seed) {
        Pixels p;
        p.make(seed);
        TEST_ASSERT_FALSE(p.solved());
        for (int i = 0; i < p.N; ++i) TEST_ASSERT_TRUE(p.row(i).count > 0 && p.column(i).count > 0);
    }
}

static void test_circuit_can_be_completed()
{
    for (uint32_t seed = 1; seed < 60; ++seed) {
        Circuit c;
        c.make(seed);
        TEST_ASSERT_FALSE(c.solved());
        TEST_ASSERT_TRUE(c.live(c.source()));
        int ends = 0;
        for (int i = 0; i < c.CELLS; ++i) { const int n = __builtin_popcount(c.wire(i)); TEST_ASSERT_TRUE(n >= 1 && n <= 3); ends += n; }
        TEST_ASSERT_EQUAL(2 * (c.CELLS - 1), ends);  // a tree: just enough wire to reach everything
        const int was = c.wire(5);
        for (int k = 0; k < 4; ++k) c.turn(5);
        TEST_ASSERT_EQUAL(was, c.wire(5));
    }
}

static void test_blackout_can_be_solved()
{
    for (int level = 1; level < 14; ++level) {
        Blackout b;
        b.make(level * 7, level);
        TEST_ASSERT_FALSE(b.dark());
        // Chase the lights down for every possible first row: one of them must work
        bool ok = false;
        for (int first = 0; first < 32 && !ok; ++first) {
            Blackout t = b;
            for (int c = 0; c < 5; ++c) if (first >> c & 1) t.touch(c);
            for (int i = 5; i < 25; ++i) if (t.lit(i - 5)) t.touch(i);
            ok = t.dark();
        }
        TEST_ASSERT_TRUE(ok);
    }
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_sudoku_has_one_solution_and_hints_lead_to_it);
    RUN_TEST(test_sudoku_input);
    RUN_TEST(test_pixels_need_no_guessing);
    RUN_TEST(test_circuit_can_be_completed);
    RUN_TEST(test_blackout_can_be_solved);
    return UNITY_END();
}
