#pragma once
#include "rng.h"

// Data Drop: blocks of three, four and five cells fall into a shaft that is nine wide. A full row goes away.
namespace core {
class Drop {
public:
    static constexpr int COLS = 9, ROWS = 17, KINDS = 10;
    struct Cell { signed char x, y; };
    struct Piece { int kind = 0, count = 0; Cell cell[5] = {}; };  // cells around the turning point
    struct Events { bool landed = false; int cleared = 0; };

    explicit Drop(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed);
    bool move(int dx);
    bool rotate();              // clockwise; it may shift a little to fit
    Events slam();              // straight to the bottom
    Events step(float dt, bool hurry = false);
    bool over() const { return over_; }
    int at(int c, int r) const { return grid_[r][c]; }  // 0 = empty, else kind + 1
    const Piece& piece() const { return now_; }
    const Piece& next() const { return next_; }
    int x() const { return x_; }
    int y() const { return y_; }
    int shadow() const;         // the y where it would land
    int score() const { return score_; }
    int rows() const { return rows_; }
    int level() const { return 1 + rows_ / 8; }

private:
    bool fits(const Piece& p, int x, int y) const;
    Piece pick();
    void enter();
    Events land();
    Rng rng_;
    Piece now_, next_;
    int grid_[ROWS][COLS] = {}, x_ = 0, y_ = 0, score_ = 0, rows_ = 0;
    float fall_ = 0, rest_ = 0;  // rest: how long it has been lying on something
    int shifts_ = 0;             // moves that gave it more time
    bool over_ = false;
};
}  // namespace core
