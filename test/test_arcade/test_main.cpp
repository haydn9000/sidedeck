#include <code.h>
#include <drive.h>
#include <drop.h>
#include <echo.h>
#include <puck.h>
#include <raid.h>
#include <reversi.h>
#include <unity.h>

#include <cmath>

using namespace core;

void setUp() {}
void tearDown() {}

constexpr float DT = 1 / 30.f;

static int filled(const Drop& d)
{
    int n = 0;
    for (int r = 0; r < d.ROWS; ++r) for (int c = 0; c < d.COLS; ++c) n += d.at(c, r) != 0;
    return n;
}

static void test_drop_pieces_stay_inside_and_every_cell_is_accounted_for()
{
    Rng rng(7);
    int cleared = 0;
    for (uint32_t seed = 1; seed < 300; ++seed) {
        Drop d(seed);
        int cells = 0;
        while (!d.over()) {
            for (int i = rng.below(4); i; --i) d.rotate();
            for (int i = rng.below(9), way = rng.below(2) ? 1 : -1; i; --i) d.move(way);
            for (int i = 0; i < d.piece().count; ++i) TEST_ASSERT_TRUE(d.x() + d.piece().cell[i].x >= 0 && d.x() + d.piece().cell[i].x < d.COLS && d.y() + d.piece().cell[i].y < d.ROWS);
            const int size = d.piece().count, before = d.score();
            const auto e = d.slam();
            TEST_ASSERT_TRUE(e.landed && d.score() >= before + size);
            cells += size - e.cleared * d.COLS;
            cleared += e.cleared;
            if (!d.over()) TEST_ASSERT_EQUAL(cells, filled(d));
            for (int r = 0; r < d.ROWS; ++r) { int n = 0; for (int c = 0; c < d.COLS; ++c) n += d.at(c, r) != 0; TEST_ASSERT_LESS_THAN(d.COLS, n); }
        }
        TEST_ASSERT_FALSE(d.move(1));
    }
    TEST_ASSERT_GREATER_THAN(20, cleared);
}

static void test_drop_falls_by_itself_and_four_turns_come_back()
{
    Drop d(3);
    const int y = d.y();
    for (int i = 0; i < 30; ++i) d.step(DT);
    TEST_ASSERT_GREATER_THAN(y, d.y());
    const auto was = d.piece();
    for (int i = 0; i < 4; ++i) TEST_ASSERT_TRUE(d.rotate());
    for (int i = 0; i < was.count; ++i) { TEST_ASSERT_EQUAL(was.cell[i].x, d.piece().cell[i].x); TEST_ASSERT_EQUAL(was.cell[i].y, d.piece().cell[i].y); }
    TEST_ASSERT_LESS_OR_EQUAL(d.ROWS - 1, d.shadow());
}

static void test_echo_shows_the_row_and_wants_it_back()
{
    Echo e(9);
    for (int round = 1; round <= 20; ++round) {
        int row[Echo::MOST], n = 0;
        for (int i = 0; i < 2000 && e.state() != Echo::State::Listening; ++i) if (const int p = e.step(DT); p >= 0) { row[n++] = p; TEST_ASSERT_EQUAL(p, e.lit()); }
        TEST_ASSERT_EQUAL(round, n);
        for (int i = 0; i < n; ++i) TEST_ASSERT_TRUE(e.press(row[i]));
        TEST_ASSERT_EQUAL(round, e.score());
        TEST_ASSERT_TRUE(e.press(0));  // too early for the next one: doesn't count
    }
    int first = -1;
    while (e.state() != Echo::State::Listening) if (const int p = e.step(DT); p >= 0 && first < 0) first = p;
    TEST_ASSERT_FALSE(e.press((first + 1) % Echo::PADS));
    TEST_ASSERT_TRUE(e.state() == Echo::State::Over);
    TEST_ASSERT_EQUAL(20, e.score());
}

