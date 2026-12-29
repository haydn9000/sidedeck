#include "raid.h"

#include <algorithm>
#include <cmath>

namespace core {
void Raid::reset(uint32_t seed)
{
    rng_ = Rng(seed);
    for (Foe& f : foes_) f = {};
    for (Shot& s : shots_) s = {};
    for (Shot& s : bolts_) s = {};
    gift_ = {};
    x_ = wx_ = W / 2;
    y_ = wy_ = H - 70;
    reload_ = safe_ = 0;
    wait_ = 1;
    score_ = wave_ = left_ = blown_ = 0;
    lives_ = 3;
    power_ = 1;
}

void Raid::aim(float x, float y)
{
    wx_ = std::clamp(x, 16.f, W - 16.f);
    wy_ = std::clamp(y, H * .35f, H - 20.f);
}

bool Raid::shoot(Shot* list, int n, float x, float y, float dx, float dy)
{
    for (int i = 0; i < n; ++i) if (!list[i].on) { list[i] = {true, x, y, dx, dy}; return true; }
    return false;
}

// One more of this wave comes in; after the last one, a pause
void Raid::send()
{
    if (left_ == 0) {
        ++wave_;
        kind_ = wave_ % 5 == 0 ? static_cast<int>(Tank) : wave_ == 1 ? static_cast<int>(Scout) : rng_.below(std::min(3, wave_));
        left_ = kind_ == Tank ? 1 + wave_ / 10 : std::min(9, 4 + wave_ / 2);
        lane_ = rng_.below(5);
    }
    for (Foe& f : foes_) {
        if (f.kind >= 0) continue;
        const float x = kind_ == Weaver ? W / 2 : kind_ == Tank ? 80 + rng_.below(160) : 40 + (lane_ * 60) % 260;
        lane_ += kind_ == Scout ? 2 : 1;
        f = {kind_, kind_ == Tank ? 14 + wave_ : kind_ == Gunner ? 3 : 1 + wave_ / 8, x, -30, x, 0, 0};
        break;
    }
    wait_ = --left_ ? kind_ == Tank ? 2.5f : .42f : 2.2f;
}

Raid::Events Raid::step(float dt)
{
    Events e;
    if (over()) return e;
    const float dx = wx_ - x_, dy = wy_ - y_, d = std::hypot(dx, dy), k = d > 620 * dt ? 620 * dt / d : 1;
    x_ += dx * k;
    y_ += dy * k;
    safe_ = std::max(0.f, safe_ - dt);
    if ((wait_ -= dt) <= 0) { const int was = wave_; send(); e.wave = wave_ != was; }
    if ((reload_ -= dt) <= 0) {
        reload_ = .17f;
        if (power_ != 2) e.fired |= shoot(shots_, SHOTS, x_, y_ - 18, 0, -520);
        if (power_ > 1) for (const int s : {-1, 1}) e.fired |= shoot(shots_, SHOTS, x_ + s * 9, y_ - 12, power_ > 2 ? s * 70.f : 0, -520);
    }
    auto move = [&](Shot& s) { if (!s.on) return; s.x += s.dx * dt; s.y += s.dy * dt; s.on = s.x > -20 && s.x < W + 20 && s.y > -20 && s.y < H + 20; };
    for (Shot& s : shots_) move(s);
    for (Shot& s : bolts_) move(s);
    move(gift_);
    auto hurt = [&] {
        if (safe_ > 0) return;
        --lives_;
        power_ = std::max(1, power_ - 1);
        safe_ = 1.6f;
        e.hit = true;
    };
    const float fast = std::min(1.8f, 1 + wave_ * .04f);
    for (Foe& f : foes_) {
        if (f.kind < 0) continue;
        const float before = f.t;
        f.t += dt;
        f.hurt = std::max(0.f, f.hurt - dt);
        f.y += dt * fast * (f.kind == Scout ? 150 : f.kind == Weaver ? 95 : f.kind == Gunner ? (f.y < 110 ? 90 : 22) : f.y < 90 ? 60 : 6);
        if (f.kind == Weaver) f.x = f.x0 + std::sin(f.t * 2.1f) * 118;
        if (f.kind == Tank) f.x = std::clamp(f.x0 + std::sin(f.t * .9f) * 90, 30.f, W - 30.f);
        const float every = f.kind == Gunner ? 1.7f : f.kind == Tank ? .8f : 0;
        if (every > 0 && static_cast<int>(before / every) != static_cast<int>(f.t / every) && f.y < y_ - 40) {
            const float ax = x_ - f.x, ay = y_ - f.y, len = std::hypot(ax, ay), v = 150 * fast;
            shoot(bolts_, BOLTS, f.x, f.y + 10, ax / len * v, ay / len * v);
            if (f.kind == Tank) for (const int s : {-1, 1}) shoot(bolts_, BOLTS, f.x + s * 16, f.y + 10, s * 60.f, v);
        }
        const float r = size(f.kind);
        for (Shot& s : shots_) {
            if (!s.on || std::fabs(s.x - f.x) > r || std::fabs(s.y - f.y) > r + 4) continue;
            s.on = false;
            f.hurt = .08f;
            if (--f.life > 0) continue;
            score_ += f.kind == Tank ? 200 : f.kind == Gunner ? 40 : 20;
            ++e.blown;
            e.x = f.x;
            e.y = f.y;
            if ((++blown_ % 14 == 0 || f.kind == Tank) && !gift_.on) gift_ = {true, f.x, f.y, 0, 90};
            f.kind = -1;
            break;
        }
        if (f.kind < 0) continue;
        if (std::hypot(f.x - x_, f.y - y_) < r + 9) { hurt(); if (f.kind != Tank) f.kind = -1; }
        else if (f.y > H + 30) f.kind = -1;
    }
    for (Shot& s : bolts_) if (s.on && std::hypot(s.x - x_, s.y - y_) < 12) { s.on = false; hurt(); }
    if (gift_.on && std::hypot(gift_.x - x_, gift_.y - y_) < 30) {
        gift_.on = false;
        e.gift = true;
        if (power_ < 3) ++power_;
        else if (lives_ < 5) ++lives_;
        score_ += 50;
    }
    return e;
}
}  // namespace core
