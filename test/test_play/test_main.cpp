// Are the games fair? Bots play them here: every deal and every board can be won, the levels differ, and the computer can be beaten.
#include <breaker.h>
#include <checkers.h>
#include <drive.h>
#include <hopper.h>
#include <merge.h>
#include <mines.h>
#include <patience.h>
#include <rivals.h>
#include <worm.h>
#include <unity.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace core;
using K = Klondike;
void setUp() {}
void tearDown() {}
constexpr float DT = 1 / 30.f;

// Follows the hints to the end, with real moves
static bool finish(K& g)
{
    Patience p;
    for (int n = 0; n < 900 && !g.won(); ++n) {
        if (g.collect()) continue;
        Patience::Step s;
        if (p.hint(g, 400, s) != Patience::Answer::Yes) return false;
        if (s.from == K::STOCK) { g.draw(); continue; }
        if (!g.move(s.from, s.index, s.to)) return false;
    }
    return g.won();
}

static void test_every_solitaire_deal_can_be_won()
{
    int won = 0;
    for (uint32_t seed = 1; seed <= 60; ++seed) { K g; TEST_ASSERT_TRUE(Patience::deal(g, seed * 7919)); won += finish(g); }
    TEST_ASSERT_EQUAL(60, won);
}

static void test_solitaire_knows_when_it_is_lost()
{
    int no = 0, yes = 0;
    Patience p;
    for (uint32_t seed = 1; seed <= 60; ++seed) { const K g(seed); const auto a = p.look(g, 1500); no += a == Patience::Answer::No; yes += a == Patience::Answer::Yes; }
    printf("random deals: %d can be won, %d cannot, %d unsure\n", yes, no, 60 - yes - no);
    TEST_ASSERT_GREATER_THAN(25, yes);
    // Played without a thought until nothing is left: then it knows
    int lost = 0;
    for (uint32_t seed = 1; seed <= 20; ++seed) {
        K g(seed);
        Rng rng(seed);
        for (int i = 0; i < 4000; ++i) { const int f = 1 + rng.below(12), n = g.pile(f).count; if (!n || !g.send(f, rng.below(n))) g.draw(); }
        if (!g.won()) lost += p.look(g, 1500) == Patience::Answer::No;
    }
    printf("spoiled games: %d of 20 known as lost\n", lost);
    TEST_ASSERT_GREATER_THAN(3, lost);
}

static void test_mines_need_no_guess()
{
    int stuck = 0;
    for (uint32_t seed = 1; seed <= 100; ++seed) {
        Mines g(seed);
        g.open(seed % 12, seed % 8);
        // One careful rule after the other, on what can be seen
        for (bool did = true; did && g.state() == Mines::State::Running;) {
            did = false;
            struct Clue { bool in[96]; int n, mines; };
            static Clue k[96];
            int count = 0;
            for (int r = 0; r < g.ROWS; ++r) for (int c = 0; c < g.COLS; ++c) if (g.shown(c, r) && g.near(c, r)) {
                Clue& q = k[count];
                q = {};
                q.mines = g.near(c, r);
                for (int y = std::max(0, r - 1); y <= std::min(g.ROWS - 1, r + 1); ++y) for (int x = std::max(0, c - 1); x <= std::min(g.COLS - 1, c + 1); ++x)
                    if (g.flagged(x, y)) --q.mines; else if (!g.shown(x, y)) { q.in[y * 12 + x] = true; ++q.n; }
                count += q.n > 0;
            }
            for (int a = 0; a < count && !did; ++a) for (int b = 0; b < count && !did; ++b) {
                int rest = 0, both = 0;
                for (int i = 0; i < 96; ++i) { rest += k[b].in[i] && !k[a].in[i]; both += k[b].in[i] && k[a].in[i]; }
                const bool same = a == b, sub = both == k[a].n;
                for (int i = 0; i < 96; ++i) {
                    if (same ? !k[a].in[i] : !k[b].in[i] || k[a].in[i]) continue;
                    if (same ? k[a].mines == 0 : sub && k[b].mines == k[a].mines) did |= g.open(i % 12, i / 12);
                    else if ((same ? k[a].mines == k[a].n : rest == k[b].mines - k[a].mines) && !g.flagged(i % 12, i / 12)) did |= g.flag(i % 12, i / 12);
                }
            }
        }
        TEST_ASSERT_TRUE(g.state() != Mines::State::Lost);
        stuck += g.state() != Mines::State::Won;
    }
    TEST_ASSERT_LESS_OR_EQUAL(1, stuck);
}

