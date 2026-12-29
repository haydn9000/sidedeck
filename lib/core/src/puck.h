#pragma once
#include "rng.h"

// Puck Storm: air hockey. A goal at each end, first to 7. Side 0 is left, 1 is right. Units are screen pixels.
namespace core {
class Puck {
public:
    static constexpr int W = 480, TOP = 34, BOTTOM = 320, WIN = 7, GOAL = 110;  // GOAL: how wide
    static constexpr float R = 13, MALLET = 25, MIDDLE = (TOP + BOTTOM) / 2.f;
    enum class State { Waiting, Running, Over };
    struct Events { bool wall = false, hit = false; int goal = -1; };  // goal: who scored
    struct Spot { float x, y; };

    explicit Puck(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed);
    void aim(int side, float x, float y);  // where the finger is; the mallet stays on its own half
    Events step(float dt);
    State state() const { return state_; }
    int score(int side) const { return score_[side]; }
    int winner() const { return score_[0] > score_[1] ? 0 : 1; }
    Spot puck() const { return p_; }
    Spot mallet(int side) const { return m_[side]; }

private:
    void face(int side);
    Rng rng_;
    State state_ = State::Waiting;
    int score_[2] = {};
    Spot p_{}, v_{}, m_[2] = {}, want_[2] = {};
    Spot rest_{};  // where it was when still_ began
    float still_ = 0;
};
}  // namespace core
