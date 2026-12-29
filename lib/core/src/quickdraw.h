#pragma once
#include "rng.h"

// Quick Draw: wait for the light, then be first to touch your half. Too early gives the point away. First to 5.
namespace core {
class QuickDraw {
public:
    static constexpr int WIN = 5;
    enum class State { Wait, Go, Result, Over };

    explicit QuickDraw(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed)
    {
        rng_ = Rng(seed);
        score_[0] = score_[1] = 0;
        wait();
    }
    // New touches since the last call. Returns true when that decided the round.
    bool press(bool left, bool right)
    {
        if ((!left && !right) || (state_ != State::Wait && state_ != State::Go)) return false;
        foul_ = state_ == State::Wait;
        ms_ = foul_ ? 0 : static_cast<int>(time_ * 1000);
        if (left && right) won_ = -1;  // same moment: nobody scores
        else won_ = left != foul_ ? 0 : 1;
        if (won_ >= 0) ++score_[won_];
        state_ = won_ >= 0 && score_[won_] >= WIN ? State::Over : State::Result;
        time_ = 0;
        return true;
    }
    bool step(float dt)  // true when the light comes on
    {
        time_ += dt;
        if (state_ == State::Wait && time_ >= delay_) { state_ = State::Go; time_ = 0; return true; }
        if (state_ == State::Result && time_ > 2.2f) wait();
        return false;
    }
    State state() const { return state_; }
    int score(int side) const { return score_[side]; }
    int won() const { return won_; }  // side that took the round, -1 for a tie
    bool foul() const { return foul_; }
    int ms() const { return ms_; }

private:
    void wait() { state_ = State::Wait; time_ = 0; delay_ = 1.5f + rng_.unit() * 4; }
    Rng rng_;
    State state_ = State::Wait;
    int score_[2] = {}, won_ = -1, ms_ = 0;
    bool foul_ = false;
    float time_ = 0, delay_ = 0;
};
}  // namespace core