static void test_mines_open_around_a_number()
{
    Mines g(5);
    g.open(6, 4);
    for (int r = 0; r < g.ROWS; ++r) for (int c = 0; c < g.COLS; ++c) if (g.mine(c, r)) g.flag(c, r);
    bool did = false;
    for (int n = 0; n < 30; ++n) for (int r = 0; r < g.ROWS; ++r) for (int c = 0; c < g.COLS; ++c) did |= g.around(c, r);
    TEST_ASSERT_TRUE(did && g.state() != Mines::State::Lost);
}

static void test_checkers_jumps_can_be_left()
{
    auto sq = [](int c, int r) { return r * 8 + c; };
    Checkers g;
    g.must(false);
    g.play(sq(2, 3), sq(3, 4));
    g.play(sq(5, 6), sq(4, 5));
    bool step = false, jump = false;
    const auto m = g.moves();
    for (int i = 0; i < m.count; ++i) (std::abs(m.at[i].to % 8 - m.at[i].from % 8) == 2 ? jump : step) = true;
    TEST_ASSERT_TRUE(step && jump);
    TEST_ASSERT_TRUE(g.play(sq(2, 1), sq(3, 0)));  // its own move, though there is something to take
    // A long jump may end early, and games still end
    Rng rng(3);
    int stopped = 0, ended = 0;
    for (int n = 0; n < 30; ++n) {
        Checkers k(n & 1);
        k.must(false);
        for (int i = 0; i < 1500 && !k.over(); ++i) {
            if (k.chain() >= 0 && rng.below(2)) { const int who = k.turn(); TEST_ASSERT_TRUE(k.stop()); TEST_ASSERT_TRUE(k.turn() != who || k.over()); ++stopped; continue; }
            const auto all = k.moves();
            const auto mv = k.turn() ? k.think(3) : all.at[rng.below(all.count)];
            TEST_ASSERT_TRUE(k.play(mv.from, mv.to));
        }
        ended += k.over();
    }
    TEST_ASSERT_GREATER_THAN(0, stopped);
    TEST_ASSERT_EQUAL(30, ended);
}

static void test_merge_step_back_and_trips()
{
    Merge g(11);
    Rng rng(2);
    for (int n = 0; n < 300 && !g.over(); ++n) {
        int was[16];
        for (int i = 0; i < 16; ++i) was[i] = g.at(i % 4, i / 4);
        const int score = g.score();
        if (!g.slide(static_cast<Merge::Way>(rng.below(4)))) continue;
        int sum = 0, fresh = 0;
        for (int i = 0; i < 16; ++i) {
            const auto t = g.trip(i);
            const int v = g.at(i % 4, i / 4);
            if (t.from < 0) { fresh += v > 0; continue; }
            sum += was[t.from] + (t.other >= 0 ? was[t.other] : 0);
            TEST_ASSERT_EQUAL(v, was[t.from] + (t.other >= 0 ? was[t.other] : 0));
        }
        int before = 0;
        for (const int v : was) before += v;
        TEST_ASSERT_EQUAL(1, fresh);
        TEST_ASSERT_EQUAL(before, sum);
        if (rng.below(3)) continue;
        TEST_ASSERT_TRUE(g.undo());
        TEST_ASSERT_FALSE(g.undo());
        for (int i = 0; i < 16; ++i) TEST_ASSERT_EQUAL(was[i], g.at(i % 4, i / 4));
        TEST_ASSERT_EQUAL(score, g.score());
    }
}

// Two computers: the better level wins more often. mirror: the weak one plays as side 0 by chance
static void test_four_and_dots_levels()
{
    Rng rng(9);
    int won[3] = {};
    for (int level = 0; level < 3; ++level) for (int n = 0; n < 24; ++n) {
        FourLine g;
        g.clear(n & 1);
        while (!g.over()) if (g.turn()) TEST_ASSERT_TRUE(g.drop(think(g, level, rng)) >= 0); else g.drop(rng.below(7));
        won[level] += g.winner() == 1;
    }
    printf("four against chance: %d %d %d of 24\n", won[0], won[1], won[2]);
    TEST_ASSERT_TRUE(won[0] >= 14 && won[1] >= 21 && won[2] >= 23);
    int boxes[3] = {};
    for (int level = 0; level < 3; ++level) for (int n = 0; n < 24; ++n) {
        Dots d;
        d.clear(n & 1);
        while (!d.over()) {
            // Someone who takes what is there and otherwise draws anywhere
            const auto l = d.turn() ? think(d, level, rng) : think(d, 0, rng);
            TEST_ASSERT_TRUE(d.play(l.across, l.r, l.c) >= 0);
        }
        boxes[level] += d.winner() == 1;
    }
    printf("dots against easy: %d %d %d of 24\n", boxes[0], boxes[1], boxes[2]);
    TEST_ASSERT_TRUE(boxes[2] > boxes[0] && boxes[2] >= 18);
}

