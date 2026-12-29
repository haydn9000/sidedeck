#include "glow.h"

#include <algorithm>
#include <cmath>

namespace core {
namespace {
constexpr uint32_t MAGENTA = 0xFF1E8C, CYAN = 0x00D8FF, GREEN = 0x20FF60, AMBER = 0xFF8A00, RED = 0xFF1010, VIOLET = 0x8A20FF, WHITE = 0xFFFFFF;

struct Rgb {
    float r = 0, g = 0, b = 0;
    Rgb() = default;
    Rgb(uint32_t c) : r((c >> 16 & 255) / 255.f), g((c >> 8 & 255) / 255.f), b((c & 255) / 255.f) {}
    Rgb operator*(float k) const { Rgb o; o.r = r * k; o.g = g * k; o.b = b * k; return o; }
    Rgb to(Rgb z, float k) const { Rgb o; o.r = r + (z.r - r) * k; o.g = g + (z.g - g) * k; o.b = b + (z.b - b) * k; return o; }
};

float wave(float t, float seconds) { return .5f - .5f * cosf(6.28318f * t / seconds); }

// Around the city's colors: cyan, violet, magenta and back
Rgb city(float turn)
{
    static constexpr uint32_t C[] = {CYAN, VIOLET, MAGENTA, VIOLET};
    const float p = (turn - floorf(turn)) * 4;
    const int i = static_cast<int>(p) % 4;
    return Rgb(C[i]).to(C[(i + 1) % 4], p - static_cast<int>(p));
}

// An old tube: every so often it stutters
float tube(float t)
{
    const int slot = static_cast<int>(t / 7);
    const uint32_t r = (slot + 1) * 2654435761u;
    const float at = 1 + (r >> 24) / 256.f * 4, u = t - slot * 7 - at;
    if (r >> 16 & 1 && u > 0 && u < .6f) return u < .07f || (u > .42f && u < .5f) ? .15f : .8f;
    return 1;
}

Rgb full(int battery) { return battery < 20 ? Rgb(RED).to(AMBER, std::max(0, battery) / 20.f) : Rgb(AMBER).to(GREEN, std::min(1.f, (battery - 20) / 70.f)); }
}  // namespace

uint32_t Glow::step(const Scene& s, float dt)
{
    t_ = fmodf(t_ + dt, 7 * 4096.f);
    since_ = std::min(99.f, since_ + dt);
    beat_ = std::max(s.level, beat_ - dt * 3);

    Rgb c;
    if (s.ringing) c = Rgb(fmodf(t_, 2.4f) < 1.2f ? MAGENTA : AMBER) * (.15f + .85f * wave(t_, .6f));
    else if (s.look == Look::Siren) c = fmodf(t_, .9f) < .45f ? Rgb(RED) : Rgb(0x1030FF);
    else if (s.recording) c = Rgb(RED) * (.25f + .75f * std::max(beat_, wave(t_, 2) * .4f));
    else if (s.look == Look::Lamp) c = Rgb(s.color);
    else if (s.playing) c = city(t_ / 12) * (.1f + .9f * beat_);
    else if (s.screen && s.battery >= 0 && s.battery <= 15 && !s.charging) { const float u = fmodf(t_, 4); c = Rgb(RED) * (u < .15f || (u > .4f && u < .55f) ? 1 : .08f); }
    else if (s.screen) c = (s.color ? Rgb(s.color).to(city(t_ / 20), .35f * wave(t_, 9)) : city(t_ / 20)) * ((.5f + .3f * wave(t_, 5)) * tube(t_));
    else if (s.charging) c = full(s.battery) * (s.battery >= 100 ? .12f : .04f + .3f * wave(t_, 4));

    // On top: the flash that belongs to the last sound
    const float u = since_;
    auto flash = [&](uint32_t to, float length) { if (u < length) c = c.to(to, (1 - u / length) * (1 - u / length)); };
    if (!s.ringing && s.look == Look::Neon) switch (tone_) {
        case Tone::Tap: flash(WHITE, .18f); break;
        case Tone::Jump: flash(CYAN, .3f); break;
        case Tone::Land: flash(VIOLET, .25f); break;
        case Tone::Lose: if (u < 1.1f) c = Rgb(RED) * (1 - u / 1.1f); break;
        case Tone::Coin: flash(0xFFC040, .7f); break;
        case Tone::Chime: flash(GREEN, .6f); break;
        case Tone::Alert: flash(RED, .8f); break;
        case Tone::Win: if (u < 2) c = city(u * 1.5f).to(WHITE, .25f * (1 - u / 2)); break;
        case Tone::Boot: {  // grows with the data, goes dark, bursts with the drop, and glows again as the voice begins
            const float hit = u < 1.65f ? 1.15f : 1.65f;
            if (u < 4) c = Rgb(MAGENTA).to(CYAN, u / 1.7f) * (u < 1.08f ? u * u * .5f : u < 1.15f ? 0 : std::max(.06f, 1 - (u - hit) / (hit > 1.2f ? 2.2f : .5f)));
            break;
        }
        case Tone::Off: if (u < 99) c = Rgb(MAGENTA) * std::max(0.f, 1 - u / 1.2f); break;
        case Tone::Plug: if (u < 1.4f) c = Rgb(CYAN).to(full(s.battery), u / 1.4f) * (u < .1f ? 1 : .15f + .85f * wave(u, 1.4f)); break;  // filling up
        case Tone::Unplug: if (u < .6f) c = Rgb(AMBER) * (1 - u / .6f); break;
        default: break;  // the pads of Echo come too fast for a flash
    }
    if (s.strength <= 0) return 0;
    // Eyes see brightness on a curve, the light does not
    const float k = s.strength / 100.f;
    auto out = [&](float v) { return static_cast<uint32_t>(lroundf(255 * powf(std::clamp(v, 0.f, 1.f), 2.2f) * k * k)); };
    return out(c.r) << 16 | out(c.g) << 8 | out(c.b);
}
}  // namespace core
