#pragma once

// Checkers. Side 0 starts on the left and moves right, side 1 the other way. Jumping is compulsory if must() says so; a new king stops.
namespace core {
class Checkers {
public:
    static constexpr int N = 8;
    struct Move { int from, to; };  // squares: row * 8 + column. A long jump is several moves
    struct Moves { Move at[64]; int count = 0; };

    explicit Checkers(int first = 0) { clear(first); }
    void clear(int first);
    void must(bool jump) { must_ = jump; }  // house rule: may a jump be left?
    bool must() const { return must_; }
    bool stop();  // enough of a long jump; only when that is allowed
    int at(int sq) const { return grid_[sq]; }  // 0 = empty, 1 or 2 = man, 3 or 4 = king
    int turn() const { return turn_; }
    int winner() const { return winner_; }  // -1 = nobody
    bool over() const { return winner_ >= 0 || quiet_ >= 80; }  // 40 moves each with nothing happening: a draw
    int chain() const { return chain_; }  // the piece that has to jump again, or -1
    Moves moves() const;
    bool play(int from, int to);
    Move think(int depth) const;  // a good move for whoever's turn it is; needs a game that isn't over

private:
    static int side(int piece) { return (piece - 1) & 1; }
    void step(Move m);
    int value() const;
    int search(int depth, int low, int high) const;
    signed char grid_[N * N] = {};
    int turn_ = 0, winner_ = -1, chain_ = -1, quiet_ = 0;
    bool must_ = true;
};
}  // namespace core
