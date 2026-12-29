#include "reversi.h"

#include <algorithm>

namespace core {
namespace {
// Corners are worth most, because nobody can take them back; the squares beside them give a corner away
constexpr signed char WORTH[4][4] = {{100, -20, 10, 5}, {-20, -45, -2, -2}, {10, -2, 2, 1}, {5, -2, 1, 1}};
int worth(int sq) { const int c = sq % 8, r = sq / 8; return WORTH[r < 4 ? r : 7 - r][c < 4 ? c : 7 - c]; }
}  // namespace

void Reversi::clear(int first)
{
    std::fill_n(grid_, N * N, 0);
    grid_[27] = grid_[36] = 2;
    grid_[28] = grid_[35] = 1;
    turn_ = first;
    over_ = false;
}

int Reversi::count(int side) const { return static_cast<int>(std::count(grid_, grid_ + N * N, side + 1)); }

uint64_t Reversi::turns(int sq) const
{
    if (over_ || sq < 0 || sq >= N * N || grid_[sq]) return 0;
    uint64_t all = 0;
    const int me = turn_ + 1;
    for (int dr = -1; dr <= 1; ++dr)
        for (int dc = -1; dc <= 1; ++dc) {
            if (!dr && !dc) continue;
            uint64_t line = 0;
            int c = sq % N + dc, r = sq / N + dr;
            for (; c >= 0 && c < N && r >= 0 && r < N && grid_[r * N + c] == 3 - me; c += dc, r += dr) line |= 1ull << (r * N + c);
            if (c >= 0 && c < N && r >= 0 && r < N && grid_[r * N + c] == me) all |= line;
        }
    return all;
}

bool Reversi::canMove() const
{
    for (int sq = 0; sq < N * N; ++sq) if (turns(sq)) return true;
    return false;
}

bool Reversi::play(int sq)
{
    const uint64_t t = turns(sq);
    if (!t) return false;
    grid_[sq] = turn_ + 1;
    for (int i = 0; i < N * N; ++i) if (t >> i & 1) grid_[i] = turn_ + 1;
    turn_ = 1 - turn_;
    if (canMove()) return true;
    turn_ = 1 - turn_;
    if (!canMove()) over_ = true;
    return true;
}

int Reversi::value(int side) const
{
    if (over_) return (count(side) - count(1 - side)) * 1000;
    int v = 0;
    for (int sq = 0; sq < N * N; ++sq) if (grid_[sq]) v += grid_[sq] == side + 1 ? worth(sq) : -worth(sq);
    int moves = 0;
    for (int sq = 0; sq < N * N; ++sq) moves += turns(sq) != 0;
    return v + (turn_ == side ? moves : -moves) * 4;
}

// The best that whoever's turn it is can get
int Reversi::search(int depth, int low, int high) const
{
    if (!depth || over_) return value(turn_);
    int best = -1000000;
    for (int sq = 0; sq < N * N && best < high; ++sq) {
        Reversi next = *this;
        if (!next.play(sq)) continue;
        const int from = std::max(low, best);
        best = std::max(best, next.turn_ == turn_ ? next.search(depth - 1, from, high) : -next.search(depth - 1, -high, -from));
    }
    return best;
}

int Reversi::think(int depth) const
{
    int best = -1000000, move = -1;
    for (int sq = 0; sq < N * N; ++sq) {
        Reversi next = *this;
        if (!next.play(sq)) continue;
        const int v = next.turn_ == turn_ ? next.search(depth - 1, best, 1000000) : -next.search(depth - 1, -1000000, -best);
        if (move < 0 || v > best) { best = v; move = sq; }
    }
    return move;
}
}  // namespace core