static void test_code_counts_right_and_elsewhere()
{
    auto check = [](const int (&secret)[4], const int (&sign)[4], int right, int elsewhere) {
        const auto g = Code::compare(secret, sign);
        TEST_ASSERT_EQUAL(right, g.right);
        TEST_ASSERT_EQUAL(elsewhere, g.elsewhere);
    };
    check({0, 1, 2, 3}, {0, 1, 2, 3}, 4, 0);
    check({0, 1, 2, 3}, {3, 2, 1, 0}, 0, 4);
    check({0, 0, 1, 1}, {0, 1, 0, 0}, 1, 2);  // doubles count only as often as they are there
    check({5, 5, 5, 5}, {5, 0, 0, 0}, 1, 0);
    check({1, 2, 3, 4}, {0, 0, 5, 5}, 0, 0);
    Code c(4);
    TEST_ASSERT_FALSE(c.guess({0, 1, -1, 2}));
    int right[4];
    for (int i = 0; i < 4; ++i) right[i] = c.secret(i);
    const int wrong[4] = {(right[0] + 1) % 6, right[1], right[2], right[3]};
    for (int i = 0; i < 7; ++i) TEST_ASSERT_TRUE(c.guess(wrong));
    TEST_ASSERT_FALSE(c.over());
    TEST_ASSERT_TRUE(c.guess(right));
    TEST_ASSERT_TRUE(c.won() && c.over());
    TEST_ASSERT_FALSE(c.guess(right));
}

static void test_reversi_rules()
{
    Reversi r;
    int moves = 0;
    for (int sq = 0; sq < 64; ++sq) moves += r.turns(sq) != 0;
    TEST_ASSERT_EQUAL(4, moves);
    TEST_ASSERT_FALSE(r.play(0));
    TEST_ASSERT_EQUAL(0, r.turn());
    Rng rng(5);
    for (int g = 0; g < 300; ++g) {
        r.clear(g % 2);
        while (!r.over()) {
            const int sq = rng.below(64), total = r.count(0) + r.count(1);
            if (!r.turns(sq)) continue;
            const int side = r.turn(), had = r.count(side), won = __builtin_popcountll(r.turns(sq));
            TEST_ASSERT_TRUE(r.play(sq));
            TEST_ASSERT_EQUAL(total + 1, r.count(0) + r.count(1));
            TEST_ASSERT_EQUAL(had + 1 + won, r.count(side));
        }
    }
}

static void test_reversi_computer_beats_chance()
{
    Rng rng(11);
    int won = 0;
    for (int g = 0; g < 20; ++g) {
        Reversi r(g % 2);
        while (!r.over()) {
            if (r.turn() == 1) { TEST_ASSERT_TRUE(r.play(r.think(3))); continue; }
            int sq;
            do sq = rng.below(64); while (!r.turns(sq));
            r.play(sq);
        }
        won += r.winner() == 1;
    }
    TEST_ASSERT_GREATER_THAN(17, won);
}

static void test_puck_stays_in_and_games_end()
{
    Rng rng(2);
    for (uint32_t seed = 1; seed < 20; ++seed) {
        Puck p(seed);
        int goals = 0;
        for (int i = 0; i < 60000 && p.state() != Puck::State::Over; ++i) {
            // Both strike when it is in front of them, and else go home, clumsily
            for (int s = 0; s < 2; ++s) {
                const auto q = p.puck();
                const auto at = p.mallet(s);
                const bool mine = (q.x < Puck::W / 2) == (s == 0) && (s == 0 ? q.x > at.x : q.x < at.x);
                p.aim(s, mine ? q.x : s ? 440 : 40, mine ? q.y + rng.below(40) - 20 : 177 + rng.below(160) - 80);
            }
            const auto e = p.step(DT);
            goals += e.goal >= 0;
            const auto q = p.puck();
            TEST_ASSERT_TRUE(std::isfinite(q.x) && q.y >= Puck::TOP + Puck::R - 1 && q.y <= Puck::BOTTOM - Puck::R + 1 && q.x > -60 && q.x < Puck::W + 60);
            TEST_ASSERT_TRUE(p.mallet(0).x <= Puck::W / 2 && p.mallet(1).x >= Puck::W / 2);
        }
        TEST_ASSERT_TRUE(p.state() == Puck::State::Over);
        TEST_ASSERT_EQUAL(goals, p.score(0) + p.score(1));
        TEST_ASSERT_EQUAL(Puck::WIN, p.score(p.winner()));
    }
}

