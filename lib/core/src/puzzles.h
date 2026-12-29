#pragma once
#include <cstdint>

#include "rng.h"

// Four puzzles that are made fresh each time, and can always be solved by thinking.
namespace core {

// Sudoku: every row, column and block of nine holds 1 to 9.
class Sudoku {
public:
    static constexpr int N = 9, CELLS = 81;
    enum class Level { Easy, Medium, Hard };
    void make(uint32_t seed, Level level);  // has exactly one solution
    int at(int i) const { return value_[i]; }  // 0 = empty
    bool given(int i) const { return given_[i]; }
    bool note(int i, int digit) const { return notes_[i] >> digit & 1; }
    bool put(int i, int digit);   // the same digit again takes it away
    bool mark(int i, int digit);  // a small note in an empty cell
    void erase(int i) { if (!given_[i]) value_[i] = notes_[i] = 0; }
    bool clash(int i) const;      // the same digit is in its row, column or block
    int hint(int i);              // fills in the right digit; picks an empty cell if this one is right already. Returns the cell, or -1
    int missing() const;
    bool solved() const;
    static int count(const uint8_t (&grid)[CELLS], int most);  // how many solutions, up to `most`

private:
    uint8_t value_[CELLS] = {}, answer_[CELLS] = {};
    uint16_t notes_[CELLS] = {};
    bool given_[CELLS] = {};
};

// Pixel Code: the numbers tell how many cells in a row are lit, in order. A creature appears.
class Pixels {
public:
    static constexpr int N = 8;
    enum Mark : uint8_t { Empty, Lit, Cross };
    struct Clue { uint8_t run[4], count; };
    void make(uint32_t seed);
    Mark at(int c, int r) const { return mark_[r][c]; }
    void set(int c, int r, Mark m) { if (!solved()) mark_[r][c] = m; }
    Clue row(int r) const { return clue(rows_[r]); }
    Clue column(int c) const { return clue(columns_[c]); }
    bool rowDone(int r) const;
    bool columnDone(int c) const;
    bool solved() const;
    static Clue clue(uint8_t line);  // bit 0 comes first
    static bool logical(const uint8_t (&rows)[N], const uint8_t (&columns)[N]);  // can be solved line by line, without guessing

private:
    uint8_t rows_[N] = {}, columns_[N] = {};
    Mark mark_[N][N] = {};
};

// Power Grid: turn the pieces until the current reaches every one of them.
class Circuit {
public:
    static constexpr int COLS = 8, ROWS = 5, CELLS = COLS * ROWS;
    enum Side : uint8_t { Up = 1, Right = 2, Down = 4, Left = 8 };
    void make(uint32_t seed);
    void turn(int i) { if (!solved()) { wire_[i] = quarter(wire_[i]); ++turns_; flow(); } }
    int wire(int i) const { return wire_[i]; }     // which sides it reaches
    bool live(int i) const { return live_[i]; }
    int source() const { return source_; }
    int turns() const { return turns_; }
    int lit() const;
    bool solved() const { return lit() == CELLS; }
    static uint8_t quarter(uint8_t w) { return (w << 1 | w >> 3) & 15; }

private:
    void flow();
    uint8_t wire_[CELLS] = {};
    bool live_[CELLS] = {};
    int source_ = 0, turns_ = 0;
};

// Blackout: a touch changes a lamp and its neighbours. Turn all of them off.
class Blackout {
public:
    static constexpr int N = 5;
    void make(uint32_t seed, int level);
    void touch(int i) { if (dark()) return; press(i); ++moves_; }
    bool lit(int i) const { return lamps_ >> i & 1; }
    bool dark() const { return !lamps_; }
    int moves() const { return moves_; }
    int level() const { return level_; }

private:
    void press(int i);
    uint32_t lamps_ = 0;
    int moves_ = 0, level_ = 1;
};
}  // namespace core
