#include "klondike.h"

#include <algorithm>
#include <utility>

#include "rng.h"

namespace core {
void Klondike::keep()
{
    if (past_.size() >= 200) past_.erase(past_.begin());
    State s;
    std::copy(now_, now_ + PILES, s.p);
    past_.push_back(s);
}

void Klondike::deal(uint32_t seed)
{
    if (now_[TABLE].count || now_[HOME].count) keep();
    Rng rng(seed);
    uint8_t deck[52];
    for (int i = 0; i < 52; ++i) deck[i] = i;
    for (int i = 51; i > 0; --i) std::swap(deck[i], deck[rng.below(i + 1)]);
    for (Pile& p : now_) p = {};
    int n = 0;
    for (int t = 0; t < 7; ++t) {
        Pile& p = now_[TABLE + t];
        p.count = t + 1;
        p.down = t;
        for (int i = 0; i <= t; ++i) p.card[i] = deck[n++];
    }
    Pile& s = now_[STOCK];
    s.count = s.down = 52 - n;
    std::copy(deck + n, deck + 52, s.card);
}

void Klondike::redeal(const Klondike& other)
{
    if (now_[TABLE].count || now_[HOME].count) keep();
    std::copy(other.now_, other.now_ + PILES, now_);
}

void Klondike::draw()
{
    Pile &s = now_[STOCK], &w = now_[WASTE];
    if (!s.count && !w.count) return;
    keep();
    if (s.count) w.card[w.count++] = s.card[--s.count];
    else while (w.count) s.card[s.count++] = w.card[--w.count];
    s.down = s.count;
}

bool Klondike::can(int from, int i, int to) const
{
    if (from == to || from < WASTE || to < HOME || from >= PILES || to >= PILES) return false;
    const Pile &f = now_[from], &t = now_[to];
    if (i < f.down || i >= f.count || (from < TABLE && i != f.count - 1)) return false;
    const int c = f.card[i];
    if (to < TABLE) {
        if (i != f.count - 1) return false;
        return t.count ? suit(c) == suit(t.card[0]) && rank(c) == t.count : rank(c) == 0;
    }
    if (!t.count) return rank(c) == 12;
    const int on = t.card[t.count - 1];
    return red(c) != red(on) && rank(c) + 1 == rank(on);
}

bool Klondike::move(int from, int i, int to)
{
    if (!can(from, i, to)) return false;
    keep();
    Pile &f = now_[from], &t = now_[to];
    for (int k = i; k < f.count; ++k) t.card[t.count++] = f.card[k];
    f.count = i;
    if (f.count && f.down == f.count) --f.down;  // turn the next card over
    return true;
}

bool Klondike::send(int from, int i)
{
    for (int to = HOME; to < PILES; ++to) {
        if (from < TABLE && to < TABLE && from >= HOME) continue;             // not from home to home
        if (from >= TABLE && i == 0 && to >= TABLE && !now_[to].count) continue;  // a king that already has its own column
        if (move(from, i, to)) return true;
    }
    return false;
}

bool Klondike::collect()
{
    if (now_[STOCK].count || now_[WASTE].count) return false;
    for (int t = TABLE; t < PILES; ++t) if (now_[t].down) return false;
    for (int t = TABLE; t < PILES; ++t)
        for (int h = HOME; h < TABLE; ++h)
            if (now_[t].count && move(t, now_[t].count - 1, h)) return true;
    return false;
}

bool Klondike::undo()
{
    if (past_.empty()) return false;
    std::copy(past_.back().p, past_.back().p + PILES, now_);
    past_.pop_back();
    return true;
}

bool Klondike::won() const { return now_[HOME].count + now_[HOME + 1].count + now_[HOME + 2].count + now_[HOME + 3].count == 52; }
}  // namespace core
