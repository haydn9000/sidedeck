#include "die.h"

#include "pen.h"
#include "shapes.h"

namespace city {
namespace {
constexpr float FIRST = .5f, SECOND = .8f;  // when it touches down, as parts of its flight
// Of each face: to the right, down, and out of it. Opposite faces add up to seven
constexpr int8_t FACE[6][3][3] = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}, {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
                                  {{1, 0, 0}, {0, 0, 1}, {0, -1, 0}}, {{0, 0, 1}, {0, 1, 0}, {-1, 0, 0}}, {{-1, 0, 0}, {0, 1, 0}, {0, 0, -1}}};

Pose times(const Pose& a, const Pose& b)
{
    Pose p;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) p.of[i][j] = a.of[i][0] * b.of[0][j] + a.of[i][1] * b.of[1][j] + a.of[i][2] * b.of[2][j];
    return p;
}
Pose around(float x, float y, float z, float angle)
{
    const float c = cosf(angle), s = sinf(angle), k = 1 - c;
    return {{{c + x * x * k, x * y * k - z * s, x * z * k + y * s}, {y * x * k + z * s, c + y * y * k, y * z * k - x * s}, {z * x * k - y * s, z * y * k + x * s, c + z * z * k}}};
}

float glowAt(int value, float x, float y)  // 0..1; a face reaches from -1 to 1
{
    const float edge = slab(x, y, 1, 1, .02f), m = std::max(fabsf(x), fabsf(y));
    float g = .07f + .05f * (1 - m);
    auto soft = [&g](float d, float reach, float most) { if (d < reach) g = std::max(g, most * (1 - std::max(0.f, d) / reach) * (1 - std::max(0.f, d) / reach)); };
    auto solid = [&g](float d, float to) { g += (to - g) * std::max(0.f, rise(d, .05f)) * (to > g); };
    soft(-edge - .05f, .22f, .42f);
    solid(fabsf(edge + .035f) - .03f, .68f);                                                   // neon on its edges
    solid(std::max(fabsf(edge + .17f) - .01f, .52f - std::min(fabsf(x), fabsf(y))), .5f);     // brackets in the corners
    const float d = .46f;
    auto pip = [&](float px, float py) { const float far = disc(x - px, y - py, .135f); soft(far, .2f, .6f); solid(far, .66f); solid(far + .045f, 1); };
    if (value % 2) pip(0, 0);
    if (value > 1) { pip(-d, -d); pip(d, d); }
    if (value > 3) { pip(d, -d); pip(-d, d); }
    if (value == 6) { pip(-d, 0); pip(d, 0); }
    return g;
}
}  // namespace

void Throw::start(int value, uint32_t seed, float late)
{
    value_ = value;
    at_ = -late;
    side_ = rnd(seed) * 2 - 1;
    askew_ = (rnd(seed + 1) - .5f) * .3f;
    const float a = rnd(seed + 2) * 6.2832f, z = rnd(seed + 3) * .8f - .4f, r = sqrtf(1 - z * z);
    axis_[0] = cosf(a) * r;
    axis_[1] = sinf(a) * r;
    axis_[2] = z;
    height_ = 1;
}

bool Throw::step(float dt)
{
    if (!moving()) return false;
    const float before = at_ / LENGTH;
    at_ = std::min(LENGTH, at_ + dt);
    const float u = std::max(0.f, at_ / LENGTH);
    auto arc = [](float u) { return 4 * u * (1 - u); };
    height_ = u < FIRST ? 1 - (u / FIRST) * (u / FIRST) : u < SECOND ? .3f * arc((u - FIRST) / (SECOND - FIRST)) : .07f * arc((u - SECOND) / (1 - SECOND));
    return (before < FIRST && u >= FIRST) || (before < SECOND && u >= SECOND) || !moving();
}

float Throw::left() const { const float u = 1 - std::clamp(at_ / LENGTH, 0.f, 1.f); return u * u; }

