#pragma once
#include "rng.h"

// Echo: six pads play a row that gets one longer each time. Play it back.
namespace core {
class Echo {
public:
    static constexpr int PADS = 6, MOST = 99;
    enum class State { Showing, Listening, Pause, Over };

    explicit Echo(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed)
    {
        rng_ = Rng(seed);
        length_ = 0;
        grow();
    }
    int step(float dt)  // the pad that starts to light up now, or -1
    {
        t_ += dt;
        if (state_ == State::Pause && t_ > .8f) grow();
        if (state_ != State::Showing) return -1;
        const int n = static_cast<int>((t_ - .6f) / beat());
        if (t_ < .6f || n == shown_) return -1;
        shown_ = n;
        if (n >= length_) { state_ = State::Listening; at_ = 0; return -1; }
        return row_[n];
    }
    bool press(int pad)  // false if it was the wrong one
    {
        if (state_ != State::Listening) return true;
        if (row_[at_] != pad) { state_ = State::Over; return false; }
        if (++at_ == length_) { state_ = length_ == MOST ? State::Over : State::Pause; t_ = 0; }
        return true;
    }
    int lit() const  // while it shows
    {
        const float u = t_ - .6f;
        const int n = static_cast<int>(u / beat());
        return state_ == State::Showing && u >= 0 && n < length_ && u - n * beat() < beat() * .7f ? row_[n] : -1;
    }
    State state() const { return state_; }
    int score() const { return state_ == State::Pause ? length_ : length_ - 1; }
    int length() const { return length_; }
    int done() const { return at_; }

private:
    float beat() const { return length_ < 6 ? .55f : length_ < 12 ? .42f : .32f; }
    void grow()
    {
        row_[length_++] = rng_.below(PADS);
        state_ = State::Showing;
        t_ = 0;
        shown_ = -1;
        at_ = 0;
    }
    Rng rng_;
    State state_ = State::Showing;
    int row_[MOST + 1] = {}, length_ = 0, at_ = 0, shown_ = -1;
    float t_ = 0;
};
}  // namespace core
