#include <checkers.h>
#include <dots.h>
#include <klondike.h>
#include <merge.h>
#include <mines.h>
#include <calc.h>
#include <tip.h>
#include <unity.h>

#include <set>

using namespace core;

void setUp() {}
void tearDown() {}

static int sq(int c, int r) { return r * 8 + c; }

static void test_checkers_opening_and_forced_jump()
{
    Checkers g;
    TEST_ASSERT_EQUAL(7, g.moves().count);
    TEST_ASSERT_FALSE(g.play(sq(2, 1), sq(1, 2)));  // backwards
    TEST_ASSERT_TRUE(g.play(sq(2, 3), sq(3, 4)));
    TEST_ASSERT_TRUE(g.play(sq(5, 6), sq(4, 5)));
    const auto m = g.moves();  // side 0 has to jump, with either piece that can
    for (int i = 0; i < m.count; ++i) TEST_ASSERT_EQUAL(2, m.at[i].to % 8 - m.at[i].from % 8);
    TEST_ASSERT_GREATER_THAN(0, m.count);
    TEST_ASSERT_TRUE(g.play(m.at[0].from, m.at[0].to));
    TEST_ASSERT_EQUAL(0, g.at(sq(4, 5)));
}

static void test_checkers_games_end_and_thinking_wins()
{
    Rng rng(7);
    int wins = 0, kings = 0;
    for (int n = 0; n < 12; ++n) {
        Checkers g(n % 2);
        int moves = 0;
        for (; !g.over() && moves < 2000; ++moves) {
            const auto all = g.moves();
            const auto m = g.turn() == 1 ? g.think(4) : all.at[rng.below(all.count)];
            TEST_ASSERT_TRUE(g.play(m.from, m.to));
            for (int i = 0; i < 64; ++i) kings += g.at(i) > 2;
        }
        TEST_ASSERT_LESS_THAN(2000, moves);
        wins += g.winner() == 1;
    }
    TEST_ASSERT_GREATER_THAN(10, wins);
    TEST_ASSERT_GREATER_THAN(0, kings);
}

static void test_dots_closing_a_box_goes_again()
{
    Dots d;
    d.clear(0);
    TEST_ASSERT_EQUAL(0, d.play(true, 0, 0));
    TEST_ASSERT_EQUAL(-1, d.play(true, 0, 0));
    TEST_ASSERT_EQUAL(1, d.turn());
    d.play(true, 1, 0);
    d.play(false, 0, 0);
    TEST_ASSERT_EQUAL(1, d.turn());
    TEST_ASSERT_EQUAL(1, d.play(false, 0, 1));
    TEST_ASSERT_EQUAL(1, d.turn());
    TEST_ASSERT_EQUAL(1, d.score(1));
    TEST_ASSERT_EQUAL(-1, d.play(true, 0, 5));
    TEST_ASSERT_EQUAL(-1, d.play(false, 5, 0));
    for (int i = 0; i < 2; ++i) for (int r = 0; r <= 5; ++r) for (int c = 0; c <= 5; ++c) d.play(i, r, c);
    TEST_ASSERT_TRUE(d.over());
}

static void test_mines_first_is_safe_and_game_can_be_won_or_lost()
{
    for (uint32_t seed = 1; seed < 60; ++seed) {
        Mines g(seed);
        g.open(seed % 12, seed % 8);
        TEST_ASSERT_TRUE(g.state() != Mines::State::Lost);
        TEST_ASSERT_EQUAL(0, g.near(seed % 12, seed % 8));
        int mines = 0;
        for (int r = 0; r < 8; ++r) for (int c = 0; c < 12; ++c) mines += g.mine(c, r);
        TEST_ASSERT_EQUAL(Mines::MINES, mines);
        if (seed % 2) {
            for (int r = 0; r < 8; ++r) for (int c = 0; c < 12; ++c) if (!g.mine(c, r)) g.open(c, r);
            TEST_ASSERT_TRUE(g.state() == Mines::State::Won);
        } else {
            for (int r = 0; r < 8; ++r) for (int c = 0; c < 12; ++c) if (g.mine(c, r) && g.state() == Mines::State::Running) {
                g.flag(c, r);
                TEST_ASSERT_FALSE(g.open(c, r));  // a flag protects
                g.flag(c, r);
                g.open(c, r);
            }
            TEST_ASSERT_TRUE(g.state() == Mines::State::Lost);
        }
        TEST_ASSERT_FALSE(g.open(0, 0));
    }
}

static void test_merge_keeps_the_sum_and_ends()
{
    Merge g(3);
    Rng rng(5);
    auto sum = [&] { int s = 0; for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) s += g.at(c, r); return s; };
    int moves = 0;
    for (; !g.over() && moves < 20000; ++moves) {
        const int before = sum();
        const bool moved = g.slide(static_cast<Merge::Way>(rng.below(4)));
        const int more = sum() - before;
        TEST_ASSERT_TRUE(moved ? more == 2 || more == 4 : more == 0);
    }
    TEST_ASSERT_LESS_THAN(20000, moves);
    TEST_ASSERT_GREATER_THAN(0, g.score());
}

static void check52(const Klondike& k)
{
    std::set<int> seen;
    for (int p = 0; p < Klondike::PILES; ++p) {
        TEST_ASSERT_TRUE(k.pile(p).count <= 24 && k.pile(p).down <= k.pile(p).count);
        for (int i = 0; i < k.pile(p).count; ++i) seen.insert(k.pile(p).card[i]);
    }
    TEST_ASSERT_EQUAL(52, seen.size());
}

