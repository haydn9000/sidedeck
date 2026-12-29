#include "cards.h"

#include "pen.h"
#include "shapes.h"

namespace city {
namespace {
struct Paint {
    float x, y;
    uint32_t c;
    void fill(float d, uint32_t with, float strength = 1) { const float k = std::clamp(.5f - d, 0.f, 1.f) * strength; if (k > 0) c = mix(c, with, k); }
    void light(float d, uint32_t with, float reach, float strength) { if (d > 0 && d < reach) { const float k = 1 - d / reach; c = mix(c, with, k * k * strength); } }
};

float pip(int suit, float x, float y, float r)  // r: half its height
{
    const float m = fabsf(x);
    if (suit == 3) return (m * 1.3f + fabsf(y) - r) * .62f;
    if (suit == 2) return std::min({disc(x, y + r * .45f, r * .47f), disc(m - r * .46f, y - r * .2f, r * .47f), std::max(m - r * .1f - std::max(0.f, y - r * .3f) * .45f, fabsf(y - r * .45f) - r * .55f)});
    const float v = suit == 1 ? y : -y - r * .1f;  // a spade is a heart upside down, on a foot
    const float side = (m * .74f + v * .67f - r * .66f), top = disc(m - r * .43f, v + r * .38f, r * .5f);
    const float heart = std::min(top, std::max({side, -(v + r * .42f), m - r * .95f}));
    return suit == 1 ? heart : std::min(heart, std::max(m - r * .09f - std::max(0.f, y - r * .3f) * .42f, fabsf(y - r * .5f) - r * .5f));
}

void glossy(Paint& p, int suit, float x, float y, float r)
{
    const uint32_t ink = cardInk(suit);
    const float u = p.x - x, v = p.y - y, d = pip(suit, u, v, r);
    p.fill(pip(suit, u - r * .06f, v - r * .14f, r), 0x8088A8, .55f);
    p.fill(d, mix(mix(ink, 0xFFFFFF, .25f), mix(ink, 0, .35f), std::clamp(.5f + v / r * .6f, 0.f, 1.f)));
    if (r > 8) p.fill(std::max(d + 1.8f, disc(u + r * .25f, v + r * .75f, r * .72f)), 0xFFFFFF, .3f);  // it shines
}

// Three androids: the runner with a cap, the queen with her hair and a tiara, the king with crown and beard
void portrait(Paint& p, int suit, int rank)
{
    const uint32_t ink = cardInk(suit), glow = suit & 1 ? 0xFF4A9C : 0x28E8FF, skin = 0xC8D2EC, dark = 0x10142C, gold = 0xFFC63C;
    const float frame = slab(p.x - 30, p.y - 36, 20, 15.5f, 4);
    p.fill(frame, mix(0x2A1C58, 0x0A0C20, std::clamp((p.y - 20) / 32, 0.f, 1.f)));
    if (frame < 0) {
        const float u = p.x - 30, v = p.y - 36, m = fabsf(u);
        for (int i = 0; i < 3; ++i) p.fill(slab(m - 14, v + 9 - i * 6, 3.4f, .5f, 0), glow, .45f);
        p.light(disc(u, v + 1, 9), glow, 9, .55f);
        if (rank == 11) p.fill(std::max(slab(m - 6.6f, v - 3, 4, 11, 4), -v - 9), mix(ink, 0xFFFFFF, .12f));  // hair
        p.fill(std::max(disc(u, v - 19, 14), v - 16), mix(ink, 0, .25f));  // shoulders
        p.fill(std::max(disc(u, v - 19, 14), fabsf(m - (v - 5) * .5f) - .8f), gold, .9f);
        p.fill(slab(u, v - 6, 2.6f, 4, 1), 0x7E88A8);
        const float jaw = std::max(slab(u, v + 1, 7.4f, 8.6f, 4), m - 7.4f + std::max(0.f, v - 1) * .5f);
        p.fill(jaw, mix(skin, 0x6E7AA2, std::clamp((u + 7) / 16, 0.f, 1.f)));
        if (rank == 12) p.fill(std::max(jaw - .8f, 4.2f - v + m * .25f), gold);  // beard
        p.fill(slab(u, v + .6f, 6.2f, 2.4f, 1.6f), dark);
        for (int s = -1; s <= 1; s += 2) p.fill(slab(u - s * 3, v + .6f, 1.7f, 1, .8f), glow);
        if (rank != 12) p.fill(slab(u, v - 5.6f, 1.8f, .5f, .3f), rank == 11 ? 0xFF4A9C : dark, .9f);
        if (rank == 10) {  // cap, worn backwards, and an aerial
            p.fill(std::max(disc(u, v + 4.4f, 8.2f), v + 4), ink), p.fill(slab(u + 7, v + 4.4f, 5, 1.1f, .8f), mix(ink, 0, .3f));
            p.fill(slab(u - 7.8f, v + 6, .5f, 5, 0), skin), p.fill(disc(u - 7.8f, v + 11, 1.4f), glow);
        } else {
            const float tooth = rank == 12 ? fabsf(frac((u + 7.5f) / 5) - .5f) * 2 : std::max(0.f, 1 - m / 6);  // points of a crown, or one of a tiara
            const float top = rank == 12 ? -13.6f + 4 * (1 - tooth) : -8.6f - 4.4f * tooth;
            p.fill(std::max({m - 7.6f, top - v, v + 7}), gold);
            p.fill(rank == 12 ? disc(m - (m > 2.5f ? 5 : 0), v + 8.8f, 1) : disc(u, v + 9.6f, 1.3f), glow);
        }
    }
    p.fill(fabsf(frame + .4f) - .7f, mix(ink, 0xFFFFFF, .15f));
}

void backside(Paint& p)
{
    const float u = p.x - CARD_W / 2, v = p.y - CARD_H / 2, r = sqrtf(u * u + v * v);
    p.c = mix(0x4A2C9C, 0x160E40, std::clamp((p.y + p.x * .3f) / 70, 0.f, 1.f));
    // Honeycomb
    const float hx = u / 9, hy = v / 7.8f, row = roundf(hy), col = roundf(hx - (static_cast<int>(row) & 1) * .5f) + (static_cast<int>(row) & 1) * .5f;
    const float cell = std::max(fabsf(hx - col) * 9, fabsf(hx - col) * 4.5f + fabsf(hy - row) * 7.8f);
    p.fill(4 - cell, 0x7A5CE0, .5f);
    if (hash(static_cast<int>(col * 2) * 31 + static_cast<int>(row) * 7 + 500) % 7 == 0) p.fill(cell - 3.4f, 0xFF3A9C, .35f);
    const float inner = slab(u, v, 26, 23, 4);
    p.fill(fabsf(inner) - .6f, 0x28E8FF, .8f);
    p.light(r - 9, 0x28E8FF, 10, .5f);  // a core in the middle
    p.fill(r - 10, 0x0C0E26);
    p.fill(fabsf(r - 9) - .8f, 0x28E8FF);
    p.fill(pip(3, u, v, 6.5f), mix(0xFFFFFF, 0xFF3A9C, std::clamp((v + 6) / 9, 0.f, 1.f)));
}
}  // namespace

uint32_t cardInk(int suit) { return suit & 1 ? 0xE8144C : 0x1C2560; }  // two colors, as in every deck: the rules go by them

void paintCard(uint16_t* out, int suit, int rank)
{
    for (int j = 0; j < CARD_H; ++j)
        for (int i = 0; i < CARD_W; ++i) {
            Paint p{i + .5f, j + .5f, 0};
            const float edge = slab(p.x - CARD_W / 2, p.y - CARD_H / 2, CARD_W / 2, CARD_H / 2, CARD_CORNER);
            if (rank < 0) backside(p);
            else {
                p.c = mix(0xF6F8FF, 0xC2CBE6, std::clamp((p.y + p.x * .25f) / 66, 0.f, 1.f));  // pearl
                glossy(p, suit, CARD_W - 11, 10.5f, 6.5f);
                if (rank > 9) portrait(p, suit, rank);
                else {
                    if (rank == 0) p.fill(fabsf(disc(p.x - 30, p.y - 35.5f, 16)) - .7f, cardInk(suit), .5f), p.light(disc(p.x - 30, p.y - 35.5f, 9), cardInk(suit), 8, .3f);
                    glossy(p, suit, 30, 35.5f, rank ? 14 : 12);
                }
            }
            p.fill(-edge - 1.1f, rank < 0 ? 0xB49CFF : mix(suit & 1 ? 0xFF7AB0 : 0x58B8F0, 0xFFFFFF, .25f));  // a rim that catches the neon
            static constexpr uint8_t DITHER[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};
            const uint32_t d = DITHER[j & 3][i & 3], r = std::min<uint32_t>(255, (p.c >> 16) + d), g = std::min<uint32_t>(255, (p.c >> 8 & 255) + d / 2), b = std::min<uint32_t>(255, (p.c & 255) + d);
            out[j * CARD_W + i] = __builtin_bswap16(to565(r << 16 | g << 8 | b));
        }
}
}  // namespace city