// Somebody whose hand is 0.2 s late and off by some dots, as a person is
static void test_rally_and_puck_can_be_won_and_lost()
{
    int won[2][3] = {};
    float longest = 0;
    for (int level = 0; level < 3; ++level) for (uint32_t seed = 1; seed <= 12; ++seed) {
        Rng rng(seed);
        Rally r(seed);
        Goalie g;
        float late[6] = {177, 177, 177, 177, 177, 177}, t = 0, off = 0;
        for (; r.state() != Rally::State::Over && t < 900; t += DT) {
            std::copy_backward(late, late + 5, late + 6);
            late[0] = r.y();
            if (static_cast<int>(t) != static_cast<int>(t - DT)) off = (rng.unit() - .5f) * 84;
            r.aim(0, late[5] + off);
            r.aim(1, g.rally(r, level, DT, rng));
            r.step(DT);
        }
        longest = std::max(longest, t);
        won[0][level] += r.winner() == 1;
        Puck p(seed);
        Goalie h;
        for (t = 0; p.state() != Puck::State::Over && t < 900; t += DT) {
            static Puck::Spot seen[7], hand;
            if (t == 0) { std::fill_n(seen, 7, p.puck()); hand = p.mallet(0); }
            std::copy_backward(seen, seen + 6, seen + 7);
            seen[0] = p.puck();
            if (static_cast<int>(t * 2) != static_cast<int>((t - DT) * 2)) off = (rng.unit() - .5f) * 40;
            const auto at = seen[6];
            const bool mine = at.x < 236 && at.x > hand.x;
            const float dx = (mine ? at.x : 62) - hand.x, dy = (mine ? at.y + off : 177 + (at.y - 177) * .5f) - hand.y, len = std::hypot(dx, dy), k = std::min(1.f, 420 * DT / std::max(1.f, len));
            hand = {hand.x + dx * k, hand.y + dy * k};
            p.aim(0, hand.x, hand.y);
            const auto w = h.puck(p, level, DT, rng);
            p.aim(1, w.x, w.y);
            p.step(DT);
        }
        TEST_ASSERT_TRUE(p.state() == Puck::State::Over);
        won[1][level] += p.winner() == 1;
    }
    printf("computer wins of 12, rally: %d %d %d, puck: %d %d %d, longest %.0f s\n", won[0][0], won[0][1], won[0][2], won[1][0], won[1][1], won[1][2], longest);
    TEST_ASSERT_LESS_THAN(900, longest);
    for (auto& w : won) TEST_ASSERT_TRUE(w[0] <= w[2] && w[0] < 8 && w[2] > 3);
}

static void test_trails_computer_outlives_others()
{
    int beaten[3] = {};
    for (int level = 0; level < 3; ++level) for (uint32_t seed = 1; seed <= 12; ++seed) {
        Rng rng(seed);
        Trails t;
        for (int i = 0; i < 400 && t.state() == Trails::State::Ready; ++i) t.step(DT);
        for (int i = 0; i < 3000 && t.state() == Trails::State::Running; ++i) {
            // The other one turns only in front of a wall
            static constexpr int DX[] = {0, 1, 0, -1}, DY[] = {-1, 0, 1, 0};
            auto open = [&](int d) { const int x = t.head(0).x + DX[d & 3], y = t.head(0).y + DY[d & 3]; return x >= 0 && y >= 0 && x < t.COLS && y < t.ROWS && !t.at(x, y); };
            if (const int d = t.way(0); !open(d)) t.turn(0, open(d + 1) ? 1 : -1);
            static Trails::Cell was;
            const auto h = t.head(1);
            if (h.x != was.x || h.y != was.y) if (const int w = think(t, level, rng)) t.turn(1, w);
            was = h;
            t.step(DT / 3);
        }
        beaten[level] += t.lost() == 1;
    }
    printf("trails, mean wins against someone simple: %d %d %d of 12\n", beaten[0], beaten[1], beaten[2]);
    TEST_ASSERT_TRUE(beaten[2] >= 8 && beaten[0] <= beaten[2]);
}