static void test_klondike_never_loses_a_card_and_can_be_won()
{
    int won = 0;
    for (uint32_t seed = 1; seed <= 150; ++seed) {
        Klondike k(seed);
        check52(k);
        for (int i = 0, idle = 0; i < 1500 && !k.won() && idle < 60; ++i) {
            if (k.collect()) continue;
            bool moved = false;
            for (int p = Klondike::TABLE; p < Klondike::PILES && !moved; ++p) {
                const auto& q = k.pile(p);
                if (!q.count) continue;
                for (int h = 2; h < 6 && !moved; ++h) moved = k.move(p, q.count - 1, h);
                if (!moved && q.down) moved = k.send(p, q.down);  // only moves that uncover something
            }
            if (!moved && k.pile(1).count) moved = k.send(1, k.pile(1).count - 1);
            if (moved) idle = 0;
            else { k.draw(); ++idle; }
            check52(k);
        }
        won += k.won();
    }
    TEST_ASSERT_GREATER_THAN(5, won);
}

static void test_klondike_undo()
{
    Klondike k(4);
    const int first = k.pile(12).card[6];
    k.draw();
    k.draw();
    k.deal(99);
    while (k.undo()) {}
    TEST_ASSERT_EQUAL(24, k.pile(0).count);
    TEST_ASSERT_EQUAL(0, k.pile(1).count);
    TEST_ASSERT_EQUAL(first, k.pile(12).card[6]);
    TEST_ASSERT_FALSE(k.move(12, 2, 11));  // face down
    TEST_ASSERT_FALSE(k.move(0, 23, 12));  // straight from the stock
}

static void test_tip()
{
    Tip t = splitBill(8640, 20, 3, false);
    TEST_ASSERT_EQUAL(1728, t.tip);
    TEST_ASSERT_EQUAL(10368, t.total);
    TEST_ASSERT_EQUAL(3456, t.each);
    t = splitBill(1000, 0, 3, false);
    TEST_ASSERT_EQUAL(334, t.each);
    t = splitBill(8640, 20, 3, true);
    TEST_ASSERT_EQUAL(3500, t.each);
    TEST_ASSERT_EQUAL(10500, t.total);
    TEST_ASSERT_EQUAL(1860, t.tip);
    t = splitBill(0, 20, 0, true);
    TEST_ASSERT_EQUAL(0, t.each);
}

static std::string calc(const char* keys)
{
    Calc c;
    for (; *keys; ++keys) c.key(*keys);
    return c.shown();
}

static void test_calculator()
{
    struct { const char *keys, *want; } T[] = {
        {"", "0"}, {"007", "7"}, {"1.2.3", "1.23"}, {".5+.25=", "0.75"}, {"2+3*4=", "14"}, {"10-4-3=", "3"}, {"20/4/5=", "1"}, {"2*3+4*5=", "26"},
        {"0.1+0.2=", "0.3"}, {"80+10%=", "88"}, {"80-25%=", "60"}, {"200*10%=", "20"}, {"50%", "0.5"}, {"5+*3=", "15"}, {"5+=", "5"}, {"5=", "5"},
        {"1/3=*3=", "1"}, {"12<", "1"}, {"12<<<", "0"}, {"5~+8=", "3"}, {"2+3=7", "7"}, {"2+3=+1=", "6"}, {"9C", "0"}, {"-5=", "-5"}, {"0~", "0"},
        {"1/0=", "Can't do that"}, {"1/0=5", "5"}, {"1/0==", "Can't do that"}, {"2+3=<4", "4"}, {"1234567890123", "123456789012"}, {"9+", "9"}, {"%=<~", "0"}};
    for (const auto& t : T) TEST_ASSERT_EQUAL_STRING_MESSAGE(t.want, calc(t.keys).c_str(), t.keys);
    Calc c;
    for (const char* k = "2+3*4="; *k; ++k) c.key(*k);
    TEST_ASSERT_EQUAL_STRING("2 + 3 \xC3\x97 4 =", c.line().c_str());
}

static void test_any_keys_are_safe()
{
    const char KEYS[] = "0123456789.+-*/%=C<~";
    unsigned r = 1;
    Calc c;
    for (int i = 0; i < 200000; ++i) {
        r = r * 1103515245 + 12345;
        c.key(KEYS[(r >> 16) % (sizeof KEYS - 1)]);
        TEST_ASSERT_TRUE(!c.shown().empty() && c.shown().size() < 24);
    }
}

static void test_percent_off()
{
    TEST_ASSERT_EQUAL(1499, percentOf(4995, 30));  // 14.985
    TEST_ASSERT_EQUAL(0, percentOf(4995, 0));
    TEST_ASSERT_EQUAL(4995, percentOf(4995, 100));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_checkers_opening_and_forced_jump);
    RUN_TEST(test_checkers_games_end_and_thinking_wins);
    RUN_TEST(test_dots_closing_a_box_goes_again);
    RUN_TEST(test_mines_first_is_safe_and_game_can_be_won_or_lost);
    RUN_TEST(test_merge_keeps_the_sum_and_ends);
    RUN_TEST(test_klondike_never_loses_a_card_and_can_be_won);
    RUN_TEST(test_klondike_undo);
    RUN_TEST(test_tip);
    RUN_TEST(test_percent_off);
    RUN_TEST(test_calculator);
    RUN_TEST(test_any_keys_are_safe);
    return UNITY_END();
}