Pose Throw::pose(float sway) const
{
    const auto& f = FACE[value_ - 1];
    Pose home;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) home.of[i][j] = f[i][j];
    // It lies a little askew, and you see its top and one side
    const Pose rest = times(around(1, 0, 0, -.27f + sway * .5f), times(around(0, 1, 0, -.23f + sway), times(around(0, 0, 1, askew_), home)));
    return left() > 0 ? times(around(axis_[0], axis_[1], axis_[2], 14 * left()), rest) : rest;
}

int Die::shows(const Pose& p)
{
    int best = 0;
    float most = -2;
    for (int i = 0; i < 6; ++i) { const auto& n = FACE[i][2]; const float z = p.of[2][0] * n[0] + p.of[2][1] * n[1] + p.of[2][2] * n[2]; if (z > most) { most = z; best = i + 1; } }
    return best;
}

bool Die::engrave(int rows)
{
    for (; rows > 0 && row_ < SIZE * 6; --rows, ++row_)
        for (int i = 0; i < SIZE; ++i) face_[row_ * SIZE + i] = std::clamp(glowAt(row_ / SIZE + 1, (i + .5f) * 2 / SIZE - 1, (row_ % SIZE + .5f) * 2 / SIZE - 1), 0.f, 1.f) * 255;
    return row_ < SIZE * 6;
}

void Die::draw(uint16_t* panel, int way, float cx, float cy, float half, const Pose& p, uint32_t color, float flare) const
{
    const Pen pen{panel, way, 0, 0, way ? PW : PH, way ? PH : PW};
    for (int i = 0; i < 6; ++i) {
        float axis[3][3];  // of this face, as you see it
        for (int k = 0; k < 3; ++k) for (int j = 0; j < 3; ++j) axis[k][j] = (p.of[j][0] * FACE[i][k][0] + p.of[j][1] * FACE[i][k][1] + p.of[j][2] * FACE[i][k][2]) * half;
        const float ux = axis[0][0], uy = axis[0][1], vx = axis[1][0], vy = axis[1][1], det = ux * vy - uy * vx;
        if (axis[2][2] < .02f * half) continue;  // looks away
        // Light from above, and a little from where you are
        const float light = std::clamp(.35f + .45f * axis[2][2] / half - .5f * axis[2][1] / half, .2f, 1.f);
        const float clear = .3f + .7f * std::clamp((axis[2][2] / half - .35f) * 2.2f, 0.f, 1.f);  // its sides stay dim: only one face counts
        uint16_t tone[64];
        for (int k = 0; k < 64; ++k) {
            const float g = k / 63.f;
            const uint32_t glass = mix(0x04050E, color, .10f + .30f * light * (.6f + g));
            const uint32_t c = g < .12f ? glass : g < .6f ? mix(glass, color, (g - .12f) / .48f * (.55f + .45f * light)) : mix(mix(glass, color, .55f + .45f * light), 0xF8FCF8, (g - .6f) / .4f + flare * .5f);
            tone[k] = to565(mix(0x04050E, c, clear));
        }
        const float mx = cx + axis[2][0], my = cy + axis[2][1], wide = fabsf(ux) + fabsf(vx) + 1, high = fabsf(uy) + fabsf(vy) + 1;
        const float edgeA = fabsf(det) / sqrtf(vx * vx + vy * vy), edgeB = fabsf(det) / sqrtf(ux * ux + uy * uy), da = vy / det, db = -uy / det;
        for (int y = floorf(my - high); y <= my + high; ++y) {
            const float dy = y - my;
            int x = std::max(0.f, floorf(mx - wide));
            float a = ((x - mx) * vy - dy * vx) / det, b = (ux * dy - uy * (x - mx)) / det;
            for (; x <= mx + wide; ++x, a += da, b += db) {
                const float in = std::min((1 - fabsf(a)) * edgeA, (1 - fabsf(b)) * edgeB) + .9f;  // dots to its edge
                if (in <= 0) continue;
                const int s = std::clamp(static_cast<int>((a + 1) * SIZE / 2), 0, SIZE - 1), t = std::clamp(static_cast<int>((b + 1) * SIZE / 2), 0, SIZE - 1);
                pen.dot(x, y, tone[face_[(i * SIZE + t) * SIZE + s] >> 2], in >= 1 ? 32 : static_cast<int>(in * 32));
            }
        }
    }
}
}  // namespace city
