#pragma once
#include <cstdint>

// Light Trails: two riders leave walls behind them. Hit one and the other player gets the point. First to 3.
namespace core {
class Trails {
public:
    static constexpr int COLS = 60, ROWS = 35, WIN = 3;
    enum class State { Ready, Running, Crashed, Over };
    struct Cell { int x, y; };

    Trails() { reset(); }
    void reset();
    void turn(int side, int way);  // way: -1 is the rider's left, 1 the rider's right
    bool step(float dt);           // true at the moment of a crash
    State state() const { return state_; }
    int score(int side) const { return score_[side]; }
    int winner() const { return score_[0] > score_[1] ? 0 : 1; }
    int way(int side) const { return dir_[side]; }  // up, right, down, left
    int lost() const { return lost_; }  // bit per side, for the last crash
    float wait() const { return wait_; }
    int at(int x, int y) const { return grid_[y][x]; }  // 0 = empty, else side + 1
    Cell head(int side) const { return head_[side]; }

private:
    void start();
    uint8_t grid_[ROWS][COLS] = {};
    State state_ = State::Ready;
    Cell head_[2] = {};
    int dir_[2] = {}, next_[2] = {}, score_[2] = {}, lost_ = 0;  // directions: up, right, down, left
    float wait_ = 0, move_ = 0, time_ = 0;
};
}  // namespace core
