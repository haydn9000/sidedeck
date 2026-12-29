#include "coin.h"

#include "pen.h"
#include "shapes.h"

namespace city {
namespace {
constexpr float PI = 3.14159265f;

// ---- Flight ----
constexpr int LEAST = 8;  // half turns

// ---- The pictures ---- The coin reaches from -1 to 1
enum Finish { STEEL, ANODISED, RAINCOAT, PINK, GLASS, FINISHES };
struct Spot { float high = 0, glow = 0; int finish = STEEL; };
void raise(Spot& s, float d, float to, float soft = .05f, int finish = -1) { const float k = rise(d, soft); s.high += (to - s.high) * k; if (finish >= 0 && d < 0) { s.finish = finish; s.glow = 0; } }
void lit(Spot& s, float d) { const float k = rise(d, .025f); s.glow = std::max(s.glow, k); s.high -= .12f * rise(d, .05f); }

// The one who lives in this city, in a raincoat with ears
Spot courier(float x, float y)
{
    Spot s;
    const float m = fabsf(x);
    for (int i = 0; i < 4; ++i) {  // circuits behind
        const float h = -.3f + i * .19f, end = .7f - .06f * fabsf(i - 1.5f);
        lit(s, stick(m, y, .4f, h, end - .08f, h, .011f));
        lit(s, stick(m, y, end - .08f, h, end - .03f, h + (i < 2 ? -.05f : .05f), .011f));
        lit(s, fabsf(disc(m - end + .015f, y - h - (i < 2 ? -.07f : .07f), .03f)) - .009f);
    }
    const float wide = .2f + (y - .28f) * .62f;
    raise(s, std::max(m - wide, .2f - y), .55f, .1f, RAINCOAT);                             // the coat
    raise(s, std::max(m - .008f, .2f - y), .4f, .02f);                                      // its seam
    for (const float b : {.47f, .66f}) raise(s, disc(x, y - b, .05f), .85f, .05f, PINK);     // and buttons
    const float along = std::clamp(((m - .3f) * .11f - (y + .36f) * .25f) / .0746f, 0.f, 1.f);
    const float ear = disc(m - .3f - .11f * along, y + .36f + .25f * along, .15f - .11f * along);
    raise(s, ear, .7f, .09f, RAINCOAT);
    raise(s, ear + .055f, .45f, .04f, PINK);
    raise(s, (disc(x / .52f, (y + .07f) / .44f, 1)) * .45f, 1, .2f, RAINCOAT);              // the hood is round
    const float q = disc(x / .39f, (y + .055f) / .3f, 1) * .33f;
    raise(s, q - .035f, 1.15f, .05f, PINK);                                                 // the rim around the face
    raise(s, q + .012f, .5f, .05f, GLASS);
    raise(s, q + .1f, .62f, .2f);                                                           // the glass bulges
    lit(s, std::max(fabsf(disc(m - .155f, y + .045f, .062f)) - .019f, y + .05f));           // it smiles
    lit(s, stick(m, y, 0, .085f, .03f, .06f, .012f));
    return s;
}

Spot skyline(float x, float y)
{
    Spot s;
    raise(s, disc(x, y + .16f, .4f), .5f, .06f);  // the sun, in slices
    for (int i = 0; i < 5; ++i) raise(s, std::max(slab(x, y + .2f - i * .09f, .5f, .012f + i * .005f, 0), disc(x, y + .16f, .42f)), .05f, .03f);
    static constexpr struct { float x, w, top; } TOWER[] = {{-.56f, .1f, .02f}, {-.36f, .09f, -.2f}, {-.15f, .1f, -.02f}, {.06f, .095f, -.42f}, {.27f, .09f, -.1f}, {.44f, .07f, -.27f}, {.6f, .08f, .08f}};
    for (int i = 0; i < 7; ++i) {
        const auto& o = TOWER[i];
        const float mid = (o.top + .38f) / 2, half = (.38f - o.top) / 2;
        raise(s, slab(x - o.x, y - mid, o.w, half, .015f), .7f + .12f * (i % 3), .035f);
        for (int r = 0; o.top + .1f + r * .1f < .34f; ++r)
            for (int c = -1; c <= 1; c += 2) if ((i * 5 + r * 3 + c) % 4) lit(s, slab(x - o.x - c * o.w * .42f, y - o.top - .1f - r * .1f, o.w * .22f, .024f, 0));
    }
    raise(s, stick(x, y, .06f, -.42f, .06f, -.62f, .014f), .7f, .04f);
    lit(s, disc(x - .06f, y + .63f, .03f));
    // the street: a grid that runs to the horizon
    lit(s, slab(x, y - .4f, .68f, .011f, 0));
    if (y > .4f) {
        for (int i = -4; i <= 4; ++i) lit(s, stick(x, y, i * .1f, .4f, i * .26f, .8f, .008f));
        lit(s, slab(x, y - .49f, .7f, .008f, 0));
        lit(s, slab(x, y - .62f, .7f, .009f, 0));
    }
    return s;
}

Spot side(bool heads, float x, float y)
{
    const float r = sqrtf(x * x + y * y);
    Spot s = r < .76f ? heads ? courier(x, y) : skyline(x, y) : Spot{};
    s.glow *= rise(r - .74f, .03f);
    s.high *= rise(r - .76f, .04f);
    raise(s, fabsf(r - .94f) - .055f, 1, .05f);  // the rim, with a code of light on it
    const float bit = atan2f(y, x) / (2 * PI) * 48 + 48, mid = fabsf(bit - floorf(bit) - .5f);
    if (rnd(static_cast<int>(bit) % 48 * 7 + heads) > .42f) lit(s, std::max(fabsf(r - .94f) - .02f, (mid - .36f) * .12f));
    lit(s, fabsf(r - .8f) - .011f);              // a ring of light
    const float turn = atan2f(y, x) / (2 * PI) * 60, off = fabsf(turn - roundf(turn)) / 60 * 2 * PI * r;
    if (static_cast<int>(roundf(turn) + 60) % 15 > 1) raise(s, std::max(off - .012f, fabsf(r - .845f) - .02f), .5f, .025f);
    return s;
}

// Metal: from what it mirrors in the dark to the lamp itself
struct Metal {
    uint32_t of[FINISHES][64];
    Metal()
    {
        static constexpr uint32_t TONE[FINISHES][6] = {{0x0A0D1C, 0x1E2440, 0x3C4670, 0x7482B4, 0xC2CEEE, 0xF7FBF7}, {0x120A2C, 0x3A1C80, 0x7A38E8, 0x2FA0F8, 0x60F0E0, 0xF7FBF7},  // it changes color with the light
                                                       {0x3A1A04, 0xA86408, 0xF0B80C, 0xF7DC18, 0xF7F078, 0xF7FBF7}, {0x2C0618, 0x7A1444, 0xD82C74, 0xF7588C, 0xF7A8C4, 0xF7FBF7}, {0x02030A, 0x040814, 0x081222, 0x102038, 0x5078A0, 0xF0F6F7}};
        for (int i = 0; i < 64; ++i) {
            const float p = i / 63.f * 5;
            const int k = std::min(4, static_cast<int>(p));
            for (int f = 0; f < FINISHES; ++f) of[f][i] = mix(TONE[f][k], TONE[f][k + 1], p - k);
        }
    }
};
const Metal& metal() { static const Metal m; return m; }
struct Edges { uint8_t of[256]; Edges() { for (int i = 0; i < 256; ++i) { const float turn = asinf((i + .5f) / 128 - 1); of[i] = std::clamp(static_cast<int>(20 + 22 * cosf(turn - .5f) + 11 * sinf(turn * 44)), 0, 63); } } };
const uint8_t (&edges())[256] { static const Edges e; return e.of; }  // how the coined edge shines, from left to right
constexpr uint32_t LIGHT[] = {0xF03A9C, 0x20F0F6};  // dithering adds up to 7, so nothing goes above 248  // tails, heads
}  // namespace

void Toss::start(bool heads)
{
    from_ = heads_;
    heads_ = heads;
    turns_ = LEAST + (from_ != heads);
    at_ = 0;
}

bool Toss::showsHeads() const { return (cosf(angle_) >= 0) == from_; }

bool Toss::step(float dt)
{
    if (!flying()) return false;
    const float before = at_;
    at_ = std::min(LENGTH, at_ + dt);
    auto arc = [](float u) { return 4 * u * (1 - u); };
    if (at_ < UP) {
        const float u = at_ / UP;
        height_ = arc(u);
        angle_ = turns_ * PI * (u + .1f * sinf(u * PI)) - .3f * u;  // fast off the thumb
        twist_ = .45f * sinf(u * PI) * (turns_ & 1 ? 1 : -1);
    } else if (flying()) {
        const bool last = at_ >= UP + SECOND;
        const float u = last ? (at_ - UP - SECOND) / THIRD : (at_ - UP) / SECOND;
        height_ = arc(u) * (last ? .04f : .16f);
        angle_ = turns_ * PI + (last ? .16f * (1 - u) : -.3f + .46f * u);
        twist_ = (last ? -.05f : .12f) * sinf(u * PI);
    } else {  // home
        height_ = angle_ = twist_ = 0;
        from_ = heads_;
        return true;
    }
    return (before < UP && at_ >= UP) || (before < UP + SECOND && at_ >= UP + SECOND);
}

bool Coin::engrave(int rows)
{
    for (; rows > 0 && row_ < SIZE * 2; --rows, ++row_) {
        int8_t* p = face_ + row_ * SIZE * 3;
        const float y = (row_ % SIZE + .5f) * 2 / SIZE - 1;
        float left = 0;
        for (int i = 0; i < SIZE; ++i, p += 3) {
            const float x = (i + .5f) * 2 / SIZE - 1;
            if (x * x + y * y > 1.06f) { left = above_[i] = 0; continue; }
            const Spot s = side(row_ < SIZE, x, y);
            p[0] = std::clamp((s.high - left) * 420, -127.f, 127.f);
            p[1] = std::clamp((s.high - above_[i]) * 420, -127.f, 127.f);
            p[2] = s.glow > .02f ? std::max<int>(1, s.glow * 127) : x * x + y * y > .757f || (!s.finish && s.high > .62f) ? -ANODISED : -s.finish;
            left = above_[i] = s.high;
        }
    }
    return row_ < SIZE * 2;
}

void Coin::draw(uint16_t* panel, int way, float cx, float cy, float r, bool heads, float angle, float twist, float shine, float light) const
{
    const Pen pen{panel, way, 0, 0, way ? PW : PH, way ? PH : PW};
    const float c = std::max(.02f, fabsf(cosf(angle))), lean = sinf(angle) * (cosf(angle) < 0 ? -1 : 1), half = .075f * fabsf(lean), tip = lean > 0 ? half : -half;
    const float ct = cosf(twist), st = sinf(twist);
    const int8_t* tex = face_ + (heads ? 0 : SIZE * SIZE * 3);
    const uint32_t neon = LIGHT[heads];
    const uint32_t (&tone)[FINISHES][64] = metal().of;
    const int R = static_cast<int>(r * 1.06f) + 2;
    static constexpr uint8_t DITHER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    // Along a row everything but the rim moves in equal steps, so whole numbers do: 1/65536 of a dot, 1/256 of a tone
    constexpr float FINE = 65536;
    const float across = 1 / r, tu = (ct * ct + st * st / c) * across, tv = (ct * st - st * ct / c) * across;  // one dot to the right, on the picture
    const int du = tu * SIZE / 2 * FINE, dv = tv * SIZE / 2 * FINE, dk = -tv * 7 * 256, db = (tu + tv * .5f) * 1024;
    const int stride = way == 0 ? 1 : way == 1 ? -PW : PW, base = (17 + 15 * light) * 256, bandAt = (shine * 5 - 2.5f) * 1024;
    const uint32_t bright = mix(neon, 0xF0F0F0, .25f);
    const float slack = 3 / (r * c);  // more than a dot outside
    const float deep = -4.5f / r;  // farther in than this there is no rim to see
    auto dotted = [&](uint32_t col, uint32_t d) { return to565(((col >> 16) + d / 2) << 16 | ((col >> 8 & 255) + d / 4) << 8 | ((col & 255) + d / 2)); };
    auto metalAt = [&](const int8_t* p, int k, int band) {
        k -= p[0] * 41 + p[1] * 61;
        const int off = abs(band - bandAt);
        if (off < 225) k += (225 - off) * 23;
        const uint32_t col = tone[p[2] < 0 ? -p[2] : 0][std::clamp(k >> 8, 0, 63)];
        return p[2] <= 0 ? col : p[2] > 110 ? bright : mix(col, bright, p[2] / 127.f);
    };
    for (int j = -R; j <= R; ++j) {
        const float py = j / r;
        for (int i = -R; i <= R; ++i) {
            const float px = i / r, u = px * ct + py * st, v = py * ct - px * st, w = v - tip, q = w / c, f = u * u + q * q - 1;
            const float tx = u * ct - q * st, ty = u * st + q * ct;
            if (fabsf(u) > 1.03f || fabsf(v) > c + half + .03f) continue;
            if (f < deep) {  // the face, until its rim comes near again
                int a = (tx + 1) * SIZE / 2 * FINE, b = (ty + 1) * SIZE / 2 * FINE, k = base - ty * 7 * 256, band = (tx + ty * .5f) * 1024;
                // The row leaves the face where f reaches deep: the far root of a parabola
                const float A = (ct * ct + st * st / (c * c)) * across * across, B = 2 * (u * ct - q * st / c) * across, C = f - deep;
                const int run = std::max(1, static_cast<int>((-B + sqrtf(std::max(0.f, B * B - 4 * A * C))) / (2 * A)));
                const int x = static_cast<int>(cx) + i, y = static_cast<int>(cy) + j;
                const int skip = std::max(0, -x), end = std::min(run, pen.cols - x);
                if (y >= 0 && y < pen.rows && skip < end) {
                    a += du * skip; b += dv * skip; k += dk * skip; band += db * skip;
                    uint16_t* to = pen.at(x + skip, y);
                    for (int n = skip; n < end; ++n, a += du, b += dv, k += dk, band += db, to += stride)
                        *to = __builtin_bswap16(dotted(metalAt(tex + ((b >> 16) * SIZE + (a >> 16)) * 3, k, band), DITHER[j & 3][(i + n) & 3]));
                }
                i += run - 1;
                continue;
            }
            auto inside = [&](float w) {  // dots to the rim of an end
                const float q = w / c, f = u * u + q * q - 1, g = 2 * sqrtf(u * u + q * q / (c * c)) + 1e-4f;
                return -f / g * r;
            };
            const float far = (v + tip) / c;
            if (f > slack && u * u + far * far - 1 > slack && (fabsf(v) >= half || fabsf(u) > 1.02f)) continue;  // nothing here
            const float front = inside(w);
            const float cover = front >= .5f ? 1 : std::clamp(std::max({front, inside(v + tip), fabsf(v) < half ? (1 - fabsf(u)) * r : -9.f}) + .5f, 0.f, 1.f);
            if (cover <= .03f) continue;
            auto edge = [&] {  // coined all around, with a line of light in the middle
                const float rim = c * sqrtf(std::max(0.f, 1 - u * u)), at = half > .004f ? std::clamp((v - (tip > 0 ? -rim : rim)) / half, -1.f, 1.f) : 0;
                const auto& e = edges()[std::clamp(static_cast<int>((u + 1) * 128), 0, 255)];
                return mix(tone[1][e], neon, .85f * std::clamp(1.4f - fabsf(at) * 4, 0.f, 1.f));
            };
            uint32_t color;
            if (front > -.5f) {
                const int a = std::clamp(static_cast<int>((tx + 1) * SIZE / 2), 0, SIZE - 1), b = std::clamp(static_cast<int>((ty + 1) * SIZE / 2), 0, SIZE - 1);
                color = metalAt(tex + (b * SIZE + a) * 3, base - ty * 7 * 256, (tx + ty * .5f) * 1024);
                if (front < .5f && half > .01f) color = mix(edge(), color, front + .5f);
            } else color = edge();
            pen.dot(static_cast<int>(cx) + i, static_cast<int>(cy) + j, dotted(color, DITHER[j & 3][i & 3]), static_cast<int>(cover * 32));
        }
    }
}
}  // namespace city
