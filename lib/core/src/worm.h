#pragma once
#include <algorithm>
#include <deque>

#include "rng.h"

// Data Worm: eat, grow, don't hit a wall or yourself. Every fifth bite brings a bonus that doesn't wait.
namespace core {
class Worm {
public:
    static constexpr int EXTRA = 5;  // points
    static constexpr int COLS = 24, ROWS = 14;
    enum class Dir { Up, Right, Down, Left };
    enum class State { Ready, Running, Over };
    struct Cell { int x, y; bool operator==(const Cell& o) const { return x == o.x && y == o.y; } };

    explicit Worm(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed);
    void turn(Dir d);     // also starts the game. Turning straight back is ignored
    bool step(float dt);  // true when something was eaten
    State state() const { return state_; }
    int score() const { return score_; }
    float along() const;  // 0..1: how much of the time between two steps has passed
    Cell food() const { return food_; }
    float bonus() const { return bonus_; }  // seconds it is still there, or 0
    Cell extra() const { return extra_; }
    const std::deque<Cell>& body() const { return body_; }  // head first

private:
    float every() const { return 1 / std::min(12.f, 6 + score_ * .15f); }
    bool on(Cell c) const;
    void feed();
    bool put(Cell& c);  // on a free place
    bool deadly(Cell c) const;
    Cell next(Dir d) const;
    Rng rng_;
    std::deque<Cell> body_;
    std::deque<Dir> turns_;  // quick turns wait here, one per step
    Dir dir_ = Dir::Right;
    State state_ = State::Ready;
    Cell food_{}, extra_{};
    int score_ = 0, bites_ = 0;
    float wait_ = 0, bonus_ = 0;
    float held_ = 0;  // how long it has been waiting in front of a wall, for a turn that comes just too late
};
}  // namespace core
