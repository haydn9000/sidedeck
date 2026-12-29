#pragma once
#include <cstdint>

// Reversi: enclose the other side's chips to turn them over. Who has most in the end wins.
namespace core {
class Reversi {
public:
    static constexpr int N = 8;
    explicit Reversi(int first = 0) { clear(first); }
    void clear(int first);
    int at(int c, int r) const { return grid_[r * N + c]; }  // 0 = empty, else side + 1
    int turn() const { return turn_; }
    bool over() const { return over_; }
    int count(int side) const;
    int winner() const { return !over_ || count(0) == count(1) ? -1 : count(0) > count(1) ? 0 : 1; }
    uint64_t turns(int square) const;  // the chips that a move here turns over; 0 = not possible
    bool play(int square);             // the turn stays when the other side can't move
    int think(int depth) const;        // a good square for whoever's turn it is

private:
    bool canMove() const;
    int value(int side) const;
    int search(int depth, int low, int high) const;
    signed char grid_[N * N] = {};
    int turn_ = 0;
    bool over_ = false;
};
}  // namespace core
