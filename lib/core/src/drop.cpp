#include "drop.h"

#include <algorithm>

namespace core {
namespace {
constexpr Drop::Piece ALL[Drop::KINDS] = {
    {0, 3, {{-1, 0}, {0, 0}, {1, 0}}},                      // short bar
    {1, 3, {{0, -1}, {0, 0}, {1, 0}}},                      // corner
    {2, 4, {{0, 0}, {1, 0}, {0, 1}, {1, 1}}},               // block
    {3, 4, {{-1, 0}, {0, 0}, {1, 0}, {0, 1}}},              // tooth
    {4, 4, {{-1, 0}, {0, 0}, {1, 0}, {1, 1}}},              // hooks
    {5, 4, {{-1, 0}, {0, 0}, {1, 0}, {-1, 1}}},
    {6, 4, {{-1, 0}, {0, 0}, {0, 1}, {1, 1}}},              // steps
    {7, 4, {{1, 0}, {0, 0}, {0, 1}, {-1, 1}}},
    {8, 5, {{-1, 0}, {0, 0}, {1, 0}, {-1, 1}, {1, 1}}},     // bridge
    {9, 5, {{0, -1}, {-1, 0}, {0, 0}, {1, 0}, {0, 1}}}};    // plus
constexpr int WEIGHT[Drop::KINDS] = {15, 15, 12, 11, 10, 10, 8, 8, 7, 4};  // of 100
}  // namespace

Drop::Piece Drop::pick()
{
    int n = rng_.below(100), k = 0;
    while (n >= WEIGHT[k]) n -= WEIGHT[k++];
    return ALL[k];
}

void Drop::reset(uint32_t seed)
{
    rng_ = Rng(seed);
    for (auto& row : grid_) std::fill_n(row, COLS, 0);
    score_ = rows_ = 0;
    over_ = false;
    next_ = pick();
    enter();
}

bool Drop::fits(const Piece& p, int x, int y) const
{
    for (int i = 0; i < p.count; ++i) {
        const int c = x + p.cell[i].x, r = y + p.cell[i].y;
        if (c < 0 || c >= COLS || r >= ROWS || (r >= 0 && grid_[r][c])) return false;
    }
    return true;
}

void Drop::enter()
{
    now_ = next_;
    next_ = pick();
    x_ = COLS / 2;
    y_ = 0;
    fall_ = rest_ = 0;
    shifts_ = 0;
    if (!fits(now_, x_, y_)) over_ = true;
}

bool Drop::move(int dx)
{
    if (over_ || !fits(now_, x_ + dx, y_)) return false;
    x_ += dx;
    if (shifts_ < 10) { ++shifts_; rest_ = 0; }
    return true;
}

bool Drop::rotate()
{
    if (over_) return false;
    Piece p = now_;
    for (int i = 0; i < p.count; ++i) p.cell[i] = {static_cast<signed char>(-now_.cell[i].y), now_.cell[i].x};
    static constexpr Cell TRY[] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}};
    for (const Cell t : TRY)
        if (fits(p, x_ + t.x, y_ + t.y)) { now_ = p; x_ += t.x; y_ += t.y; if (shifts_ < 10) { ++shifts_; rest_ = 0; } return true; }
    return false;
}

int Drop::shadow() const
{
    int y = y_;
    while (fits(now_, x_, y + 1)) ++y;
    return y;
}

Drop::Events Drop::land()
{
    Events e;
    e.landed = true;
    for (int i = 0; i < now_.count; ++i) {
        const int r = y_ + now_.cell[i].y;
        if (r < 0) { over_ = true; continue; }
        grid_[r][x_ + now_.cell[i].x] = now_.kind + 1;
    }
    for (int r = ROWS - 1, to = r; r >= 0; --r) {
        if (std::all_of(grid_[r], grid_[r] + COLS, [](int v) { return v != 0; })) { ++e.cleared; continue; }
        if (to != r) std::copy_n(grid_[r], COLS, grid_[to]);
        --to;
    }
    for (int r = 0; r < e.cleared; ++r) std::fill_n(grid_[r], COLS, 0);
    score_ += now_.count + e.cleared * e.cleared * 50 * level();
    rows_ += e.cleared;
    if (!over_) enter();
    return e;
}

Drop::Events Drop::slam()
{
    if (over_) return {};
    y_ = shadow();
    return land();
}

Drop::Events Drop::step(float dt, bool hurry)
{
    if (over_) return {};
    const float wait = hurry ? .04f : std::max(.09f, .72f - (level() - 1) * .07f);
    if (!fits(now_, x_, y_ + 1)) {  // it lies on something: a moment to push it into place
        fall_ = 0;
        return (rest_ += dt) >= (hurry ? .12f : .45f) ? land() : Events{};
    }
    for (fall_ += dt; fall_ >= wait && fits(now_, x_, y_ + 1); fall_ -= wait) { ++y_; rest_ = 0; }
    return {};
}
}  // namespace core
