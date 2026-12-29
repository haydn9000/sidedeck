#include "puck.h"

#include <algorithm>
#include <cmath>

namespace core {
void Puck::reset(uint32_t seed)
{
    rng_ = Rng(seed);
    score_[0] = score_[1] = 0;
    m_[0] = want_[0] = {70, MIDDLE};
    m_[1] = want_[1] = {W - 70, MIDDLE};
    face(rng_.below(2));
}

// The puck lies on this side's half, for them to hit first
void Puck::face(int side)
{
    state_ = State::Waiting;
    p_ = {side == 0 ? W / 2 - 50.f : W / 2 + 50.f, MIDDLE};
    v_ = {0, 0};
    still_ = 0;
}

void Puck::aim(int side, float x, float y)
{
    want_[side] = {side == 0 ? std::clamp(x, MALLET, W / 2 - MALLET) : std::clamp(x, W / 2 + MALLET, W - MALLET), std::clamp(y, TOP + MALLET, BOTTOM - MALLET)};
}

Puck::Events Puck::step(float dt)
{
    Events e;
    if (state_ == State::Over || dt <= 0) return e;
    constexpr int PARTS = 8;  // small steps, so a fast puck never passes through a mallet
    const float h = dt / PARTS;
    for (int part = 0; part < PARTS; ++part) {
        Spot mv[2];
        for (int s = 0; s < 2; ++s) {
            const float dx = want_[s].x - m_[s].x, dy = want_[s].y - m_[s].y, d = std::hypot(dx, dy), most = 1500 * h, k = d > most ? most / d : 1;
            mv[s] = {dx * k / h, dy * k / h};
            m_[s].x += dx * k;
            m_[s].y += dy * k;
        }
        p_.x += v_.x * h;
        p_.y += v_.y * h;
        for (int s = 0; s < 2; ++s) {
            float nx = p_.x - m_[s].x, ny = p_.y - m_[s].y, d = std::hypot(nx, ny);
            if (d >= R + MALLET) continue;
            if (d < .01f) { nx = s == 0 ? 1 : -1; ny = 0; d = 1; }
            nx /= d; ny /= d;
            p_ = {m_[s].x + nx * (R + MALLET), m_[s].y + ny * (R + MALLET)};
            const float into = (v_.x - mv[s].x) * nx + (v_.y - mv[s].y) * ny;
            if (into < 0) { v_.x -= 1.85f * into * nx; v_.y -= 1.85f * into * ny; e.hit = true; state_ = State::Running; }
        }
        const float speed = std::hypot(v_.x, v_.y);
        if (speed > 900) { v_.x *= 900 / speed; v_.y *= 900 / speed; }
        if (p_.y < TOP + R) { p_.y = TOP + R; if (v_.y < 0) { v_.y *= -.92f; e.wall = true; } }
        if (p_.y > BOTTOM - R) { p_.y = BOTTOM - R; if (v_.y > 0) { v_.y *= -.92f; e.wall = true; } }
        const bool open = std::fabs(p_.y - MIDDLE) < GOAL / 2.f - R * .6f;
        if (!open && p_.x < R) { p_.x = R; if (v_.x < 0) { v_.x *= -.92f; e.wall = true; } }
        if (!open && p_.x > W - R) { p_.x = W - R; if (v_.x > 0) { v_.x *= -.92f; e.wall = true; } }
        if (p_.x < -R || p_.x > W + R) {
            e.goal = p_.x < 0 ? 1 : 0;
            if (++score_[e.goal] >= WIN) state_ = State::Over;
            else face(1 - e.goal);
            return e;
        }
    }
    const float slow = std::exp(-.28f * dt);
    v_.x *= slow;
    v_.y *= slow;
    // Out of reach on the middle line, or held in a corner: the other side gets it
    if (state_ != State::Running || std::hypot(p_.x - rest_.x, p_.y - rest_.y) > 14) { rest_ = p_; still_ = 0; }
    else if ((still_ += dt) > 3) face(p_.x < W / 2 ? 1 : 0);
    return e;
}
}  // namespace core