static void test_drive_always_leaves_a_way()
{
    // Someone who looks ahead and goes to a free lane drives for a long time, whatever comes
    int longest = 0;
    for (uint32_t seed = 1; seed < 40; ++seed) {
        Drive d(seed);
        for (int i = 0; i < 30 * 120 && !d.over(); ++i) {
            float near = 999;
            for (int k = 0; k < d.CARS; ++k) if (const auto& t = d.thing(k); t.kind >= 0 && t.kind < 3 && t.z > -Drive::LENGTH - 1) near = std::fmin(near, t.z);
            bool full[3] = {};
            for (int k = 0; k < d.CARS; ++k) if (const auto& t = d.thing(k); t.kind >= 0 && t.kind < 3 && t.z > -Drive::LENGTH - 1 && t.z < near + 8) full[static_cast<int>(std::lround(t.x / Drive::LANE)) + 1] = true;
            int best = -1;
            for (int l = 0; l < 3; ++l) if (!full[l] && (best < 0 || std::fabs((l - 1) * Drive::LANE - d.x()) < std::fabs((best - 1) * Drive::LANE - d.x()))) best = l;
            TEST_ASSERT_TRUE(best >= 0);
            d.steer((best - 1) * Drive::LANE);
            TEST_ASSERT_FALSE(d.step(DT).crash);
        }
        longest = std::max(longest, d.score());
    }
    TEST_ASSERT_GREATER_THAN(500, longest);
    // And someone who sleeps crashes
    int crashed = 0;
    for (uint32_t seed = 1; seed < 20; ++seed) { Drive d(seed); for (int i = 0; i < 30 * 60 && !d.over(); ++i) d.step(DT); crashed += d.over(); }
    TEST_ASSERT_EQUAL(19, crashed);
}

static void test_raid_can_be_played_and_lost()
{
    int best = 0;
    for (uint32_t seed = 1; seed < 15; ++seed) {
        Raid still(seed), r(seed);
        for (int i = 0; i < 30 * 300 && !still.over(); ++i) still.step(DT);
        TEST_ASSERT_TRUE(still.over());  // standing still is no plan
        for (int i = 0; i < 30 * 60 && !r.over(); ++i) {
            float x = r.x(), low = -99;  // below the lowest one
            for (int k = 0; k < r.FOES; ++k) if (r.foe(k).kind >= 0 && r.foe(k).y > low && r.foe(k).y < r.y() - 60) { low = r.foe(k).y; x = r.foe(k).x; }
            for (int k = 0; k < r.BOLTS; ++k) if (r.bolt(k).on && std::fabs(r.bolt(k).x - r.x()) < 30 && r.y() - r.bolt(k).y > 0 && r.y() - r.bolt(k).y < 120) x = r.x() + (r.bolt(k).x > r.x() ? -60 : 60);
            r.aim(x, 400);
            r.step(DT);
            TEST_ASSERT_TRUE(r.x() >= 0 && r.x() <= r.W && r.lives() <= 5 && r.power() >= 1 && r.power() <= 3);
        }
        best = std::max(best, r.score());
        TEST_ASSERT_GREATER_THAN(100, r.score());
    }
    TEST_ASSERT_GREATER_THAN(1000, best);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_drop_pieces_stay_inside_and_every_cell_is_accounted_for);
    RUN_TEST(test_drop_falls_by_itself_and_four_turns_come_back);
    RUN_TEST(test_echo_shows_the_row_and_wants_it_back);
    RUN_TEST(test_code_counts_right_and_elsewhere);
    RUN_TEST(test_reversi_rules);
    RUN_TEST(test_reversi_computer_beats_chance);
    RUN_TEST(test_puck_stays_in_and_games_end);
    RUN_TEST(test_drive_always_leaves_a_way);
    RUN_TEST(test_raid_can_be_played_and_lost);
    return UNITY_END();
}
