#include <breaker.h>
#include <fourline.h>
#include <quickdraw.h>
#include <rally.h>
#include <trails.h>
#include <unity.h>
#include <worm.h>

#include <cmath>
#include <cstdlib>

using namespace core;

void setUp() {}
void tearDown() {}

constexpr float DT = 1 / 30.f;

static void test_worm_eats_and_grows()
{
    Worm w(5);
    w.step(1);
    TEST_ASSERT_TRUE(w.state() == Worm::State::Ready);
    // Steer straight to the food: first the row, then the column
    for (int i = 0; i < 3000 && w.score() < 3 && w.state() != Worm::State::Over; ++i) {
        const auto h = w.body().front(), f = w.food();
        if (h.y != f.y) w.turn(h.y < f.y ? Worm::Dir::Down : Worm::Dir::Up);
        else w.turn(h.x < f.x ? Worm::Dir::Right : Worm::Dir::Left);
        w.step(DT);
    }
    TEST_ASSERT_EQUAL(3, w.score());
    TEST_ASSERT_EQUAL(6, w.body().size());
}

static void test_worm_ignores_turning_back_and_dies_on_the_wall()
{
    Worm w(1);
    w.turn(Worm::Dir::Left);
    for (int i = 0; i < 20; ++i) w.step(DT);
    TEST_ASSERT_TRUE(w.state() == Worm::State::Running);
    TEST_ASSERT_GREATER_THAN(6, w.body().front().x);
    TEST_ASSERT_TRUE(w.along() <= 1);
    for (int i = 0; i < 300; ++i) w.step(DT);
    TEST_ASSERT_TRUE(w.state() == Worm::State::Over);
}

static void test_worm_glides_evenly_between_steps()
{
    Worm w(1);
    TEST_ASSERT_EQUAL_FLOAT(0, w.along());
    w.turn(Worm::Dir::Right);
    float before = 0;
    for (int i = 0; i < 60 && w.state() == Worm::State::Running; ++i) {
        const int x = w.body().front().x;
        w.step(DT);
        TEST_ASSERT_TRUE(w.along() >= 0 && w.along() <= 1);
        TEST_ASSERT_TRUE(w.body().front().x > x || w.along() >= before || w.state() == Worm::State::Over);
        before = w.along();
    }
}

static void test_worm_quick_double_turn_makes_a_u_turn()
{
    Worm w(1);
    w.turn(Worm::Dir::Up);
    w.turn(Worm::Dir::Left);
    const int y = w.body().front().y;
    for (int i = 0; i < 12; ++i) w.step(DT);
    TEST_ASSERT_TRUE(w.state() == Worm::State::Running);
    TEST_ASSERT_EQUAL(y - 1, w.body().front().y);
}

static void test_breaker_can_be_cleared_and_lost()
{
    Breaker b;
    b.step(1);
    TEST_ASSERT_TRUE(b.state() == Breaker::State::Ready);
    int i = 0;
    for (; i < 30 * 600 && b.level() < 4; ++i) {
        b.launch();
        b.aim(b.x() + 30 * std::sin(i * .13f));  // follows the ball, hitting it off centre
        b.step(DT);
        TEST_ASSERT_TRUE(b.x() >= 0 && b.x() <= Breaker::W && b.y() >= Breaker::TOP);
    }
    TEST_ASSERT_EQUAL(4, b.level());
    TEST_ASSERT_GREATER_OR_EQUAL(3, b.lives());
    TEST_ASSERT_EQUAL(50 + 32 + 35, b.score());  // full, a pyramid with one hard row, a lattice with two
    b.reset();
    for (i = 0; i < 30 * 120 && b.state() != Breaker::State::Over; ++i) {
        b.launch();
        b.aim(b.x() < 240 ? 480 : 0);
        b.step(DT);
    }
    TEST_ASSERT_TRUE(b.state() == Breaker::State::Over);
    TEST_ASSERT_EQUAL(0, b.lives());
}

static void test_rally_scores_and_ends()
{
    Rally r(4);
    int points = 0;
    for (int i = 0; i < 30 * 300 && r.state() != Rally::State::Over; ++i) {
        r.aim(0, r.y());                       // left never misses
        r.aim(1, r.y() < 177 ? 320 : 0);       // right runs away
        const auto e = r.step(DT);
        points += e.point;
    }
    TEST_ASSERT_TRUE(r.state() == Rally::State::Over);
    TEST_ASSERT_EQUAL(Rally::WIN, r.score(0));
    TEST_ASSERT_EQUAL(0, r.winner());
    TEST_ASSERT_EQUAL(points, r.score(0) + r.score(1));
}

static void test_rally_good_players_keep_it_going_at_top_speed()
{
    Rally r(9);
    int hits = 0;
    for (int i = 0; i < 30 * 120; ++i) {
        r.aim(0, r.y() + 20);
        r.aim(1, r.y() - 20);
        hits += r.step(DT).hit;
        TEST_ASSERT_TRUE(r.y() >= Rally::TOP && r.y() <= Rally::BOTTOM);
    }
    TEST_ASSERT_EQUAL(0, r.score(0) + r.score(1));
    TEST_ASSERT_GREATER_THAN(100, hits);
}

