#include "scape.h"

#include <cmath>

namespace core {
const char* Scape::name(int k)
{
    static const char* NAME[] = {"Quiet", "Neon rain", "Waves", "Roof wind", "Fire", "Reactor hum", "Hush"};
    return k >= 0 && k < COUNT ? NAME[k] : "";
}

float Scape::recorded()
{
    constexpr int FADE = RATE / 2 * 3 / 2;  // a second and a half
    const int kind = now_ - Rain;
    Stretch* n = &part_[newest_];
    if (!n->at || n->done >= n->length - FADE) {  // the next one comes in while this one goes
        const uint8_t* start = file_ + RECORDED * 4;
        for (int i = 0; i < kind; ++i) start += u32(file_ + i * 4) * 256;
        const int blocks = u32(file_ + kind * 4), most = blocks * 2 / 3, take = most * (.6f + .4f * chance());
        newest_ ^= 1;
        n = &part_[newest_];
        *n = {start + static_cast<int>(chance() * (blocks - take)) * 256, 0, 0, take * BLOCK, {}};
    }
    float v = 0;
    for (Stretch& p : part_) {
        if (!p.at) continue;
        if (!p.in) p.wave = {static_cast<int16_t>(p.at[0] | p.at[1] << 8), std::min<int>(p.at[2], 88)};
        const int c = p.at[4 + p.in / 2];
        const float x = p.wave.next(p.in & 1 ? c >> 4 : c & 15) / 32768.f;
        const float near = std::min(1.f, std::min(p.done + 1, p.length - p.done) / static_cast<float>(FADE));
        v += x * sqrtf(near);  // equal power
        if (++p.in == BLOCK) { p.in = 0; p.at += 256; }
        if (++p.done >= p.length) p.at = nullptr;
    }
    return v;
}

void Scape::mix(float* out, int n)
{
    constexpr float dt = 1.f / RATE;
    if (chance() < n * dt * .35f) target_ = chance();  // how open the reactor sounds
    open_ += (target_ - open_) * std::min(1.f, n * dt * .8f);
    if (now_ == Quiet) now_ = next_;
    const bool stay = now_ == next_ && now_ != Quiet, nature = now_ >= Rain && now_ < Rain + RECORDED;
    for (int i = 0; i + 1 < n; i += 2) {
        gain_ = stay ? std::min(1.f, gain_ + dt * 1.4f) : std::max(0.f, gain_ - dt * 3);
        if (gain_ <= 0) {
            now_ = next_;
            for (auto& s : side_) s = {};
            for (auto& p : part_) p = {};
            last_ = 0;
            return;
        }
        if (nature) {
            if (!file_) continue;
            const float v = recorded(), g = gain_ * .95f, half = std::clamp((last_ + v) / 2, -1.f, 1.f) * g, full = std::clamp(v, -1.f, 1.f) * g;
            out[i * 2] += half; out[i * 2 + 1] += half;
            out[i * 2 + 2] += full; out[i * 2 + 3] += full;
            last_ = v;
            continue;
        }
        for (int k = 0; k < 4; ++k) {
            const int s = k & 1;
            Side& z = side_[s];
            const float w = noise();
            float v;
            if (now_ == Reactor) {  // two hums that beat against each other, breathing
                z.c += (s ? 110.3f : 110) * dt; z.c -= floorf(z.c);
                z.d += (s ? 164.7f : 165.2f) * dt; z.d -= floorf(z.d);
                z.a += ((z.c + z.d - 1) - z.a) * (.025f + .05f * open_); z.b += (w - z.b) * .02f;
                v = z.a * .5f + z.b * .5f;
            } else {  // Hush: even, and soft at the top
                z.a += (w - z.a) * .1f; z.b += (z.a - z.b) * .4f;
                v = z.b * .95f;
            }
            out[i * 2 + k] += std::clamp(v, -.95f, .95f) * gain_;
        }
    }
}
}  // namespace core
