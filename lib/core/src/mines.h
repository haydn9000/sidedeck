#pragma once
#include "rng.h"

// Minefield: open every safe square. The first one is always safe, and so is everything around it. No board needs a guess, unless none was found in time.
namespace core {
class Mines {
public:
    static constexpr int COLS = 12, ROWS = 8, MINES = 14;
    enum class State { Ready, Running, Won, Lost };

    explicit Mines(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed);
    bool open(int c, int r);  // false if nothing happened
    bool around(int c, int r);  // on a number with all its flags: open the rest around it
    bool flag(int c, int r);
    State state() const { return state_; }
    bool mine(int c, int r) const { return mine_[r][c]; }
    bool shown(int c, int r) const { return shown_[r][c]; }
    bool flagged(int c, int r) const { return flag_[r][c]; }
    int near(int c, int r) const;
    int left() const { return MINES - flags_; }

private:
    struct Blank {};
    explicit Mines(Blank) {}
    static bool in(int c, int r) { return c >= 0 && r >= 0 && c < COLS && r < ROWS; }
    void spread(int c, int r);
    bool logical(int c, int r) const;  // can it be cleared from here without a guess?
    Rng rng_;
    bool mine_[ROWS][COLS] = {}, shown_[ROWS][COLS] = {}, flag_[ROWS][COLS] = {};
    int flags_ = 0, opened_ = 0;
    State state_ = State::Ready;
};
}  // namespace core
