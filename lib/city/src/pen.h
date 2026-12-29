#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>

#include "city.h"
#include "strokes.h"

// For the files of this library only: draws into the panel from picture coordinates.
namespace city {
constexpr int PW = 480, PH = 320;  // the panel, lying down
constexpr uint32_t CYAN = 0x00E5FF, MAGENTA = 0xFF2E88, YELLOW = 0xFCEE0A;

inline uint32_t hash(uint32_t n) { n = (n ^ 61) ^ (n >> 16); n *= 9; n ^= n >> 4; n *= 0x27d4eb2d; return n ^ n >> 15; }
inline float rnd(uint32_t n) { return (hash(n) & 0xFFFF) / 65536.f; }
inline float frac(float v) { return v - floorf(v); }
inline uint16_t to565(uint32_t c) { return ((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F); }
inline uint32_t mix(uint32_t a, uint32_t b, float t)
{
    const int k = std::clamp(static_cast<int>(t * 256), 0, 256);
    const uint32_t rb = ((a & 0xFF00FF) * (256 - k) + (b & 0xFF00FF) * k) >> 8, g = ((a & 0xFF00) * (256 - k) + (b & 0xFF00) * k) >> 8;
    return (rb & 0xFF00FF) | (g & 0xFF00);
}

// The roofs of the near houses: from column x on, everything below row y is in front of what flies or rides past
constexpr struct { int16_t x, y; } ROOFS[] = {{0, 262}, {24, 251}, {52, 236}, {58, 222}, {67, 236}, {73, 251}, {97, 268}, {103, 300}, {193, 288}, {204, 222}, {323, 288}, {345, 262}, {376, 292}, {388, 275}, {456, 264}, {W, 0}};

struct Sprite { int w, h; const uint16_t* color; const uint8_t* alpha; };
constexpr int VIEWS = 9, TURN = 80;  // the courier is drawn from the front to that many degrees aside, in equal steps
enum { SHELL, CLAW, UPPER, LOWER, CAR, VAN, NOSE, KOI, WAGON, ENGINE, BOX, BOX2, BOX3, TANK, REACTOR, BULLET, BULLET_WAGON, DECKER, DECKER_WAGON, TRAM, CART, HEAD, COAT = HEAD + VIEWS, BOOT = COAT + VIEWS, ARM = BOOT + VIEWS };
inline Sprite sprite(const uint8_t* p, int i)
{
    for (;; --i) {
        const auto* size = reinterpret_cast<const uint16_t*>(p);
        const int n = size[0] * size[1];
        if (!i) return {size[0], size[1], size + 2, p + 4 + n * 2};
        p += (4 + n * 3 + 3) / 4 * 4;
    }
}

struct Pen {
    uint16_t* panel;
    int way, left, top, rows, cols;  // what part of the picture is seen

    uint16_t* at(int x, int y) const
    {
        x -= left; y -= top;
        if (x < 0 || y < 0 || x >= cols || y >= rows) return nullptr;
        return way == 0 ? panel + y * PW + x : way == 1 ? panel + (PH - 1 - x) * PW + y : panel + x * PW + PW - 1 - y;
    }
    // layer 9 is in front of everything; the rest is behind the houses
    bool hidden(int x, int y, int layer) const
    {
        if (layer == 9 || y < 222) return false;
        int i = 0;
        while (x >= ROOFS[i + 1].x) ++i;
        return y >= ROOFS[i].y;
    }
    void dot(int x, int y, uint16_t c, int k = 32, int layer = 9) const  // k: 0..32
    {
        uint16_t* p = at(x, y);
        if (!p || hidden(x, y, layer)) return;
        if (k >= 32) { *p = __builtin_bswap16(c); return; }
        const uint16_t bg = __builtin_bswap16(*p);
        uint32_t b = (bg | bg << 16) & 0x07E0F81F;
        const uint32_t f = (c | c << 16) & 0x07E0F81F;
        b = (b + (((f - b) * k) >> 5)) & 0x07E0F81F;
        *p = __builtin_bswap16(static_cast<uint16_t>(b | b >> 16));
    }
    void glow(int x, int y, uint16_t c, int k, int layer = 9) const  // adds light. k: 0..32
    {
        uint16_t* p = at(x, y);
        if (!p || hidden(x, y, layer)) return;
        const uint16_t bg = __builtin_bswap16(*p);
        const int r = std::min(31, (bg >> 11) + ((c >> 11) * k >> 5)), g = std::min(63, (bg >> 5 & 63) + ((c >> 5 & 63) * k >> 5)), b = std::min(31, (bg & 31) + ((c & 31) * k >> 5));
        *p = __builtin_bswap16(static_cast<uint16_t>(r << 11 | g << 5 | b));
    }
    void box(int x, int y, int w, int h, uint32_t rgb, int k = 32, int layer = 9) const { const uint16_t c = to565(rgb); for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) dot(i, j, c, k, layer); }
    void beam(int x, int y, int w, int h, uint32_t rgb, int k, int layer = 9) const { const uint16_t c = to565(rgb); for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) glow(i, j, c, k, layer); }
    // flip: looks the other way. small: every second dot
    void stamp(const Sprite& s, int x, int y, bool flip, bool small, int k = 32, int layer = 9) const
    {
        const int step = small ? 2 : 1;
        for (int v = 0; v < s.h; v += step)
            for (int u = 0; u < s.w; u += step) {
                const int i = v * s.w + (flip ? s.w - 1 - u : u);
                if (const int a = s.alpha[i] * k >> 8) dot(x + u / step, y + v / step, s.color[i], a >= 30 ? 32 : a, layer);
            }
    }
    void halo(int cx, int cy, int r, uint32_t rgb, int k, int layer = 9) const
    {
        const uint16_t c = to565(rgb);
        for (int y = -r; y <= r; ++y) for (int x = -r; x <= r; ++x) { const int d = x * x + y * y; if (d < r * r) glow(cx + x, cy + y, c, k * (r * r - d) / (r * r), layer); }
    }
    void line(float x0, float y0, float x1, float y1, int wide, uint32_t rgb, int k = 32) const
    {
        const int n = std::max({1, static_cast<int>(fabsf(x1 - x0)), static_cast<int>(fabsf(y1 - y0))});
        const uint16_t c = to565(rgb);
        for (int i = 0; i <= n; ++i) {
            const int x = lroundf(x0 + (x1 - x0) * i / n), y = lroundf(y0 + (y1 - y0) * i / n);
            for (int v = 0; v < wide; ++v) for (int u = 0; u < wide; ++u) dot(x + u, y + v, c, k);
        }
    }
    static float wide(const char* s, float size) { float w = 0; for (; *s; ++s) w += size * (*s == ' ' ? 3 : strchr("I:!.", *s) ? 2.6f : 5.6f); return w - size * 1.6f; }
    void word(const char* s, float cx, float y, float size, uint32_t rgb) const
    {
        float x = cx - wide(s, size) / 2;
        for (int pass = 0; pass < 2; ++pass) {  // first its glow, then the tube
            float at = x;
            for (const char* q = s; *q; ++q) {
                const char ch = *q >= 'a' && *q <= 'z' ? *q - 32 : *q;
                if (ch == ' ') { at += size * 3; continue; }
                const bool slim = strchr("I:!.", ch);
                const float ox = at - (slim ? 1.5f * size : 0);
                float px = 0, py = 0;
                bool have = false;
                for (const char* p = strokes(ch); *p; ++p) {
                    if (*p == '/') { have = false; continue; }
                    if (*p == ' ') continue;
                    const float nx = ox + (p[0] - '0') * size, ny = y + (p[1] - '0') * size;
                    if (have) pass ? line(px, py, nx, ny, 1, mix(rgb, 0xFFFFFF, .45f)) : line(px - 1, py - 1, nx - 1, ny - 1, 3, rgb, 11);
                    px = nx; py = ny; have = true; ++p;
                }
                at += size * (slim ? 2.6f : 5.6f);
            }
        }
    }
};

}  // namespace city
