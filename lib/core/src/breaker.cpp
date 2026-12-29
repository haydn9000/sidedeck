#include "breaker.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace core {
void Breaker::reset(uint32_t seed)
{
    rng_ = Rng(seed);
    score_ = 0;
    lives_ = 3;
    level_ = 1;
    paddle_ = W / 2;
    fill();
    hold();
}

void Breaker::fill()
{
    // Each level has its own wall: x is a block, . is a hole
    static constexpr const char* WALL[][ROWS] = {
        {"xxxxxxxxxx", "xxxxxxxxxx", "xxxxxxxxxx", "xxxxxxxxxx", "xxxxxxxxxx"},
        {"....xx....", "...xxxx...", "..xxxxxx..", ".xxxxxxxx.", "xxxxxxxxxx"},
        {"x.x.x.x.x.", ".x.x.x.x.x", "x.x.x.x.x.", ".x.x.x.x.x", "x.x.x.x.x."},
        {"xxxx..xxxx", "xxxx..xxxx", "..........", "xxxx..xxxx", "xxxx..xxxx"},
        {"xxxxxxxxxx", "x........x", "x..xxxx..x", "x........x", "xxxxxxxxxx"},
        {"xx......xx", "xxxx..xxxx", "..xxxxxx..", "xxxx..xxxx", "xx......xx"},
        {"xx.xx.xx.x", "xx.xx.xx.x", "xx.xx.xx.x", "xx.xx.xx.x", "xx.xx.xx.x"}};
    const auto& wall = WALL[(level_ - 1) % static_cast<int>(std::size(WALL))];
    for (int r = 0; r < ROWS; ++r)
        for (int c = 0; c < COLS; ++c) blocks_[r][c] = wall[r][c] == 'x' ? 1 + armoured(r) : 0;
    hits_ = 0;
}

void Breaker::hold()
{
    state_ = State::Ready;
    for (Ball& b : balls_) b.on = false;
    balls_[0] = {true, paddle_, PADDLE_Y - R - 1, 0, 0};
    gift_ = {};
    wide_ = slow_ = 0;
}

// A little faster with every level, and while the ball stays in play
float Breaker::speed() const { return std::min(430.f, 225 + level_ * 20.f + std::min(hits_, 30) * 2.5f) * (slow_ > 0 ? .65f : 1); }

void Breaker::aim(float x)
{
    if (state_ == State::Over) return;
    const float half = width() / 2.f;
    paddle_ = std::clamp(x, half, W - half);
    if (state_ == State::Ready) balls_[0].x = paddle_;
}

void Breaker::launch()
{
    if (state_ != State::Ready) return;
    state_ = State::Running;
    Ball& b = balls_[0];
    b.dx = paddle_ < W / 2 ? .5f : -.5f;
    b.dy = -std::sqrt(1 - b.dx * b.dx);
}

bool Breaker::hitBlock(Ball& a)
{
    for (int r = 0; r < ROWS; ++r)
        for (int c = 0; c < COLS; ++c) {
            if (!blocks_[r][c]) continue;
            const float l = blockX(c) - R, t = blockY(r) - R, rt = blockX(c) + BLOCK_W + R, b = blockY(r) + BLOCK_H + R;
            if (a.x <= l || a.x >= rt || a.y <= t || a.y >= b) continue;
            const float side = std::min(a.x - l, rt - a.x), flat = std::min(a.y - t, b - a.y);
            if (side < flat) a.dx = a.x - l < rt - a.x ? -std::fabs(a.dx) : std::fabs(a.dx);
            else a.dy = a.y - t < b - a.y ? -std::fabs(a.dy) : std::fabs(a.dy);
            ++score_;
            if (--blocks_[r][c] == 0 && ++sinceGift_ >= 4 && gift_.kind < 0 && rng_.unit() < .22f) {
                sinceGift_ = 0;
                const float u = rng_.unit();
                gift_ = {u < .36f ? Wide : u < .7f ? Split : u < .92f || lives_ >= 5 ? Slow : Life, blockX(c) + BLOCK_W / 2.f, blockY(r) + BLOCK_H / 2.f};
            }
            return true;
        }
    return false;
}

Breaker::Events Breaker::step(float dt)
{
    Events e;
    if (state_ != State::Running) return e;
    wide_ = std::max(0.f, wide_ - dt);
    slow_ = std::max(0.f, slow_ - dt);
    aim(paddle_);  // it may have grown at the wall
    if (gift_.kind >= 0) {
        gift_.y += 95 * dt;
        if (gift_.y > PADDLE_Y - 8 && gift_.y < PADDLE_Y + 14 && std::fabs(gift_.x - paddle_) < width() / 2.f + 12) {
            e.gift = gift_.kind;
            gift_.kind = -1;
            if (e.gift == Wide) wide_ = 14;
            else if (e.gift == Slow) slow_ = 9;
            else if (e.gift == Life) ++lives_;
            else {
                const Ball b = balls_[0];
                int turn = 1;
                for (Ball& o : balls_) if (!o.on) {
                    const float a = std::atan2(b.dx, -b.dy) + turn * .45f;
                    o = {true, b.x, b.y, std::clamp(std::sin(a), -.85f, .85f), 0};
                    o.dy = (b.dy < 0 ? -1 : 1) * std::sqrt(1 - o.dx * o.dx);
                    turn = -turn;
                }
            }
        } else if (gift_.y > H + 12) gift_.kind = -1;
    }
    // Short steps, so a ball can't jump through anything
    for (float left = speed() * dt; left > 0 && state_ == State::Running; left -= 3) {
        const float d = std::min(3.f, left);
        for (Ball& b : balls_) {
            if (!b.on) continue;
            b.x += b.dx * d;
            b.y += b.dy * d;
            if (b.x < R) { b.x = R; b.dx = std::fabs(b.dx); e.bounce = true; }
            if (b.x > W - R) { b.x = W - R; b.dx = -std::fabs(b.dx); e.bounce = true; }
            if (b.y < TOP + R) { b.y = TOP + R; b.dy = std::fabs(b.dy); e.bounce = true; }
            const float half = width() / 2.f;
            if (b.dy > 0 && b.y + R >= PADDLE_Y && b.y < PADDLE_Y + 8 && std::fabs(b.x - paddle_) < half + R) {
                b.dx = std::clamp((b.x - paddle_) / half, -1.f, 1.f) * .85f;  // never flat
                b.dy = -std::sqrt(1 - b.dx * b.dx);
                ++hits_;
                e.bounce = true;
            }
            if (hitBlock(b)) {
                e.broke = true;
                if (std::all_of(&blocks_[0][0], &blocks_[0][0] + ROWS * COLS, [](int k) { return k == 0; })) {
                    e.cleared = true;
                    ++level_;
                    fill();
                    hold();
                    return e;
                }
            }
            if (b.y > H + R) b.on = false;
        }
        if (!balls_[0].on) for (Ball& b : balls_) if (b.on) { std::swap(balls_[0], b); break; }
        if (!balls_[0].on) {
            e.lost = true;
            balls_[0].on = true;
            if (--lives_ > 0) hold();
            else state_ = State::Over;
        }
    }
    return e;
}
}  // namespace core
