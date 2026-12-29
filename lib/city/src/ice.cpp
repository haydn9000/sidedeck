#include "ice.h"

#include <algorithm>
#include <cmath>

namespace ice {
namespace {
struct Rgb { float r, g, b; };
Rgb of(uint32_t c) { return {float(c >> 16), float(c >> 8 & 255), float(c & 255)}; }
Rgb mix(Rgb a, Rgb b, float t) { t = std::clamp(t, 0.f, 1.f); return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
Rgb add(Rgb a, Rgb b, float t) { return {a.r + b.r * t, a.g + b.g * t, a.b + b.b * t}; }
float rnd(int n) { const float s = sinf(n * 127.1f + 11.7f) * 43758.5f; return s - floorf(s); }

// How far a dot is from a line
float off(float x, float y, float ax, float ay, float bx, float by)
{
    const float dx = bx - ax, dy = by - ay, k = std::clamp(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
    return hypotf(x - ax - dx * k, y - ay - dy * k);
}
}  // namespace

void block(uint16_t* out, int row, State s, int kind)
{
    constexpr int BODY = 16, CELLS = 7;
    const int seed = row * 40 + kind * 7 + 3;
    const Rgb glow = of(GLOW[row]), white = of(0xFFFFFF);
    float cx[CELLS], cy[CELLS];
    for (int i = 0; i < CELLS; ++i) { cx[i] = (i + .15f + .7f * rnd(seed + i)) * W / CELLS; cy[i] = 1 + 14 * rnd(seed + 20 + i); }
    // Each corner is chipped differently
    const float chip[4] = {2 + 3 * rnd(seed + 31), 2 + 3 * rnd(seed + 32), 2 + 4 * rnd(seed + 33), 2 + 4 * rnd(seed + 34)};
    const float bend = 8 + 8 * rnd(seed + 41), high = 5.5f, low = 10.5f, turn = rnd(seed + 42) > .5f ? high : low, other = turn == high ? low : high;

    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            uint16_t& to = out[y * W + x];
            to = 0;
            const int l = x, r = W - 1 - x, t = y, b = BODY - 1 - y;
            if (y >= BODY) {  // drips
                bool wet = false;
                for (int i = 0; i < 3; ++i) {
                    const int at = 8 + i * 12 + static_cast<int>(8 * rnd(seed + 60 + i)), drop = static_cast<int>(5 * rnd(seed + 65 + i));
                    wet |= y - BODY < drop - 2 * abs(x - at) + 1 && drop > 0;
                }
                if (!wet) continue;
                const Rgb c = mix(mix(of(0x9FE4FF), glow, .25f), of(0x1D4C7C), (y - BODY) / 4.f);
                to = 1;
                const int v = (int(c.r) >> 3) << 11 | (int(c.g) >> 2) << 5 | int(c.b) >> 3;
                to = static_cast<uint16_t>(v << 8 | v >> 8);
                continue;
            }
            if (l + t < chip[0] || r + t < chip[1] || l + b < chip[2] || r + b < chip[3]) continue;

            // Deep and dark inside, lighter where light falls in from the top
            const float v = y / float(BODY - 1);
            Rgb c = mix(mix(of(0x8FDCFF), glow, .22f), mix(of(0x123F74), glow, .12f), powf(v, .7f));
            // Facets: every splinter catches the light differently, with a fine bright edge between them
            float d1 = 1e9f, d2 = 1e9f;
            int mine = 0;
            for (int i = 0; i < CELLS; ++i) {
                const float d = hypotf(x - cx[i], (y - cy[i]) * 1.5f);
                if (d < d1) { d2 = d1; d1 = d; mine = i; } else d2 = std::min(d2, d);
            }
            const float face = rnd(seed + 80 + mine);
            c = face > .5f ? mix(c, of(0xD9F6FF), (face - .5f) * .75f) : mix(c, of(0x06203F), (.5f - face) * .8f);
            c = mix(c, of(0xE8FBFF), .5f * std::max(0.f, 1 - (d2 - d1) / 1.3f));
            // A slanted shine
            const float band = fmodf(x + y * .9f + 40 * rnd(seed + 50), 31);
            if (band < 4) c = mix(c, white, .3f); else if (band > 6 && band < 7.5f) c = mix(c, white, .22f);

            // The circuit: a trace with one step and a node at each end
            if (s != Armour) {
                const float d = std::min({off(x, y, 7, turn, bend + 4, turn), off(x, y, bend + 4, turn, bend + 9, other), off(x, y, bend + 9, other, 38, other)});
                const float node = std::min(hypotf(x - 7, y - turn), hypotf(x - 38, y - other));
                c = add(c, glow, .55f * expf(-d * d / 5) + .4f * expf(-node * node / 7));
                c = mix(c, mix(glow, white, .55f), std::max(std::max(0.f, 1 - d) * .9f, std::clamp(2.4f - node, 0.f, 1.f)));
            } else {  // thick frost, with a neon band around it
                c = mix(c, of(0xE4F2FF), .5f + .16f * rnd(x * 7 + y * 131 + seed));
                const float rim = std::min({l, r, t, b});
                if (rim >= 2 && rim < 4) c = mix(c, glow, .8f);
                if (rim >= 1 && rim < 5) c = add(c, glow, .1f);
                for (int i = -1; i <= 1; ++i) if (const float h = fabsf(x - W / 2 - i * 7 + (y - 7.5f) * .5f); h < 1.8f && y > 4 && y < 11) c = mix(c, mix(glow, of(0x0A1030), .45f), std::min(1.f, 1.8f - h));
            }
            if (s == Cracked) {
                static constexpr float FROM[2] = {23, 7}, TO[][4] = {{23, 7, 14, 4}, {14, 4, 7, 0}, {23, 7, 17, 12}, {17, 12, 13, 16}, {23, 7, 31, 3}, {31, 3, 35, 0}, {23, 7, 30, 11}, {30, 11, 41, 13}, {14, 4, 4, 8}, {30, 11, 29, 16}};
                float d = 99;
                const float u = kind & 1 ? W - 1 - x : x, w = kind & 2 ? BODY - 1 - y : y;  // four ways to crack
                for (const auto& k : TO) d = std::min(d, off(u, w, k[0], k[1], k[2], k[3]));
                c = mix(c, of(0xDDF2FF), .35f);
                c = mix(c, white, .8f * std::max(0.f, 1 - fabsf(d - 1.3f)));
                c = mix(c, of(0x082042), std::clamp(1.05f - d, 0.f, .85f));
                if (const float h = hypotf(u - FROM[0], w - FROM[1]); h < 5) c = add(c, glow, .5f * (1 - h / 5));
            }

            // Snow on top, light on the rim, shade at the foot
            const float snow = 1.6f + 1.8f * rnd(seed + 100 + x / 2);
            if (t < snow && s != Cracked) c = mix(c, white, .82f - t * .16f);
            else if (t == 0 || l + t < chip[0] + 1 || r + t < chip[1] + 1) c = mix(c, white, .75f);
            if (l == 0) c = mix(c, white, .45f);
            if (r == 0) c = mix(c, of(0x06182F), .45f);
            if (b < 2 || l + b < chip[2] + 1 || r + b < chip[3] + 1) c = mix(c, of(0x061A38), b == 0 ? .65f : .4f);
            if (rnd(x * 31 + y * 57 + seed) > .975f) c = mix(c, white, .6f);  // sparkles
            const int R = std::min(255.f, c.r), G = std::min(255.f, c.g), B = std::min(255.f, c.b), n = (R >> 3) << 11 | (G >> 2) << 5 | B >> 3;
            to = static_cast<uint16_t>(n << 8 | n >> 8);
        }
}
}  // namespace ice
