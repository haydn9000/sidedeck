#include "drive.h"

#include <algorithm>
#include <cmath>

namespace core {
void Drive::reset(uint32_t seed)
{
    rng_ = Rng(seed);
    for (Thing& t : things_) t = {};
    x_ = want_ = distance_ = 0;
    side_ = safe_ = since_ = 0;
    speed_ = 30;
    row_ = 40;
    bonus_ = cells_ = combo_ = 0;
    shields_ = SHIELDS;
    free_ = 1;
    over_ = false;
}

void Drive::put(float x, int kind)
{
    for (Thing& t : things_) if (t.kind < 0) { t = {x, FAR, kind, false}; return; }
}

Drive::Events Drive::step(float dt)
{
    Events e;
    if (over_) return e;
    speed_ = std::min(78.f, speed_ + dt * (speed_ < 45 ? 1.6f : .6f));
    safe_ = std::max(0.f, safe_ - dt);
    if ((since_ += dt) > 5) combo_ = 0;
    distance_ += speed_ * dt;
    // It turns its nose first, then goes there, and straightens before it arrives
    const float toSide = std::clamp((want_ - x_) * 7, -SIDEWAYS, SIDEWAYS);
    side_ += std::clamp(toSide - side_, -16 * dt, 16 * dt);
    x_ = std::clamp(x_ + side_ * dt, -.92f, .92f);
    const float traffic = speed_ * .38f, toward = speed_ - traffic;  // they drive the same way, slower
    // Rows of one or two cars. The free lane is never more than one lane from the last one, so there is always a way
    if ((row_ -= toward * dt) <= 0) {
        row_ = 34 + speed_ * .45f + rng_.unit() * 16;
        free_ = std::clamp(free_ + rng_.below(3) - 1, 0, 2);
        const int skip = rng_.unit() < .45f ? -1 : (free_ + 1 + rng_.below(2)) % 3;  // sometimes a second free lane
        for (int lane = 0; lane < 3; ++lane) if (lane != free_ && lane != skip) put((lane - 1) * LANE, rng_.below(3));
        if (rng_.unit() < .35f) put((free_ - 1) * LANE, 3);
    }
    for (Thing& t : things_) {
        if (t.kind < 0) continue;
        t.z -= (t.kind == 3 ? speed_ : toward) * dt;
        const float gap = std::fabs(t.x - x_);
        if (std::fabs(t.z) < (t.kind == 3 ? 4 : LENGTH) && gap < (t.kind == 3 ? .34f : CAR * 1.7f)) {
            if (t.kind == 3) {
                t.kind = -1;
                bonus_ += 50;
                e.cell = true;
                if (++cells_ >= CELLS) { cells_ = 0; if (shields_ < SHIELDS) { ++shields_; e.shield = true; } }
                continue;
            }
            if (safe_ > 0) continue;
            e.crash = true;
            combo_ = 0;
            if (--shields_ <= 0) { over_ = true; return e; }
            t.kind = -1;  // it is knocked off the road
            speed_ = std::max(28.f, speed_ * .6f);
            safe_ = 1.8f;
            continue;
        }
        if (!t.passed && t.z < -LENGTH) { t.passed = true; if (t.kind != 3 && gap < CAR * 1.7f + .2f) { combo_ = std::min(5, combo_ + 1); since_ = 0; bonus_ += 20 * combo_; e.close = true; } }
        if (t.z < -14) t.kind = -1;
    }
    return e;
}
}  // namespace core
