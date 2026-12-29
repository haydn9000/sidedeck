#pragma once

// Four in a Row: take turns dropping chips, first to line up four.
namespace core {
class FourLine {
public:
    static constexpr int COLS = 7, ROWS = 6;

    void clear(int first)
    {
        *this = FourLine();
        turn_ = first;
    }
    int drop(int col);  // the row it landed on (0 = top), or -1 if that isn't possible
    int turn() const { return turn_; }
    int winner() const { return winner_; }  // side, or -1
    bool over() const { return winner_ >= 0 || moves_ == COLS * ROWS; }
    int at(int c, int r) const { return grid_[r][c]; }  // 0 = empty, else side + 1
    bool winning(int c, int r) const { return line_[r][c]; }

private:
    bool mark(int c, int r, int dc, int dr);
    int grid_[ROWS][COLS] = {};
    bool line_[ROWS][COLS] = {};
    int turn_ = 0, winner_ = -1, moves_ = 0;
};
}  // namespace core
