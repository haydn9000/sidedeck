#include "mines.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace core {
void Mines::reset(uint32_t seed)
{
    *this = Mines(Blank{});
    rng_ = Rng(seed);
}

int Mines::near(int c, int r) const
{
    int n = 0;
    for (int y = r - 1; y <= r + 1; ++y)
        for (int x = c - 1; x <= c + 1; ++x) n += in(x, y) && mine_[y][x];
    return n;
}

void Mines::spread(int c, int r)
{
    if (!in(c, r) || shown_[r][c] || flag_[r][c]) return;
    shown_[r][c] = true;
    ++opened_;
    if (near(c, r)) return;
    for (int y = r - 1; y <= r + 1; ++y)
        for (int x = c - 1; x <= c + 1; ++x) spread(x, y);
}

bool Mines::open(int c, int r)
{
    if (!in(c, r) || shown_[r][c] || flag_[r][c] || state_ == State::Won || state_ == State::Lost) return false;
    if (state_ == State::Ready) {
        for (int tries = 0; tries < 60; ++tries) {
            for (auto& row : mine_) std::fill_n(row, COLS, false);
            for (int n = 0; n < MINES;) {
                const int x = rng_.below(COLS), y = rng_.below(ROWS);
                if (mine_[y][x] || (std::abs(x - c) <= 1 && std::abs(y - r) <= 1)) continue;
                mine_[y][x] = true;
                ++n;
            }
            if (logical(c, r)) break;
        }
        state_ = State::Running;
    }
    if (mine_[r][c]) { shown_[r][c] = true; state_ = State::Lost; return true; }
    spread(c, r);
    if (opened_ == COLS * ROWS - MINES) state_ = State::Won;
    return true;
}

// Plays it the way a careful person does: one number, or two next to each other, always tells something
bool Mines::logical(int c, int r) const
{
    Mines g = *this;
    std::memset(g.flag_, 0, sizeof g.flag_);  // flags put down before the first step prove nothing
    g.flags_ = 0;
    g.state_ = State::Running;
    g.spread(c, r);
    struct Clue { uint32_t set[3]; int mines; };  // closed squares around a number, and how many mines are in them
    auto put = [&](const uint32_t (&set)[3], bool mine) {
        bool did = false;
        for (int i = 0; i < COLS * ROWS; ++i) {
            const int x = i % COLS, y = i / COLS;
            if (!(set[i / 32] >> i % 32 & 1) || g.shown_[y][x] || g.flag_[y][x]) continue;
            if (mine) g.flag_[y][x] = true; else g.spread(x, y);
            did = true;
        }
        return did;
    };
    std::vector<Clue> clue(COLS * ROWS);
    for (bool did = true; did && g.opened_ < COLS * ROWS - MINES;) {
        did = false;
        int n = 0;
        for (int y = 0; y < ROWS; ++y) for (int x = 0; x < COLS; ++x) {
            if (!g.shown_[y][x]) continue;
            Clue k{{}, near(x, y)};
            for (int v = y - 1; v <= y + 1; ++v) for (int u = x - 1; u <= x + 1; ++u) {
                if (!in(u, v) || g.shown_[v][u]) continue;
                if (g.flag_[v][u]) --k.mines;
                else { const int i = v * COLS + u; k.set[i / 32] |= 1u << i % 32; }
            }
            if (k.set[0] | k.set[1] | k.set[2]) clue[n++] = k;
        }
        auto size = [](const uint32_t (&s)[3]) { return __builtin_popcount(s[0]) + __builtin_popcount(s[1]) + __builtin_popcount(s[2]); };
        for (int i = 0; i < n && !did; ++i) {
            if (clue[i].mines == 0) did = put(clue[i].set, false);
            else if (clue[i].mines == size(clue[i].set)) did = put(clue[i].set, true);
        }
        for (int i = 0; i < n && !did; ++i) for (int k = 0; k < n && !did; ++k) {
            uint32_t rest[3];  // what only the second one touches
            for (int w = 0; w < 3; ++w) rest[w] = clue[k].set[w] & ~clue[i].set[w];
            const int more = clue[k].mines - clue[i].mines, room = size(rest);
            if (!room) continue;
            if (more == room) did = put(rest, true);  // even if all of the first one's are shared
            else if (more == 0 && room + size(clue[i].set) == size(clue[k].set)) did = put(rest, false);
        }
    }
    return g.opened_ == COLS * ROWS - MINES;
}

bool Mines::around(int c, int r)
{
    if (!in(c, r) || !shown_[r][c] || state_ != State::Running || !near(c, r)) return false;
    int flags = 0;
    for (int y = r - 1; y <= r + 1; ++y) for (int x = c - 1; x <= c + 1; ++x) flags += in(x, y) && flag_[y][x];
    if (flags != near(c, r)) return false;
    bool did = false;
    for (int y = r - 1; y <= r + 1; ++y) for (int x = c - 1; x <= c + 1; ++x) did |= open(x, y);
    return did;
}

bool Mines::flag(int c, int r)
{
    if (!in(c, r) || shown_[r][c] || state_ == State::Won || state_ == State::Lost) return false;
    flag_[r][c] = !flag_[r][c];
    flags_ += flag_[r][c] ? 1 : -1;
    return true;
}
}  // namespace core
