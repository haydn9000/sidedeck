#include "fourline.h"

namespace core {
bool FourLine::mark(int c, int r, int dc, int dr)
{
    const int who = grid_[r][c];
    auto same = [&](int x, int y) { return x >= 0 && y >= 0 && x < COLS && y < ROWS && grid_[y][x] == who; };
    while (same(c - dc, r - dr)) { c -= dc; r -= dr; }
    int n = 0;
    while (same(c + n * dc, r + n * dr)) ++n;
    if (n < 4) return false;
    for (int i = 0; i < n; ++i) line_[r + i * dr][c + i * dc] = true;
    return true;
}

int FourLine::drop(int col)
{
    if (over() || col < 0 || col >= COLS || grid_[0][col]) return -1;
    int r = ROWS - 1;
    while (grid_[r][col]) --r;
    grid_[r][col] = turn_ + 1;
    ++moves_;
    const bool won = static_cast<int>(mark(col, r, 1, 0)) + mark(col, r, 0, 1) + mark(col, r, 1, 1) + mark(col, r, 1, -1) > 0;
    if (won) winner_ = turn_;
    else turn_ = 1 - turn_;
    return r;
}
}  // namespace core
