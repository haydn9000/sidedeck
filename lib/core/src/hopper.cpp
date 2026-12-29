#include "hopper.h"

#include <algorithm>

namespace core {
namespace { constexpr float JUMP = 430, BOOST = 370, GRAVITY = 1150; }

void Hopper::reset(uint32_t seed)
{
    rng_ = seed ? seed : 1;
    state_ = State::Ready;
    dist_ = v_ = 0;
    y_ = 230;
    air_ = boosted_ = false;
    way_.clear();
    chips_ = 0;
    early_ = ledge_ = 9;
    roofs_.assign(1, {0, 230, 620});
    grow();
}

float Hopper::rnd()
{
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return (rng_ & 0xFFFF) / 65536.f;
}

float Hopper::speed() const { return std::min(360.f, 190 + dist_ / 60); }

void Hopper::grow()
{
    while (roofs_.back().x < dist_ + 1200) {
        const Roof last = roofs_.back();
        const float end = last.x + last.w;
        const float y = std::clamp(last.y + (rnd() - .5f) * 70, 170.f, 270.f);
        // Always jumpable: at most 70% of what one jump covers at the slowest speed here.
        const float reach = std::min(360.f, 190 + end / 60) * (2 * JUMP / GRAVITY);
        const float gap = std::min(50 + rnd() * 90 + end / 200, reach * .7f);
        roofs_.push_back({end + gap, y, 150 + rnd() * 150 + end / 60});
        // Three or four chips: along the jump, or in a row on the roof
        const float kind = rnd();
        if (kind < .5f) for (int i = 0; i < 4; ++i) { const float u = (i + .5f) / 4; way_.push_back({end + gap * u, last.y + (y - last.y) * u - 40 - 150 * u * (1 - u), false}); }
        else if (kind < .8f) for (int i = 0; i < 3; ++i) way_.push_back({end + gap + 50 + i * 26, y - 22, false});
    }
    while (roofs_.size() > 2 && roofs_[1].x < dist_ - 60) roofs_.pop_front();
    while (!way_.empty() && way_.front().x < dist_ - 30) way_.pop_front();
}

const Hopper::Roof* Hopper::under() const
{
    const float x = dist_ + PLAYER_X;
    for (const Roof& r : roofs_)
        if (x + 8 > r.x && x - 8 < r.x + r.w) return &r;
    return nullptr;
}

void Hopper::tap()
{
    if (state_ == State::Ready) state_ = State::Running;
    else if (state_ != State::Running) return;
    else if (!air_) { air_ = true; v_ = -JUMP; }
    else if (ledge_ < .1f) { ledge_ = 9; v_ = -JUMP; }  // a little late is still a jump
    else if (!boosted_) { boosted_ = true; v_ = -BOOST; }
    else early_ = 0;
}

void Hopper::step(float dt)
{
    if (state_ != State::Running) return;
    dist_ += speed() * dt;
    grow();
    early_ += dt;
    ledge_ += dt;
    for (Chip& c : way_) if (!c.taken && c.x - dist_ - PLAYER_X < 16 && c.x - dist_ - PLAYER_X > -16 && c.y < y_ + 6 && c.y > y_ - 52) { c.taken = true; ++chips_; }
    const Roof* roof = under();
    if (!air_ && (!roof || roof->y > y_ + 1)) { air_ = true; v_ = 0; ledge_ = 0; }  // ran off the edge
    if (air_) {
        const float before = y_;
        v_ += GRAVITY * dt;
        y_ += v_ * dt;
        if (roof && v_ > 0 && before <= roof->y + 10 && y_ >= roof->y) { y_ = roof->y; v_ = 0; air_ = boosted_ = false; if (early_ < .12f) { early_ = 9; tap(); } }
    }
    if (y_ > 370) state_ = State::Over;
}
}  // namespace core