static void run(Trails& t, Trails::State until) { for (int i = 0; i < 900 && t.state() != until; ++i) t.step(DT); }

static void test_trails_head_on_is_nobodys_point()
{
    Trails t;
    run(t, Trails::State::Running);
    run(t, Trails::State::Crashed);
    TEST_ASSERT_TRUE(t.state() == Trails::State::Crashed);
    TEST_ASSERT_EQUAL(3, t.lost());
    TEST_ASSERT_EQUAL(0, t.score(0) + t.score(1));
}

static void test_trails_turns_are_the_riders_own_and_a_crash_scores()
{
    Trails t;
    for (int round = 1; round <= Trails::WIN; ++round) {
        run(t, Trails::State::Running);
        const int y = t.head(0).y;
        t.turn(0, -1);  // rides right, so its left is up
        t.turn(1, -1);  // rides left, so its left is down
        for (int i = 0; i < 6; ++i) t.step(DT);
        TEST_ASSERT_LESS_THAN(y, t.head(0).y);
        TEST_ASSERT_GREATER_THAN(y, t.head(1).y);
        t.turn(1, 1);  // back to riding left: lives longer than side 0, which meets the wall
        while (t.state() == Trails::State::Running) t.step(DT);
        TEST_ASSERT_EQUAL(1, t.lost());
        TEST_ASSERT_EQUAL(round, t.score(1));
    }
    TEST_ASSERT_TRUE(t.state() == Trails::State::Over);
    TEST_ASSERT_EQUAL(1, t.winner());
}

static void test_quickdraw_rewards_speed_and_punishes_haste()
{
    QuickDraw q(2);
    TEST_ASSERT_TRUE(q.press(true, false));  // too early
    TEST_ASSERT_TRUE(q.foul());
    TEST_ASSERT_EQUAL(1, q.score(1));
    TEST_ASSERT_FALSE(q.press(true, false));  // the round is over
    while (!q.step(DT)) {}
    for (int i = 0; i < 6; ++i) q.step(DT);
    TEST_ASSERT_TRUE(q.press(true, false));
    TEST_ASSERT_EQUAL(1, q.score(0));
    TEST_ASSERT_INT_WITHIN(5, 200, q.ms());
    while (!q.step(DT)) {}
    TEST_ASSERT_TRUE(q.press(true, true));
    TEST_ASSERT_EQUAL(-1, q.won());
    TEST_ASSERT_EQUAL(2, q.score(0) + q.score(1));
    for (int i = 0; i < 4; ++i) { while (!q.step(DT)) {} q.press(false, true); }
    TEST_ASSERT_TRUE(q.state() == QuickDraw::State::Over);
}

static void test_four_in_a_row_all_directions()
{
    const char* wins[] = {"0011223", "0101010", "01122323363", "65544343303"};  // across, up, both diagonals
    for (const char* g : wins) {
        FourLine f;
        for (const char* p = g; *p; ++p) {
            TEST_ASSERT_EQUAL_MESSAGE(-1, f.winner(), g);
            TEST_ASSERT_GREATER_OR_EQUAL(0, f.drop(*p - '0'));
        }
        TEST_ASSERT_EQUAL_MESSAGE(0, f.winner(), g);
        int marked = 0;
        for (int r = 0; r < f.ROWS; ++r) for (int c = 0; c < f.COLS; ++c) marked += f.winning(c, r);
        TEST_ASSERT_EQUAL(4, marked);
        TEST_ASSERT_EQUAL(-1, f.drop(6));
    }
}

static void test_four_in_a_row_full_columns_and_draw()
{
    FourLine f;
    for (int i = 0; i < 6; ++i) f.drop(0);
    const int turn = f.turn();
    TEST_ASSERT_EQUAL(-1, f.drop(0));
    TEST_ASSERT_EQUAL(-1, f.drop(7));
    TEST_ASSERT_EQUAL(turn, f.turn());  // a bad move doesn't lose your turn
    // Random games always end, and a full board without a line is a draw
    Rng rng(3);
    int draws = 0;
    for (int g = 0; g < 3000; ++g) {
        f.clear(g % 2);
        TEST_ASSERT_EQUAL(g % 2, f.turn());
        while (!f.over()) f.drop(rng.below(7));
        draws += f.winner() < 0;
    }
    TEST_ASSERT_GREATER_THAN(0, draws);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_worm_eats_and_grows);
    RUN_TEST(test_worm_ignores_turning_back_and_dies_on_the_wall);
    RUN_TEST(test_worm_glides_evenly_between_steps);
    RUN_TEST(test_worm_quick_double_turn_makes_a_u_turn);
    RUN_TEST(test_breaker_can_be_cleared_and_lost);
    RUN_TEST(test_rally_scores_and_ends);
    RUN_TEST(test_rally_good_players_keep_it_going_at_top_speed);
    RUN_TEST(test_trails_head_on_is_nobodys_point);
    RUN_TEST(test_trails_turns_are_the_riders_own_and_a_crash_scores);
    RUN_TEST(test_quickdraw_rewards_speed_and_punishes_haste);
    RUN_TEST(test_four_in_a_row_all_directions);
    RUN_TEST(test_four_in_a_row_full_columns_and_draw);
    return UNITY_END();
}