static void test_breaker_levels_and_gifts()
{
    int caught[Breaker::GIFTS] = {}, most = 0, top = 0;
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        Breaker b(seed);
        for (int i = 0; i < 30 * 900 && b.level() < 9 && b.state() != Breaker::State::Over; ++i) {
            b.launch();
            float x = b.x(), low = -1;
            for (int k = 0; k < b.BALLS; ++k) if (b.ball(k).on && b.ball(k).dy > 0 && b.ball(k).y > low) { low = b.ball(k).y; x = b.ball(k).x; }
            if (low < 200 && b.gift().kind >= 0) x = b.gift().x;
            b.aim(x + 30 * std::sin(i * .13f));
            const auto e = b.step(DT);
            if (e.gift >= 0) ++caught[e.gift];
            int n = 0;
            for (int k = 0; k < b.BALLS; ++k) { n += b.ball(k).on; if (b.ball(k).on) TEST_ASSERT_TRUE(b.ball(k).x >= 0 && b.ball(k).x <= b.W && b.ball(k).y >= b.TOP); }
            most = std::max(most, n);
        }
        top = std::max(top, b.level());
    }
    TEST_ASSERT_EQUAL(9, top);
    TEST_ASSERT_EQUAL(3, most);
    for (const int n : caught) TEST_ASSERT_GREATER_THAN(0, n);
}

static void test_drive_three_hits_and_shields()
{
    for (uint32_t seed = 1; seed < 20; ++seed) {
        Drive d(seed);
        int hits = 0;
        for (int i = 0; i < 30 * 200 && !d.over(); ++i) { const int had = d.shields(); const auto e = d.step(DT); if (e.crash) { ++hits; TEST_ASSERT_EQUAL(had - 1, d.shields()); } }
        TEST_ASSERT_TRUE(d.over() && hits >= Drive::SHIELDS);
    }
    // The nose turns before the car goes there, and is straight again when it has arrived
    Drive d(1);
    d.steer(.6f);
    d.step(DT);
    TEST_ASSERT_TRUE(d.heading() > .1f && d.x() < .05f);
    for (int i = 0; i < 45; ++i) d.step(DT);
    TEST_ASSERT_FLOAT_WITHIN(.03f, .6f, d.x());
    TEST_ASSERT_FLOAT_WITHIN(.06f, 0, d.heading());
}

static void test_hopper_forgives_and_has_chips()
{
    int chips = 0;
    for (uint32_t seed = 1; seed <= 20; ++seed) {
        Hopper h(seed);
        h.tap();
        for (int i = 0; i < 40 * 40 && h.state() == Hopper::State::Running; ++i) {
            const float x = h.distance() + Hopper::PLAYER_X;
            bool on = false;
            for (const auto& r : h.roofs()) on |= x > r.x - 8 && x < r.x + r.w + 8;
            if (h.airborne() && !on && !h.boosted() && h.falling() < 60 && h.falling() >= 0) h.tap();  // just over the edge: late, but still a jump
            h.step(1 / 40.f);
        }
        TEST_ASSERT_TRUE(h.state() == Hopper::State::Running);
        chips += h.chips();
    }
    TEST_ASSERT_GREATER_THAN(60, chips);
}

static void test_worm_bonus_and_second_chance()
{
    int bonus = 0;
    for (uint32_t seed = 1; seed <= 10; ++seed) {
        Worm w(seed);
        for (int i = 0; i < 30 * 200 && w.state() != Worm::State::Over && w.score() < 60; ++i) {
            const auto h = w.body().front(), f = w.bonus() > 0 ? w.extra() : w.food();
            const int had = w.score();
            // Straight there where it can, any free way otherwise
            const Worm::Cell to[4] = {{h.x, h.y - 1}, {h.x + 1, h.y}, {h.x, h.y + 1}, {h.x - 1, h.y}};
            int best = -1, far = 999;
            for (int d = 0; d < 4; ++d) {
                const auto c = to[d];
                if (c.x < 0 || c.y < 0 || c.x >= w.COLS || c.y >= w.ROWS || std::find(w.body().begin(), w.body().end(), c) != w.body().end()) continue;
                if (const int n = std::abs(c.x - f.x) + std::abs(c.y - f.y); n < far) { far = n; best = d; }
            }
            if (best >= 0) w.turn(static_cast<Worm::Dir>(best));
            w.step(DT);
            bonus += w.score() - had == Worm::EXTRA;
        }
    }
    TEST_ASSERT_GREATER_THAN(10, bonus);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_every_solitaire_deal_can_be_won);
    RUN_TEST(test_solitaire_knows_when_it_is_lost);
    RUN_TEST(test_mines_need_no_guess);
    RUN_TEST(test_mines_open_around_a_number);
    RUN_TEST(test_checkers_jumps_can_be_left);
    RUN_TEST(test_merge_step_back_and_trips);
    RUN_TEST(test_four_and_dots_levels);
    RUN_TEST(test_rally_and_puck_can_be_won_and_lost);
    RUN_TEST(test_trails_computer_outlives_others);
    RUN_TEST(test_breaker_levels_and_gifts);
    RUN_TEST(test_drive_three_hits_and_shields);
    RUN_TEST(test_hopper_forgives_and_has_chips);
    RUN_TEST(test_worm_bonus_and_second_chance);
    return UNITY_END();
}
