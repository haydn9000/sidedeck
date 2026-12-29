#include "rally.h"

#include <algorithm>
#include <cmath>

namespace core {
void Rally::reset(uint32_t seed)
{
    rng_ = Rng(seed);
    score_[0] = score_[1] = 0;
    for (int s = 0; s < 2; ++s) paddle_[s] = target_[s] = (TOP + BOTTOM) / 2.f;
    serve(rng_.below(2));
}

void Rally::serve(int toward)
{
    state_ = State::Serving;
    wait_ = 1.2f;
    speed_ = 270;
    x_ = W / 2;
    y_ = (TOP + BOTTOM) / 2.f;
    dy_ = (rng_.unit() - .5f) * .9f;
    dx_ = std::sqrt(1 - dy_ * dy_) * (toward == 0 ? -1 : 1);
}

void Rally::aim(int side, float y) { target_[side] = std::clamp(y, TOP + PADDLE_H / 2.f, BOTTOM - PADDLE_H / 2.f); }

Rally::Events Rally::step(float dt)
{
    Events e;
    if (state_ == State::Over) return e;
    for (int s = 0; s < 2; ++s) paddle_[s] += std::clamp(target_[s] - paddle_[s], -1100 * dt, 1100 * dt);
    if (state_ == State::Serving) {
        if ((wait_ -= dt) <= 0) state_ = State::Running;
        return e;
    }
    for (float left = speed_ * dt; left > 0 && state_ == State::Running; left -= 3) {
        const float d = std::min(3.f, left);
        x_ += dx_ * d;
        y_ += dy_ * d;
        if (y_ < TOP + R) { y_ = TOP + R; dy_ = std::fabs(dy_); e.bounce = true; }
        if (y_ > BOTTOM - R) { y_ = BOTTOM - R; dy_ = -std::fabs(dy_); e.bounce = true; }
        const int s = dx_ < 0 ? 0 : 1;
        const float deep = s == 0 ? EDGE - (x_ - R) : x_ + R - (W - EDGE);
        if (deep >= 0 && deep < 12 && std::fabs(y_ - paddle_[s]) < PADDLE_H / 2.f + R) {
            dy_ = std::clamp((y_ - paddle_[s]) / (PADDLE_H / 2.f), -1.f, 1.f) * .75f;
            dx_ = std::sqrt(1 - dy_ * dy_) * (s == 0 ? 1 : -1);
            speed_ = std::min(620.f, speed_ * 1.06f);
            e.hit = true;
        }
        if (x_ < -R || x_ > W + R) {
            e.point = true;
            if (++score_[1 - s] >= WIN) state_ = State::Over;
            else serve(s);
        }
    }
    return e;
}
}  // namespace core
