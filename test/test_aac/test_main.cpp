#include <aac.h>
#include <rng.h>
#include <unity.h>

#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

#include "tone.h"

void setUp() {}
void tearDown() {}

namespace {
struct Player {
    Aac aac;
    std::vector<double> memory = std::vector<double>(Aac::needs() / sizeof(double) + 1);
    std::vector<int16_t> pcm = std::vector<int16_t>(Aac::PCM);
    int hertz = 0;
    Player() { aac.begin(memory.data()); }
    int play(const std::vector<uint8_t>& frame) { return aac.decode(frame.data(), frame.size(), pcm.data(), hertz); }
};

std::vector<std::vector<uint8_t>> frames()
{
    std::vector<std::vector<uint8_t>> all;
    for (size_t i = 0; i < sizeof TONE;) {
        const int n = Aac::frame(TONE + i, sizeof TONE - i);
        TEST_ASSERT_GREATER_THAN(0, n);
        all.emplace_back(TONE + i, TONE + i + n);
        i += n;
    }
    return all;
}
}  // namespace

static void test_plays_a_tone()
{
    auto p = std::make_unique<Player>();
    int crossings = 0, count = 0, i = 0;
    int16_t before = 0, loudest = 0;
    for (const auto& f : frames()) {
        const int got = p->play(f);
        TEST_ASSERT_EQUAL(1024, got);
        TEST_ASSERT_EQUAL(48000, p->hertz);
        if (++i < 4 || i > 14) continue;  // the start and the end fade
        for (int k = 0; k < got; ++k, ++count) {
            const int16_t v = p->pcm[k * 2];
            TEST_ASSERT_EQUAL(v, p->pcm[k * 2 + 1]);  // one channel, on both sides
            crossings += before < 0 && v >= 0;
            before = v;
            loudest = std::max(loudest, v);
        }
    }
    TEST_ASSERT_INT_WITHIN(4, 1000, crossings * 48000 / count);
    TEST_ASSERT_GREATER_THAN(2000, loudest);
}

static void test_refuses_bad_headers()
{
    auto f = frames()[3];
    TEST_ASSERT_EQUAL(0, Aac::frame(f.data(), 6));
    const struct { int at, value; } BAD[] = {{0, 0xFE}, {1, 0xE1}, {2, 0x0C}, {2, 0x7C}, {3, 0xC0}, {6, 3}};
    for (const auto& b : BAD) { auto g = f; g[b.at] = b.value; TEST_ASSERT_EQUAL(0, Aac::frame(g.data(), g.size())); }
    auto p = std::make_unique<Player>();
    f.pop_back();  // shorter than it says
    TEST_ASSERT_EQUAL(0, p->play(f));
}

static void test_survives_damage()
{
    const auto good = frames();
    core::Rng rng(9);
    auto p = std::make_unique<Player>();
    for (int i = 0; i < 20000; ++i) {
        auto f = good[rng.below(good.size())];
        for (int k = rng.below(12); k >= 0; --k) f[7 + rng.below(f.size() - 7)] = rng.below(256);
        const int got = p->play(f);
        TEST_ASSERT_TRUE(got == 0 || got == 1024 || got == 2048);
        if (i % 50 == 0) p->aac.reset();
    }
    p->aac.reset();
    TEST_ASSERT_EQUAL(1024, p->play(good[2]));
    TEST_ASSERT_EQUAL(1024, p->play(good[3]));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_plays_a_tone);
    RUN_TEST(test_refuses_bad_headers);
    RUN_TEST(test_survives_damage);
    return UNITY_END();
}
