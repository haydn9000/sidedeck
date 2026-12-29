#pragma once
#include "rng.h"

// Neon Rally: two players, a paddle at each end, first to 7. Side 0 is left, 1 is right. Units are screen pixels.
namespace core {
class Rally {
public:
    static constexpr int W = 480, TOP = 34, BOTTOM = 320, PADDLE_H = 74, WIN = 7;
    static constexpr float R = 7, EDGE = 34;  // EDGE: from the screen's end to the paddle's face
    enum class State { Serving, Running, Over };
    struct Events { bool bounce = false, hit = false, point = false; };

    explicit Rally(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed);
    void aim(int side, float y);
    Events step(float dt);
    State state() const { return state_; }
    int score(int side) const { return score_[side]; }
    int winner() const { return score_[0] > score_[1] ? 0 : 1; }
    float paddle(int side) const { return paddle_[side]; }
    int toward() const { return dx_ < 0 ? 0 : 1; }  // the side the ball flies to
    float x() const { return x_; }
    float y() const { return y_; }

private:
    void serve(int toward);
    Rng rng_;
    State state_ = State::Serving;
    int score_[2] = {};
    float paddle_[2] = {}, target_[2] = {};
    float x_ = 0, y_ = 0, dx_ = 0, dy_ = 0, speed_ = 0, wait_ = 0;
};
}  // namespace core
