#include "game_art.h"

#include <array>

#include "game_kit.h"

using namespace gfx;

namespace games {
void Ink::lay(uint32_t rgb, float k)
{
    if (k <= 0) return;
    k = std::min(k, 1.f);
    r = (rgb >> 16) * k + r * (1 - k);
    g = (rgb >> 8 & 255) * k + g * (1 - k);
    b = (rgb & 255) * k + b * (1 - k);
    a = k + a * (1 - k);
}
float fill(float d) { return std::clamp(.5f - d, 0.f, 1.f); }
float line(float d, float w) { return std::clamp(w / 2 + .5f - fabsf(d), 0.f, 1.f); }
float halo(float d, float r) { if (d <= 0) return 1; if (d >= r) return 0; d = 1 - d / r; return d * d; }
float hexagon(float x, float y, float r)
{
    x = fabsf(x);
    y = fabsf(y);
    const float over = 2 * std::min(0.f, -.8660254f * x + .5f * y);
    x += over * .8660254f;
    y -= over * .5f;
    x -= std::clamp(x, -.5773503f * r, .5773503f * r);
    y -= r;
    return copysignf(sqrtf(x * x + y * y), y);
}
float block(float x, float y, float w, float h, float round)
{
    const float dx = fabsf(x) - w + round, dy = fabsf(y) - h + round, ox = std::max(dx, 0.f), oy = std::max(dy, 0.f);
    return sqrtf(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.f) - round;
}

namespace {
constexpr int MOST = 48;
struct Made { int name; uint32_t color; Sprite s; };
Big<std::array<Made, MOST>> pieces;
int count = 0;

struct Spark { float x, y, vx, vy, age; uint32_t color; };
Big<std::array<Spark, 48>> sparks;
int nextSpark = 0;
}  // namespace

const Sprite* known(int name, uint32_t color)
{
    for (int i = 0; i < count; ++i) if (const Made& p = (*pieces)[i]; p.name == name && p.color == color) return &p.s;
    return nullptr;
}
const Sprite& paintNew(int name, uint32_t color, int w, int h, const std::function<void(Ink&, float, float)>& paint)
{
    static const Sprite none;
    if (count == MOST) return none;
    auto* p = static_cast<uint8_t*>(heap_caps_malloc(w * h * 3, MALLOC_CAP_SPIRAM));
    if (!p) return none;
    Sprite s{w, h, reinterpret_cast<uint16_t*>(p), p + w * h * 2};
    static constexpr uint8_t MIX[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Ink k;
            paint(k, x - (w - 1) / 2.f, y - (h - 1) / 2.f);
            const float n = k.a > .004f ? 1 / k.a : 0;
            const int d = MIX[y & 3][x & 3];
            auto part = [&](float v, int fine) { return std::min(255, static_cast<int>(v * n) + d / fine); };
            s.color[y * w + x] = (part(k.r, 1) >> 3) << 11 | (part(k.g, 2) >> 2) << 5 | part(k.b, 1) >> 3;
            s.alpha[y * w + x] = lroundf(k.a * 255);
        }
    (*pieces)[count] = {name, color, s};
    return (*pieces)[count++].s;
}
void forget() { while (count) free((*pieces)[--count].s.color); }

const Sprite& token(uint32_t color, int r, Mark mark, bool bright)
{
    return painted(1000 + r * 8 + static_cast<int>(mark) * 2 + bright, color, r * 2 + 13, r * 2 + 13, [=](Ink& k, float x, float y) {
        const float d = sqrtf(x * x + y * y) - r, low = sqrtf(x * x + (y - 3) * (y - 3)) - r;
        k.lay(0x02030A, .6f * halo(sqrtf((x - 1) * (x - 1) + (y - 5) * (y - 5)) - r + 1, 5));
        k.lay(color, .28f * halo(d, 6));
        k.lay(mix(DARK, color, .34f), fill(low));  // how thick it is
        k.lay(mix(mix(DARK, color, .2f), 0xFFFFFF, .06f), fill(d));
        k.lay(mix(DARK, color, .5f), fill(d) * std::clamp((-y - x) / (2.4f * r), 0.f, 1.f));  // light from the upper left
        k.lay(bright ? 0xFFFFFF : mix(color, 0xFFFFFF, std::clamp(.12f - (x + y) / (4.f * r), 0.f, .5f)), line(d + 1.6f, 2.6f));
        k.lay(color, .45f * line(d + r * .36f, 1.2f));
        const float u = r / 15.f;
        float m;
        if (mark == Mark::Ring) m = fabsf(sqrtf(x * x + y * y) - 4.2f * u) - 1.3f * u;
        else if (mark == Mark::Diamond) m = (fabsf(x) + fabsf(y) - 6 * u) * .7071f;
        else { const float saw = fabsf(fmodf(fabsf(x) / u + 3, 6) - 3) / 3; m = std::max({fabsf(x) - 7 * u, y - 5 * u, (-y - 6 * u + saw * 7 * u) * .6f}); }
        const uint32_t c = mark == Mark::Crown ? YELLOW : color;
        k.lay(c, .4f * halo(m, 5));
        k.lay(mix(c, 0xFFFFFF, .45f), fill(m));
    });
}

const Sprite& light(uint32_t color, int r)
{
    return painted(3000 + r, color, r * 2 + 1, r * 2 + 1, [=](Ink& k, float x, float y) { k.lay(color, halo(sqrtf(x * x + y * y), r)); });
}

uint32_t keyOf(std::initializer_list<uint32_t> parts)
{
    uint32_t k = 2166136261u;
    for (const uint32_t p : parts) k = (k ^ p) * 16777619u, k ^= k >> 13;
    return k;
}

void circuitry(int x, int y, int w, int h, uint32_t color, uint32_t seed)
{
    auto rnd = [&seed](int n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return static_cast<int>(seed % n); };
    static constexpr int8_t DX[] = {1, 1, 0, -1, -1, -1, 0, 1}, DY[] = {0, 1, 1, 1, 0, -1, -1, -1};
    shade(x, y, w, h, 0x060A1C, 0x0A0818);
    for (int i = w * h / 1500; i > 0; --i) {
        int px = x + 6 + rnd((w - 12) / 8) * 8, py = y + 6 + rnd((h - 12) / 8) * 8, way = rnd(4) * 2;
        const uint32_t c = mix(0x080C1E, color, .13f + rnd(12) / 100.f);
        ball(px, py, 2, c);
        for (int part = 2 + rnd(3); part > 0; --part) {
            for (int n = (1 + rnd(5)) * 8; n > 0; --n) {
                const int nx = px + DX[way], ny = py + DY[way];
                if (nx < x + 4 || ny < y + 4 || nx >= x + w - 4 || ny >= y + h - 4) break;
                box(px = nx, py = ny, 1, 1, c);
            }
            way = (way + (rnd(2) ? 1 : 7)) & 7;
        }
        ball(px, py, 2, c);
        box(px, py, 1, 1, mix(c, 0xFFFFFF, .3f));
    }
}

void rim(int x, int y, int w, int h, uint32_t color)
{
    for (int k = 0; k < 7; ++k)
        for (const int e : {-k - 1, k + 2}) {  // its light falls outwards and inwards
            const int a = 88 - k * 13;
            box(x + e, y + e, w - 2 * e, 1, color, a);
            box(x + e, y + h - 1 - e, w - 2 * e, 1, color, a);
            box(x + e, y + e + 1, 1, h - 2 * e - 2, color, a);
            box(x + w - 1 - e, y + e + 1, 1, h - 2 * e - 2, color, a);
        }
    const uint32_t hot = mix(color, 0xFFFFFF, .65f);
    for (const int e : {0, 1}) {
        const uint32_t c = e ? color : mix(color, 0xFFFFFF, .3f);
        box(x + e, y + e, w - 2 * e, 1, c);
        box(x + e, y + h - 1 - e, w - 2 * e, 1, c);
        box(x + e, y + e, 1, h - 2 * e, c);
        box(x + w - 1 - e, y + e, 1, h - 2 * e, c);
    }
    for (int i = 0; i < 4; ++i) {  // the corners burn brighter
        const int cx = i & 1 ? x + w - 16 : x, cy = i & 2 ? y + h - 3 : y;
        box(cx, cy, 16, 3, hot);
        box(i & 1 ? x + w - 3 : x, i & 2 ? y + h - 16 : y, 3, 16, hot);
    }
}

void burst(float x, float y, int n, uint32_t color, float force)
{
    while (n--) { const float a = random(628) / 100.f, v = force * (30 + random(70)) / 100; (*sparks)[nextSpark++ % 48] = {x, y, cosf(a) * v, sinf(a) * v, 0, color}; }
}
void drawSparks(float dt)
{
    for (Spark& s : *sparks) {
        if (s.age >= .6f || !s.color) continue;
        s.age += dt;
        s.x += s.vx * dt;
        s.y += s.vy * dt;
        const int r = s.age < .2f ? 3 : 2;
        box(s.x - r / 2, s.y - r / 2, r, r, mix(0xFFFFFF, s.color, std::min(1.f, s.age * 4)), std::max(0.f, 255 - s.age * 380));
    }
}
void noSparks() { for (Spark& s : *sparks) s.age = 9; }
}  // namespace games
