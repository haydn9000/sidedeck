#include "patience.h"

#include <algorithm>
#include <cstring>

#include "rng.h"

namespace core {
namespace {
using K = Klondike;
constexpr int BRANCHES = 8;  // new positions per position, about
uint64_t stir(uint64_t h) { h ^= h >> 31; h *= 0x9E3779B97F4A7C15ull; return h ^ h >> 29; }
bool fits(int c, int on) { return K::red(c) != K::red(on) && K::rank(c) + 1 == K::rank(on); }
}  // namespace

// Which column is where makes no difference
uint64_t Patience::hashOf(const Table& t)
{
    uint64_t sum = stir(t.talon + 0x51ED);
    for (int i = 0; i < 7; ++i) {
        uint64_t h = t.down[i] + 1;
        for (int k = t.down[i]; k < t.count[i]; ++k) h = stir(h * 53 + t.card[i][k] + 1);
        if (t.count[i]) sum += stir(h + t.card[i][0] * 1000003ull);
    }
    sum = stir(sum + (t.home[0] | t.home[1] << 8 | t.home[2] << 16 | static_cast<uint64_t>(t.home[3]) << 24));
    return sum ? sum : 1;
}

int Patience::promise(const Table& t)
{
    int v = 0;
    for (const int h : t.home) v += h * 5;
    for (const int d : t.down) v -= d * 9;
    return v - 2 * __builtin_popcountll(t.talon);
}

void Patience::add(Table& t)
{
    for (int i = 0; i < 7; ++i) if (t.count[i] && t.down[i] == t.count[i]) --t.down[i];  // turn the next card over
    const uint64_t h = hashOf(t);
    size_t at = h & (seen_.size() - 1);
    for (; seen_[at]; at = (at + 1) & (seen_.size() - 1)) if (seen_[at] == h) return;
    if (all_.size() >= most_) { full_ = true; return; }
    seen_[at] = h;
    all_.push_back(t);
    open_.push_back({promise(t), static_cast<int>(all_.size()) - 1});
    std::push_heap(open_.begin(), open_.end());
}

Patience::Answer Patience::look(const Klondike& game, int steps)
{
    plan_.clear();
    if (game.won()) return Answer::Yes;
    full_ = false;
    most_ = static_cast<size_t>(steps) * BRANCHES;
    size_t slots = 1024;
    while (slots < most_ * 2) slots *= 2;
    seen_.assign(slots, 0);
    all_.clear(); all_.reserve(most_);
    open_.clear(); open_.reserve(most_);

    Table t = tableOf(game);
    add(t);

    for (int n = 0; !open_.empty(); ++n) {
        if (n >= steps) return Answer::Unsure;
        std::pop_heap(open_.begin(), open_.end());
        const int at = open_.back().at;
        open_.pop_back();
        const Table now = all_[at];
        // Nothing hidden and nothing in the talon: the rest goes home by itself
        if (!now.talon && std::all_of(now.down, now.down + 7, [](int d) { return d == 0; })) {
            for (int i = at; i >= 0; i = all_[i].parent) plan_.push_back(all_[i]);
            std::reverse(plan_.begin(), plan_.end());
            return Answer::Yes;
        }
        auto made = [&](int from, int index, int to, int card) { Table next = now; next.parent = at; next.from = from; next.index = index; next.to = to; next.what = card; return next; };
        auto onto = [&](int c, int u) { return now.count[u] ? fits(c, now.card[u][now.count[u] - 1]) : K::rank(c) == 12; };
        for (int f = 0; f < 7; ++f) {
            if (!now.count[f]) continue;
            const int top = now.count[f] - 1, c = now.card[f][top];
            if (now.home[K::suit(c)] == K::rank(c)) {
                Table next = made(K::TABLE + f, top, K::HOME, c);
                --next.count[f];
                ++next.home[K::suit(c)];
                add(next);
            }
            for (int i = now.down[f]; i < now.count[f]; ++i)
                for (int u = 0; u < 7; ++u) {
                    if (u == f || !onto(now.card[f][i], u) || (i == 0 && !now.count[u])) continue;
                    Table next = made(K::TABLE + f, i, K::TABLE + u, now.card[f][i]);
                    for (int k = i; k < now.count[f]; ++k) next.card[u][next.count[u]++] = now.card[f][k];
                    next.count[f] = i;
                    add(next);
                }
        }
        for (int c = 0; c < 52; ++c) {
            if (!(now.talon >> c & 1)) continue;
            if (now.home[K::suit(c)] == K::rank(c)) {
                Table next = made(K::WASTE, 0, K::HOME, c);
                next.talon &= ~(1ull << c);
                ++next.home[K::suit(c)];
                add(next);
            }
            for (int u = 0; u < 7; ++u) {
                if (!onto(c, u)) continue;
                Table next = made(K::WASTE, 0, K::TABLE + u, c);
                next.talon &= ~(1ull << c);
                next.card[u][next.count[u]++] = c;
                add(next);
                if (!now.count[u]) break;  // one empty column is as good as another
            }
        }
        for (int s = 0; s < 4; ++s) {  // sometimes a card has to come back
            if (now.home[s] < 2) continue;
            const int c = s * 13 + now.home[s] - 1;
            for (int u = 0; u < 7; ++u) {
                if (!now.count[u] || !onto(c, u)) continue;
                Table next = made(K::HOME, 0, K::TABLE + u, c);
                --next.home[s];
                next.card[u][next.count[u]++] = c;
                add(next);
            }
        }
    }
    return full_ ? Answer::Unsure : Answer::No;
}

Patience::Answer Patience::hint(const Klondike& game, int steps, Step& step)
{
    step = {};
    const Table now = tableOf(game);
    size_t i = 0;
    while (i < plan_.size() && !same(plan_[i], now)) ++i;
    if (i == plan_.size()) {
        const Answer a = look(game, steps);
        std::vector<Table>().swap(all_);
        std::vector<Open>().swap(open_);
        std::vector<uint64_t>().swap(seen_);
        if (a != Answer::Yes) return a;
        i = 0;
    }
    if (i + 1 < plan_.size()) step = stepOf(game, plan_[i + 1]);
    return Answer::Yes;
}

bool Patience::same(const Table& a, const Table& b)
{
    if (a.talon != b.talon || std::memcmp(a.home, b.home, sizeof a.home) || std::memcmp(a.count, b.count, sizeof a.count) || std::memcmp(a.down, b.down, sizeof a.down)) return false;
    for (int i = 0; i < 7; ++i) if (std::memcmp(a.card[i], b.card[i], a.count[i])) return false;
    return true;
}

Patience::Table Patience::tableOf(const Klondike& game)
{
    Table t{};
    t.parent = -1;
    for (int h = K::HOME; h < K::TABLE; ++h) if (const auto& p = game.pile(h); p.count) t.home[K::suit(p.card[0])] = p.count;
    for (int i = 0; i < 7; ++i) {
        const auto& p = game.pile(K::TABLE + i);
        t.count[i] = p.count;
        t.down[i] = p.down;
        std::copy_n(p.card, p.count, t.card[i]);
    }
    for (const int s : {K::STOCK, K::WASTE}) for (int i = 0; i < game.pile(s).count; ++i) t.talon |= 1ull << game.pile(s).card[i];
    return t;
}

Patience::Step Patience::stepOf(const Klondike& game, const Table& t) const
{
    const int c = t.what, suit = K::suit(c);
    int home = K::HOME;
    for (int h = K::TABLE - 1; h >= K::HOME; --h) { const auto& p = game.pile(h); if (p.count ? K::suit(p.card[0]) == suit : K::rank(c) == 0) home = h; }
    if (t.from == K::HOME) return {home, game.pile(home).count - 1, t.to};
    const int to = t.to == K::HOME ? home : t.to;
    if (t.from != K::WASTE) return {t.from, t.index, to};
    const auto& w = game.pile(K::WASTE);
    if (w.count && w.card[w.count - 1] == c) return {K::WASTE, w.count - 1, to};
    return {K::STOCK, 0, K::WASTE};
}

bool Patience::deal(Klondike& game, uint32_t seed)
{
    Patience p;
    Rng rng(seed);
    for (int i = 0;; ++i) {
        const Klondike trial(seed);
        const bool good = p.look(trial, 200) == Answer::Yes;
        if (good || i == 24) { game.redeal(trial); return good; }
        seed = static_cast<uint32_t>(rng.unit() * 65536) << 16 | static_cast<uint32_t>(rng.unit() * 65536);
    }
}
}  // namespace core
