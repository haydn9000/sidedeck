#include "checkers.h"

#include <algorithm>
#include <cstdlib>

namespace core {
void Checkers::clear(int first)
{
    for (int i = 0; i < N * N; ++i) {
        const int c = i % N, dark = (i / N + c) % 2;
        grid_[i] = !dark ? 0 : c < 3 ? 1 : c > 4 ? 2 : 0;
    }
    turn_ = first;
    winner_ = chain_ = -1;
    quiet_ = 0;
}

Checkers::Moves Checkers::moves() const
{
    Moves jumps, steps;
    for (int i = 0; i < N * N; ++i) {
        const int p = grid_[i];
        if (!p || side(p) != turn_ || (chain_ >= 0 && i != chain_)) continue;
        for (const int dc : {-1, 1}) {
            if (p < 3 && dc != (turn_ == 0 ? 1 : -1)) continue;  // men only go forward
            for (const int dr : {-1, 1}) {
                const int c = i % N + dc, r = i / N + dr;
                if (c < 0 || r < 0 || c >= N || r >= N) continue;
                const int next = grid_[r * N + c];
                if (!next) { steps.at[steps.count++] = {i, r * N + c}; continue; }
                const int c2 = c + dc, r2 = r + dr;
                if (side(next) == turn_ || c2 < 0 || r2 < 0 || c2 >= N || r2 >= N || grid_[r2 * N + c2]) continue;
                jumps.at[jumps.count++] = {i, r2 * N + c2};
            }
        }
    }
    if (chain_ >= 0 || (must_ && jumps.count)) return jumps;
    for (int i = 0; i < steps.count; ++i) jumps.at[jumps.count++] = steps.at[i];
    return jumps;
}

void Checkers::step(Move m)
{
    const int p = grid_[m.from], c = m.to % N;
    const bool jump = std::abs(c - m.from % N) == 2, crown = p < 3 && c == (turn_ == 0 ? N - 1 : 0);
    grid_[m.from] = 0;
    grid_[m.to] = crown ? p + 2 : p;
    if (jump) grid_[(m.from + m.to) / 2] = 0;
    quiet_ = jump || p < 3 ? 0 : quiet_ + 1;
    chain_ = -1;
    if (jump && !crown) {  // a new king stops
        chain_ = m.to;
        if (moves().count) return;
        chain_ = -1;
    }
    turn_ = 1 - turn_;
    if (!moves().count) winner_ = 1 - turn_;
}

bool Checkers::stop()
{
    if (must_ || chain_ < 0 || over()) return false;
    chain_ = -1;
    turn_ = 1 - turn_;
    if (!moves().count) winner_ = 1 - turn_;
    return true;
}

bool Checkers::play(int from, int to)
{
    if (over()) return false;
    const Moves all = moves();
    for (int i = 0; i < all.count; ++i)
        if (all.at[i].from == from && all.at[i].to == to) { step(all.at[i]); return true; }
    return false;
}

int Checkers::value() const  // for the side to move
{
    int v = 0;
    for (int i = 0; i < N * N; ++i) {
        const int p = grid_[i];
        if (!p) continue;
        const int s = side(p), c = i % N;
        const int worth = p > 2 ? 170 : 100 + 3 * (s == 0 ? c : N - 1 - c);
        v += s == turn_ ? worth : -worth;
    }
    return v;
}

int Checkers::search(int depth, int low, int high) const
{
    if (winner_ >= 0) return winner_ == turn_ ? 9000 + depth : -9000 - depth;
    if (over()) return 0;
    if (depth <= 0 && chain_ < 0) return value();
    const Moves all = moves();
    for (int i = 0; i < all.count; ++i) {
        Checkers next = *this;
        next.step(all.at[i]);
        const int v = next.turn_ == turn_ ? next.search(depth - 1, low, high) : -next.search(depth - 1, -high, -low);
        low = std::max(low, v);
        if (low >= high) break;
    }
    return low;
}

Checkers::Move Checkers::think(int depth) const
{
    const Moves all = moves();
    Move best = all.at[0];
    int top = -20000;
    for (int i = 0; i < all.count; ++i) {
        Checkers next = *this;
        next.step(all.at[i]);
        const int v = next.turn_ == turn_ ? next.search(depth - 1, top, 20000) : -next.search(depth - 1, -20000, -top);
        if (v > top) { top = v; best = all.at[i]; }
    }
    return best;
}
}  // namespace core
