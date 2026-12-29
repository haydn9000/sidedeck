#pragma once
#include "rng.h"

// Ice Breaker: bounce the ball off the paddle and break every block. Some let go of something useful. Units are screen pixels.
namespace core {
class Breaker {
public:
    static constexpr int COLS = 10, ROWS = 5, W = 480, H = 320, TOP = 34, BALLS = 3;
    static constexpr int BLOCK_W = 46, BLOCK_H = 16, PADDLE_W = 84, PADDLE_Y = 292;
    static constexpr float R = 5;
    enum class State { Ready, Running, Over };
    enum Gift { Wide, Split, Slow, Life, GIFTS };
    struct Events { bool bounce = false, broke = false, lost = false, cleared = false; int gift = -1; };  // gift: caught
    struct Ball { bool on = false; float x = 0, y = 0, dx = 0, dy = 0; };  // dx, dy: direction, length 1
    struct Falling { int kind = -1; float x = 0, y = 0; };

    explicit Breaker(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed = 1);
    void aim(float x);  // where the finger is
    void launch();
    Events step(float dt);
    State state() const { return state_; }
    int score() const { return score_; }
    int lives() const { return lives_; }
    int level() const { return level_; }
    int block(int c, int r) const { return blocks_[r][c]; }  // hits left
    bool armoured(int r) const { return r < level_ - 1 && r < 3; }
    static int blockX(int c) { return 6 + c * 47; }
    static int blockY(int r) { return TOP + 18 + r * 20; }
    const Ball& ball(int i) const { return balls_[i]; }
    float x() const { return balls_[0].x; }  // of the first ball, which is always there
    float y() const { return balls_[0].y; }
    float paddle() const { return paddle_; }
    int width() const { return wide_ > 0 ? PADDLE_W * 3 / 2 : PADDLE_W; }
    float wide() const { return wide_; }  // seconds left
    float slow() const { return slow_; }
    const Falling& gift() const { return gift_; }

private:
    void fill();
    void hold();
    bool hitBlock(Ball& b);
    float speed() const;
    Rng rng_;
    int blocks_[ROWS][COLS] = {};
    State state_ = State::Ready;
    int score_ = 0, lives_ = 3, level_ = 1, hits_ = 0, sinceGift_ = 0;
    float paddle_ = W / 2, wide_ = 0, slow_ = 0;
    Ball balls_[BALLS];
    Falling gift_;
};
}  // namespace core
