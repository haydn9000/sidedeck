#include "neon.h"

#include <cstdlib>
#include <initializer_list>

#include "pen.h"
#include "shapes.h"

namespace neon {
namespace {
using city::hash;
using city::mix;
using city::rnd;
using city::to565;

// Not copied into every shape that uses them
[[gnu::noinline]] float disc(float x, float y, float r) { return city::disc(x, y, r); }
[[gnu::noinline]] float slab(float x, float y, float w, float h, float round) { return city::slab(x, y, w, h, round); }
[[gnu::noinline]] float stick(float x, float y, float ax, float ay, float bx, float by, float r) { return city::stick(x, y, ax, ay, bx, by, r); }

struct P { float x, y; };
// Distance to a shape without dents, corners clockwise as seen with y going up
[[gnu::noinline]] float hull(float x, float y, std::initializer_list<P> c)
{
    float d = -1e9f;
    const P* a = c.end() - 1;
    for (const P& b : c) {
        const float dx = b.x - a->x, dy = b.y - a->y;
        d = std::max(d, ((x - a->x) * -dy + (y - a->y) * dx) / sqrtf(dx * dx + dy * dy));
        a = &b;
    }
    return d;
}

// Any function of a place, without a copy of the code that calls it for each: there are 150 shapes in here
template <class R> struct At {
    const void* f;
    R (*call)(const void*, float, float);
    template <class F> At(const F& g) : f(&g), call([](const void* p, float x, float y) -> R { return (*static_cast<const F*>(p))(x, y); }) {}
    R operator()(float x, float y) const { return call(f, x, y); }
};
using Shape = const At<float>&;    // distance to its outline
using Color = const At<uint32_t>&;

// A picture being painted, layer over layer. x is 0 in its middle, y goes up from its ground line
class Easel {
public:
    Easel(int w, int h, int ground) : w_(w), h_(h), ground_(ground), px_(static_cast<Px*>(calloc(w * h, sizeof(Px)))) {}
    ~Easel() { free(px_); }
    // What follows is seen turned: squeezed by thin, moved by dx, and further by lean for every dot above y0
    void bend(float thin = 1, float dx = 0, float lean = 0, float y0 = 0) { thin_ = thin; dx_ = dx; lean_ = lean; y0_ = y0; }
    void put(Shape flat, Color paint, float strength = 1, float soft = 1)  // soft: how wide its edge is
    {
        auto across = [this](float x, float y) { return (x - dx_ - lean_ * std::max(0.f, y - y0_)) / thin_; };
        auto shape = [&](float x, float y) { return flat(across(x, y), y); };
        auto color = [&](float x, float y) { return paint(across(x, y), y); };
        // Squares of 8 dots that are far from the shape are skipped: most are
        if (px_) for (int v = 0; v < h_; v += 8) for (int u = 0; u < w_; u += 8)
            if (shape(u + 4 - w_ * .5f, ground_ - v - 4) < soft * .5f + 9) square(shape, color, strength, soft, u, v);
    }
    void square(Shape shape, Color color, float strength, float soft, int u, int v)
    {
        for (int j = v; j < std::min(h_, v + 8); ++j) for (int i = u; i < std::min(w_, u + 8); ++i) {
            const float x = i + .5f - w_ * .5f, y = ground_ - j - .5f, k = std::clamp(.5f - shape(x, y) / soft, 0.f, 1.f) * strength;
            if (k < .004f) continue;
            const uint32_t c = color(x, y);
            Px& p = px_[j * w_ + i];
            const float a = k + p.a * (1 - k), n = k / a;
            p.r += ((c >> 16) - p.r) * n; p.g += ((c >> 8 & 255) - p.g) * n; p.b += ((c & 255) - p.b) * n;
            p.a = a;
        }
    }
    void flat(Shape shape, uint32_t c, float strength = 1, float soft = 1) { put(shape, [c](float, float) { return c; }, strength, soft); }
    void tall(Shape shape, uint32_t low, uint32_t high, float y0, float y1) { put(shape, [=](float, float y) { return mix(low, high, std::clamp((y - y0) / (y1 - y0), 0.f, 1.f)); }); }
    // A tube of light: its glow, then the tube, then its white core
    void tube(Shape shape, uint32_t c, float glow = 7)
    {
        put([&](float x, float y) { return shape(x, y) - glow * .5f; }, [c](float, float) { return c; }, .5f, glow);
        flat(shape, c);
        flat([&](float x, float y) { return shape(x, y) + 1.1f; }, mix(c, 0xFFFFFF, .75f));
    }
    void save(Set& s, bool turned, void* (*take)(size_t)) const
    {
        s.turned = turned;
        for (int m = 0; m < SIZES && px_; ++m) {
            const int k = 1 << m, w = std::max(1, w_ / k), h = std::max(1, h_ / k);
            Art& a = s.size[m];
            const int across = turned ? h : w, rows = turned ? w : h;
            a.color = static_cast<uint16_t*>(take(w * h * 3 + rows * 2));
            if (!a.color) return;
            a.w = w; a.h = h;
            a.alpha = reinterpret_cast<uint8_t*>(a.color + w * h);
            a.ends = a.alpha + w * h;
            for (int i = 0; i < rows; ++i) { a.ends[i * 2] = 255; a.ends[i * 2 + 1] = 0; }
            for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) {
                float r = 0, g = 0, b = 0, sum = 0;
                for (int v = 0; v < k; ++v) for (int u = 0; u < k; ++u) { const Px& p = px_[(j * k + v) * w_ + i * k + u]; r += p.r * p.a; g += p.g * p.a; b += p.b * p.a; sum += p.a; }
                const float n = sum > 0 ? 1 / sum : 0;
                const int row = turned ? i : j, col = turned ? j : i, at = row * across + col;
                a.color[at] = to565(static_cast<uint32_t>(r * n) << 16 | static_cast<uint32_t>(g * n) << 8 | static_cast<uint32_t>(b * n));
                a.alpha[at] = std::min(255.f, 255 * sum / (k * k));
                if (a.alpha[at] > 3) { a.ends[row * 2] = std::min<int>(a.ends[row * 2], col); a.ends[row * 2 + 1] = std::max<int>(a.ends[row * 2 + 1], col); }
            }
        }
    }

private:
    struct Px { float r, g, b, a; };
    int w_, h_, ground_;
    float thin_ = 1, dx_ = 0, lean_ = 0, y0_ = 0;
    Px* px_;
};

// ---- Neon Drive: seen from behind, 128 dots wide ----
void ground(Easel& e, uint32_t glow)
{
    e.flat([](float x, float y) { return disc(x / 9, y - 1, 7.4f) ; }, 0x000006, .8f, 6);
    e.flat([](float x, float y) { return disc(x / 9, (y + 1) * 1.2f, 6.6f); }, glow, .5f, 9);
}
void wheels(Easel& e, float at, float wide)
{
    e.tall([=](float x, float y) { return slab(fabsf(x) - at, y - 10, wide, 10, 3); }, 0x020308, 0x1A1E30, 0, 20);
    e.flat([=](float x, float y) { return slab(fabsf(x) - at, y - 6, wide - 3, .6f, .5f); }, 0x39405E);
    e.flat([=](float x, float y) { return slab(fabsf(x) - at, y - 10, wide - 3, .6f, .5f); }, 0x39405E);
}

// Four corners in any direction around
struct Quad {
    P p[4];
    Quad(P a, P b, P c, P d) : p{a, b, c, d}
    {
        float area = 0;
        for (int i = 0; i < 4; ++i) area += p[i].x * p[(i + 1) % 4].y - p[(i + 1) % 4].x * p[i].y;
        if (area > 0) std::swap(p[1], p[3]);
    }
    float operator()(float x, float y) const { return hull(x, y, {p[0], p[1], p[2], p[3]}); }
};

// Ours. turn: 0 straight, 1 to 4 with the nose more and more to the left, so that its left side shows
void coupe(Easel& e, int turn)
{
    // A place on the car, seen from behind and a little above: x to the right, y up, z from the tail to the nose
    const float a = turn * .085f, c = cosf(a), s = sinf(a);
    auto at = [=](float x, float y, float z) {
        const float across = x * c - (z - 100) * s, deep = x * s + (z - 100) * c + 100, k = 430 / (430 + deep);
        return P{across * k, 62 - (62 - y) * k};
    };
    const P left = at(-60, 20, 0), right = at(60, 20, 0), base = at(0, 38, 20), top = at(0, 58, 85);
    const float thin = turn ? (right.x - left.x) / 120 : 1, back = turn ? (left.x + right.x) / 2 : 0, roof = turn ? (top.x - base.x) / 23 : 0;
    e.bend(1, back * .3f);
    ground(e, 0x00D8FF);
    e.bend();
    if (turn) {
        const float edge = back - 46 * thin, brow = back - 28 * thin + roof * 22;  // where the cabin's own picture has its left corners
        auto wheel = [&](float z) {
            const P m = at(-59, 11, z);
            const float h = 11 * 430 / (430 + z), w = 1.6f + h * s;
            e.flat([=](float x, float y) { return hypotf((x - m.x) / w, (y - m.y) / h) * w - w; }, 0x020308);
            e.flat([=](float x, float y) { return fabsf(hypotf((x - m.x) / w, (y - m.y) / h) * w - w * .6f) - .7f; }, 0x5A7C90);
        };
        // The nose and the hood
        e.tall(Quad(at(-52, 36, 150), at(52, 36, 150), at(50, 21, 285), at(-50, 21, 285)), 0x2CC4DA, 0x0E6C84, 34, 56);
        // The flank, darker towards the road, and the light along its shoulder
        e.tall(Quad(at(-63, 7, 0), at(-63, 31, 0), at(-58, 20, 288), at(-56, 8, 288)), 0x03141F, 0x1CA0B6, 10, 40);
        e.tall(Quad(at(-63, 30, 0), at(-54, 38, 0), at(-50, 23, 286), at(-58, 19, 288)), 0x1C98B0, 0x8AF6FF, 28, 48);
        const P s0 = at(-64, 19, 74), s1 = at(-63, 16, 200);
        e.tube([=](float x, float y) { return stick(x, y, s0.x, s0.y, s1.x, s1.y, .8f); }, 0xFF2E88, 5);
        wheel(232);
        wheel(46);
        // The cabin: windscreen, roof, side window with its pillars
        const P r0 = at(-28, 59, 150), r1 = at(28, 59, 150), w0 = at(-46, 36, 215), w1 = at(46, 36, 215), k0{edge, 38}, k1{brow, 60};
        e.tall(Quad(w0, w1, r1, r0), 0x0A1C34, 0x3C7CB4, 40, 66);
        e.tall(Quad(k0, k1, r0, w0), 0x0A5F78, 0x8AF6FF, 38, 64);
        auto in = [&](const P& p) { const float mx = (k0.x + k1.x + r0.x + w0.x) / 4, my = (k0.y + k1.y + r0.y + w0.y) / 4; return P{p.x + (mx - p.x) * .2f, p.y + (my - p.y) * .2f}; };
        e.tall(Quad(in(k0), in(k1), in(r0), in(w0)), 0x060A1C, 0x4A4CA0, 40, 62);
    }
    auto body = [&] { e.bend(thin, back); };
    auto cabin = [&] { e.bend(thin, back, roof, 38); };
    body();
    wheels(e, 49, 11);
    e.tall([](float x, float y) { return hull(x, y, {{-46, 5}, {-62, 14}, {-64, 27}, {-54, 38}, {54, 38}, {64, 27}, {62, 14}, {46, 5}}); }, 0x06243A, 0x35E6F2, 6, 40);
    cabin();
    e.tall([](float x, float y) { return hull(x, y, {{-46, 36}, {-31, 58}, {-24, 61}, {24, 61}, {31, 58}, {46, 36}}); }, 0x0A5F78, 0x8AF6FF, 36, 61);
    // The rear window: evening sky in it, behind slats
    auto window = [](float x, float y) { return hull(x, y, {{-37, 39}, {-26, 56}, {26, 56}, {37, 39}}); };
    e.tall(window, 0x050A1C, 0x5A3C9C, 39, 58);
    e.flat([&](float x, float y) { return std::max(window(x, y), fabsf(x + y * .7f - 40) - 5); }, 0xC8E8FF, .35f, 2);
    for (int i = 0; i < 4; ++i) e.flat([=](float x, float y) { return std::max(window(x, y), fabsf(y - 41 - i * 4) - .5f); }, 0x020612, .8f);
    e.flat([](float x, float y) { return slab(x, y - 60, 24, .6f, .5f); }, 0xE8FFFF);
    // Light on its shoulders
    body();
    e.flat([](float x, float y) { return stick(fabsf(x), y, 40, 37.4f, 54, 36.8f, .6f); }, 0xF0FFFF, .9f);
    e.flat([](float x, float y) { return stick(fabsf(x), y, 55, 36, 63, 27, .7f); }, 0xC0FBFF, .8f);
    // The wing on two posts
    e.flat([](float x, float y) { return slab(fabsf(x) - 34, y - 41, 2, 5, .5f); }, 0x04121E);
    e.tall([](float x, float y) { return hull(x, y, {{-61, 43}, {-58, 48}, {58, 48}, {61, 43}}); }, 0x062A40, 0x2CC4DA, 43, 48);
    e.flat([](float x, float y) { return slab(x, y - 47.4f, 58, .6f, .5f); }, 0xD8FFFF);
    e.flat([](float x, float y) { return slab(fabsf(x) - 61, y - 45, 1.5f, 6, 1); }, 0xFF2E88);
    // Lights: one line from side to side, two blocks at its ends
    e.flat([](float x, float y) { return slab(x, y - 27, 58, 5.5f, 3); }, 0x03101C);
    e.tube([](float x, float y) { return slab(x, y - 27, 54, 1.7f, 1.5f); }, 0xFF2440, 12);
    e.tube([](float x, float y) { return hull(fabsf(x), y, {{38, 24}, {42, 30.5f}, {57, 30.5f}, {55, 24}}); }, 0xFF2440, 9);
    // Below: grille, plate, pipes
    e.tall([](float x, float y) { return hull(x, y, {{-30, 5}, {-37, 19}, {37, 19}, {30, 5}}); }, 0x010307, 0x0A1A2A, 5, 19);
    for (int i = -3; i <= 3; ++i) e.flat([=](float x, float y) { return stick(x, y, i * 7, 6, i * 8.f, 12, .5f); }, 0x2C6A80);
    e.tube([](float x, float y) { return slab(x, y - 16, 11, 2.4f, 1); }, 0x9CF6FF, 5);
    e.flat([](float x, float y) { return disc(fabsf(x) - 22, y - 12, 4.6f); }, 0x5A7C90);
    e.put([](float x, float y) { return disc(fabsf(x) - 22, y - 12, 3.4f); }, [](float x, float y) { return mix(0xFFF0C0, 0xFF5A1E, disc(fabsf(x) - 22, y - 12, 0) / 3.4f); });
    e.flat([](float x, float y) { return stick(fabsf(x), y, 44, 14, 60, 18, .7f); }, 0x00E5FF);
    e.bend();
}

void sedan(Easel& e)
{
    ground(e, 0xFFB020);
    wheels(e, 48, 10);
    e.tall([](float x, float y) { return hull(x, y, {{-56, 6}, {-61, 14}, {-61, 34}, {-54, 42}, {54, 42}, {61, 34}, {61, 14}, {56, 6}}); }, 0x4A2206, 0xFFD534, 6, 42);
    e.tall([](float x, float y) { return hull(x, y, {{-48, 40}, {-36, 64}, {-30, 67}, {30, 67}, {36, 64}, {48, 40}}); }, 0x9A5A08, 0xFFE884, 40, 67);
    auto window = [](float x, float y) { return hull(x, y, {{-40, 44}, {-31, 62}, {31, 62}, {40, 44}}); };
    e.tall(window, 0x070A1C, 0x3C5C9C, 44, 62);
    e.flat([&](float x, float y) { return std::max(window(x, y), fabsf(x - y * .8f + 48) - 6); }, 0xD8F0FF, .3f, 2);
    e.flat([](float x, float y) { return slab(fabsf(x) - 16, y - 48, 7, 5, 3); }, 0x04060E, .85f);  // seats
    e.flat([](float x, float y) { return slab(x, y - 41.6f, 53, .6f, .5f); }, 0xFFF8C8);
    e.flat([](float x, float y) { return slab(x, y - 71, 17, 4.5f, 2); }, 0x20140A);
    e.tube([](float x, float y) { return slab(x, y - 71, 14, 2.4f, 1); }, 0x39FF9C, 8);
    for (int i = -6; i < 6; ++i) e.flat([=](float x, float y) { return slab(x - i * 9 - (4.5f), y - 21 - (i & 1) * 3, 4.5f, 1.5f, 0); }, 0x14100A, .85f);
    e.flat([](float x, float y) { return slab(fabsf(x) - 47, y - 31, 12, 5.5f, 2); }, 0x1A0606);
    e.tube([](float x, float y) { return slab(fabsf(x) - 52, y - 31, 5, 3.4f, 1.5f); }, 0xFF2A2A, 11);
    e.tube([](float x, float y) { return slab(fabsf(x) - 41, y - 31, 3, 3.4f, 1.5f); }, 0xFF8A1E, 6);
    e.flat([](float x, float y) { return slab(x, y - 31, 14, 4, 1); }, 0x0A0C14);
    e.flat([](float x, float y) { return slab(x, y - 31, 12, 2.4f, .5f); }, 0xE8F0FF, .8f);
    e.tall([](float x, float y) { return slab(x, y - 11, 56, 4.5f, 2); }, 0x05060C, 0x2A2C3C, 6, 15);
}

void wedge(Easel& e)
{
    ground(e, 0xB04CFF);
    wheels(e, 48, 12);
    e.tall([](float x, float y) { return hull(x, y, {{-50, 5}, {-63, 12}, {-63, 24}, {-44, 37}, {44, 37}, {63, 24}, {63, 12}, {50, 5}}); }, 0x1A0A3C, 0xB46CFF, 6, 38);
    e.tall([](float x, float y) { return hull(x, y, {{-42, 35}, {-22, 52}, {22, 52}, {42, 35}}); }, 0x42208C, 0xD8B0FF, 35, 52);
    e.tall([](float x, float y) { return hull(x, y, {{-31, 37}, {-18, 49}, {18, 49}, {31, 37}}); }, 0x04040F, 0x7A3C9C, 37, 50);
    e.flat([](float x, float y) { return hull(x, y, {{-4, 34}, {-2, 58}, {2, 58}, {4, 34}}); }, 0x2A1460);  // a fin
    e.tube([](float x, float y) { return stick(x, y, 0, 37, 0, 57, 1); }, 0xFF4FD8, 5);
    e.flat([](float x, float y) { return stick(fabsf(x), y, 44, 36.4f, 62, 24, .7f); }, 0xF0DCFF, .9f);
    e.flat([](float x, float y) { return hull(x, y, {{-60, 19}, {-50, 29}, {50, 29}, {60, 19}}); }, 0x08041A);
    for (const float at : {27.f, 42.f}) e.tube([=](float x, float y) { return fabsf(disc(fabsf(x) - at, y - 24, 4)) - 1.2f; }, 0xFF2A4C, 9);
    e.tube([](float x, float y) { return slab(x, y - 24, 18, .9f, .5f); }, 0xFF2A4C, 6);
    e.tall([](float x, float y) { return hull(x, y, {{-44, 4}, {-50, 15}, {50, 15}, {44, 4}}); }, 0x020208, 0x1C1238, 4, 15);
    for (const float at : {-10.f, 10.f}) e.tube([=](float x, float y) { return slab(x - at, y - 10, 6, 1.8f, 1.5f); }, 0x58A0FF, 7);
}

void hauler(Easel& e)
{
    ground(e, 0x2C80FF);
    wheels(e, 45, 14);
    e.tall([](float x, float y) { return slab(x, y - 53, 60, 45, 5); }, 0x0A1838, 0x3C78C8, 8, 98);
    e.flat([](float x, float y) { return fabsf(slab(x, y - 53, 59, 44, 5)) - .6f; }, 0x9CD0FF, .8f);
    for (const int s : {-1, 1}) {  // two doors
        e.tall([=](float x, float y) { return slab(x - s * 27, y - 57, 24, 32, 3); }, 0x12264E, 0x2C5698, 26, 88);
        e.flat([=](float x, float y) { return fabsf(slab(x - s * 27, y - 57, 24, 32, 3)) - .5f; }, 0x061028);
        e.flat([=](float x, float y) { return stick(x, y, s * 5, 36, s * 5, 76, 1); }, 0xB0C8E8);
        for (int i = 0; i < 3; ++i) e.flat([=](float x, float y) { return slab(x - s * 27, y - 34 - i * 4, 18, .7f, .5f); }, 0x08142C);
    }
    // A sign made of light over both doors
    e.flat([](float x, float y) { return slab(x, y - 65, 34, 15, 3); }, 0x050A1C, .9f);
    e.tube([](float x, float y) { return fabsf(slab(x, y - 65, 33, 14, 3)) - .8f; }, 0x22E0FF, 6);
    for (int i = 0; i < 3; ++i) e.tube([=](float x, float y) { const float at = -16.f + i * 13; return std::min(stick(x, y, at, 73, at + 7, 65, 1.3f), stick(x, y, at + 7, 65, at, 57, 1.3f)); }, 0xFF9A2C, 6);
    for (int i = -2; i <= 2; ++i) e.tube([=](float x, float y) { return slab(x - i * 20, y - 94, 4, 1.3f, 1); }, 0xFFB43C, 6);
    e.flat([](float x, float y) { return slab(x, y - 16, 61, 6, 2); }, 0x0A0E1C);
    e.put([](float x, float y) { return slab(x, y - 16, 36, 3.6f, .5f); }, [](float x, float y) { return static_cast<int>(floorf((x + y) / 7)) & 1 ? 0xFFD02Cu : 0x14100Au; });
    e.tube([](float x, float y) { return slab(fabsf(x) - 53, y - 17, 5, 3, 1); }, 0xFF2430, 12);
    e.tube([](float x, float y) { return slab(fabsf(x) - 56, y - 60, 1, 18, 1); }, 0xFF2430, 7);
}

void cell(Easel& e)  // 64x72
{
    auto hex = [](float x, float y, float r) { x = fabsf(x); y = fabsf(y); return std::max(x * .866f + y * .5f, y) - r; };
    e.flat([](float x, float y) { return disc(x / 4, y - 3, 4); }, 0x39FF88, .6f, 6);
    e.flat([=](float x, float y) { return hex(x, y - 40, 16); }, 0x39FF88, .5f, 24);
    e.tall([=](float x, float y) { return hex(x, y - 40, 19); }, 0x033A22, 0x7CFFC0, 20, 60);
    e.flat([=](float x, float y) { return hex(x, y - 40, 15); }, 0x04140E);
    e.tube([](float x, float y) { y -= 40; return std::max(disc(x, y, 12), std::min(hull(x, y, {{-7, -1}, {4, 12}, {1, -1}}), hull(x, y, {{-1, 1}, {7, 1}, {-4, -12}}))); }, 0x5CFFA8, 9);
    e.flat([=](float x, float y) { return std::max(fabsf(hex(x, y - 40, 18)) - .8f, 46 - y); }, 0xE8FFF4);
}

void lamp(Easel& e)  // 80x176, its arm to the right
{
    e.tall([](float x, float y) { return hull(x, y, {{-31, 0}, {-29, 150}, {-26, 150}, {-24, 0}}); }, 0x070A18, 0x39467C, 0, 150);
    e.flat([](float x, float y) { return stick(x, y, -25.5f, 10, -26.6f, 148, .5f); }, 0x8CA4FF, .8f);
    e.flat([](float x, float y) { return std::min(stick(x, y, -28, 148, -8, 162, 1.8f), stick(x, y, -8, 162, 22, 160, 1.8f)); }, 0x39467C);
    e.flat([](float x, float y) { return disc((x - 16) * .5f, y - 156, 4); }, 0xFFA84C, .7f, 16);
    e.tube([](float x, float y) { return slab(x - 16, y - 156, 13, 2, 1.5f); }, 0xFFC878, 9);
    for (const float y0 : {60.f, 70.f, 80.f}) e.tube([=](float x, float y) { return slab(x + 27.5f, y - y0, 2.6f, 1.4f, 1); }, 0x00E5FF, 6);
}

void sign(Easel& e, int kind)  // 128x144
{
    static constexpr uint32_t A[] = {0xFF2E88, 0x22E0FF, 0xFCEE0A}, B[] = {0x22E0FF, 0xFCEE0A, 0xFF5CF0};
    const uint32_t a = A[kind], b = B[kind];
    e.tall([](float x, float y) { return slab(fabsf(x) - 34, y - 24, 3, 25, 0); }, 0x05070F, 0x2A3460, 0, 48);
    e.flat([](float x, float y) { return std::min(stick(x, y, -34, 4, 34, 44, 1), stick(x, y, 34, 4, -34, 44, 1)); }, 0x222A50);
    e.tall([](float x, float y) { return slab(x, y - 90, 58, 46, 4); }, 0x080A1C, 0x1C2248, 44, 136);
    e.put([](float x, float y) { return slab(x, y - 90, 52, 40, 2); }, [=](float x, float y) { return mix(mix(0x05060F, a, .1f + .28f * (y - 50) / 80), b, .12f * (1 + sinf(x * .09f))); });
    auto in = [](float x, float y, float d) { return std::max(d, slab(x, y - 90, 50, 38, 2)); };
    if (kind == 0) {  // a sun over waves
        e.flat([](float x, float y) { return disc(x, y - 96, 24); }, b, .4f, 20);
        e.put([](float x, float y) { return std::max(disc(x, y - 96, 21), 86 - y); }, [](float, float y) { return mix(0xFF5A3C, 0xFFE47A, std::clamp((y - 86) / 30, 0.f, 1.f)); });
        for (int i = 0; i < 3; ++i) e.tube([=](float x, float y) { return in(x, y, (fabsf(y - 80 + i * 9 - 3 * sinf(x * .16f + i)) - 1.2f)); }, i & 1 ? a : b, 5);
    } else if (kind == 1) {  // rising bars
        for (int i = 0; i < 7; ++i) { const float h = 8 + 52 * rnd(i + 5); e.tube([=](float x, float y) { return slab(x + 39 - i * 13, y - 57 - h / 2, 3.4f, h / 2, 1); }, i % 3 == 2 ? b : a, 6); }
    } else {  // an eye
        auto eye = [](float x, float y) { return std::max(disc(x, y - 58, 47), disc(x, y - 122, 47)); };
        e.tube([=](float x, float y) { return fabsf(eye(x, y)) - 1.4f; }, a, 8);
        e.tube([](float x, float y) { return fabsf(disc(x, y - 90, 10)) - 2; }, b, 8);
        e.flat([](float x, float y) { return disc(x, y - 90, 4); }, 0xFFFFFF);
    }
    e.tube([](float x, float y) { return fabsf(slab(x, y - 90, 55, 43, 4)) - 1; }, a, 8);
}

void palm(Easel& e)  // 144x176: a tree of light
{
    for (int i = 0; i < 9; ++i) e.tube([=](float x, float y) { return slab(x - 10 * sinf(i * .16f) + 4, y - 6 - i * 13, 3.4f - i * .2f, 4, 1); }, mix(0xFF2E88, 0xB06CFF, i / 9.f), 5);
    for (int i = 0; i < 8; ++i) {
        const float a = 3.4f - i * .52f, len = 46 + 8 * rnd(i + 40), dx = cosf(a), dy = sinf(a);
        e.tube([=](float x, float y) {
            float d = 1e9f, px = 6, py = 122;
            for (int k = 1; k <= 4; ++k) { const float t = k / 4.f, nx = 6 + dx * len * t, ny = 122 + dy * len * .7f * t + 16 * t - 40 * t * t; d = std::min(d, stick(x, y, px, py, nx, ny, 2.4f - k * .35f)); px = nx; py = ny; }
            return d;
        }, i & 1 ? 0x22E0C8 : 0x39FF9C, 5);
    }
}

void gate(Easel& e)  // 256x128
{
    for (const int s : {-1, 1}) {
        e.tall([=](float x, float y) { return slab(x - s * 110, y - 54, 6, 55, 1); }, 0x070A1C, 0x3A4884, 0, 110);
        e.tube([=](float x, float y) { return stick(x, y, s * 104.5f, 4, s * 104.5f, 92, 1.1f); }, s < 0 ? 0x00E5FF : 0xFF2E88, 7);
    }
    e.tall([](float x, float y) { return hull(x, y, {{-118, 92}, {-110, 116}, {110, 116}, {118, 92}}); }, 0x0A0E24, 0x36447E, 92, 116);
    e.flat([](float x, float y) { return slab(x, y - 115.4f, 109, .6f, .5f); }, 0x9CB4FF);
    for (int i = -3; i <= 3; ++i) {  // arrows that point the way
        const uint32_t c = i == 0 ? 0xFCEE0A : i < 0 ? 0x00E5FF : 0xFF2E88;
        for (int k = 0; k < 2; ++k) e.tube([=](float x, float y) { const float at = i * 29.f; return std::min(stick(x, y, at - 7, 97 + k * 6, at, 102 + k * 6, 1.1f), stick(x, y, at, 102 + k * 6, at + 7, 97 + k * 6, 1.1f)); }, c, 5);
    }
}

// ---- Sky Raid: seen from above, as big as on the screen ----
void ship(Easel& e, float roll)  // 64x64. roll: 0, or leaning to the right
{
    const float thin = 1 - .26f * roll;
    auto at = [=](float x) { return x / thin; };
    const uint32_t left = mix(0x6C86E8, 0xE0E8FF, roll * .7f), right = mix(0x6C86E8, 0x1C2860, roll * .8f);
    auto side = [=](float x, float) { return x < 0 ? left : right; };
    e.flat([=](float x, float y) { return disc(fabsf(at(x)) - 7, y - 8, 4); }, 0x22D8FF, .7f, 12);
    e.put([=](float x, float y) { return hull(fabsf(at(x)), y, {{4, 17}, {5, 38}, {27, 20}, {29, 9}, {13, 13}}); }, [=](float x, float y) { return mix(side(x, y), 0x141C48, std::clamp((36 - y) / 32, 0.f, .85f)); });
    e.flat([=](float x, float y) { return stick(fabsf(at(x)), y, 7, 36.6f, 26.5f, 20, .7f); }, 0xF4F8FF, .95f);
    e.flat([=](float x, float y) { return stick(fabsf(at(x)), y, 9, 27, 21, 16.5f, .5f); }, 0x0A1030, .9f);
    e.tube([=](float x, float y) { return stick(fabsf(at(x)), y, 14, 14.8f, 27, 11, .9f); }, 0xFF2E88, 4);
    e.flat([=](float x, float y) { return slab(fabsf(at(x)) - 28, y - 20, 1.3f, 12, 1); }, 0xC8D4FF);  // guns
    e.tube([=](float x, float y) { return slab(fabsf(at(x)) - 28, y - 31, 1.1f, 1.6f, 1); }, 0x22E0FF, 4);
    e.tall([=](float x, float y) { return slab(fabsf(at(x)) - 7, y - 13, 3.8f, 8, 2); }, 0x0E1430, 0x7888C8, 5, 21);  // engines
    e.flat([=](float x, float y) { return slab(fabsf(at(x)) - 7, y - 5.6f, 2.8f, 1.2f, 1); }, 0xC8FBFF);
    e.put([=](float x, float y) { return hull(at(x), y, {{-5, 9}, {-7, 26}, {-1.6f, 60}, {1.6f, 60}, {7, 26}, {5, 9}}); }, [=](float x, float y) { return mix(side(x, y), 0xFFFFFF, std::clamp((y - 10) / 60 + (3 - fabsf(at(x))) * .06f, 0.f, 1.f)); });
    e.tall([=](float x, float y) { return hull(at(x), y, {{-3.4f, 24}, {-4, 33}, {-1, 43}, {1, 43}, {4, 33}, {3.4f, 24}}); }, 0x06225C, 0x2CE4FF, 24, 42);
    e.flat([=](float x, float y) { return stick(at(x), y, -1.4f, 32, -.6f, 39, .7f); }, 0xFFFFFF, .9f);
    e.flat([=](float x, float y) { return slab(at(x), y - 16, 1, 5, .8f); }, 0xFF2E88);
}

void flame(Easel& e)  // 16x32, hangs down from its top
{
    e.put([](float x, float y) { return fabsf(x) - 1 - y * .2f; }, [](float, float y) { return mix(0x0A3CFF, 0x4CE8FF, y / 28); }, .75f, 5);
    e.put([](float x, float y) { return std::max(fabsf(x) - (y - 9) * .15f, 9 - y); }, [](float, float) { return 0xF0FFFFu; }, 1, 2);
}

void scout(Easel& e)  // 48x48, its nose down
{
    e.flat([](float x, float y) { return disc(fabsf(x) - 5, y - 41, 2.4f); }, 0xFFD24C, .9f, 7);
    e.tall([](float x, float y) { return hull(fabsf(x), y, {{2, 21}, {2, 36}, {17, 44}, {20, 37}, {10, 24}}); }, 0x8A1838, 0xFF8C54, 20, 44);
    e.flat([](float x, float y) { return stick(fabsf(x), y, 19.4f, 37.4f, 8, 21.6f, .6f); }, 0xFFE0B8, .9f);
    e.tall([](float x, float y) { return hull(x, y, {{-1.4f, 4}, {-8, 27}, {-5, 41}, {5, 41}, {8, 27}, {1.4f, 4}}); }, 0xFFB484, 0x7A1430, 6, 40);
    e.flat([](float x, float y) { return slab(fabsf(x) - 13, y - 36, 1, 4, .5f); }, 0x3A0A1C);
    e.flat([](float x, float y) { return disc(x, (y - 26) * .7f, 5); }, 0x24060E);
    e.tube([](float x, float y) { return disc(x, (y - 26) * .7f, 3.3f); }, 0xFFD83C, 6);
}

void weaver(Easel& e, float turn)  // 48x48, three blades around an eye
{
    e.flat([](float x, float y) { return disc(x, y - 24, 14); }, 0x8A4CFF, .3f, 16);
    for (int i = 0; i < 3; ++i) {
        const float a = turn + i * 2.0944f, c = cosf(a), s = sinf(a);
        auto blade = [=](float x, float y) { y -= 24; const float u = x * c + y * s, v = y * c - x * s; return hull(u, v, {{5, -5}, {6, 5}, {15, 7}, {22, 1}, {16, -3}}); };
        e.put(blade, [=](float x, float y) { return mix(0x2C1068, 0xC89CFF, std::clamp(disc(x, y - 24, 4) / 18, 0.f, 1.f)); });
        e.tube([=](float x, float y) { return disc(x - c * 15 + s * 2, y - 24 - s * 15 - c * 2, 1.9f); }, 0xFF5CF0, 5);
    }
    e.tall([](float x, float y) { return disc(x, y - 24, 8.6f); }, 0x160838, 0x9C70F0, 15, 33);
    e.flat([](float x, float y) { return disc(x, y - 24, 5.8f); }, 0x04100C);
    e.tube([](float x, float y) { return disc(x, y - 24, 3.8f); }, 0x39FF88, 6);
}

void gunner(Easel& e)  // 56x48
{
    for (const int s : {-1, 1}) {
        e.tall([=](float x, float y) { return slab(x - s * 17, y - 15, 2.4f, 13, 1); }, 0xC8DCFF, 0x1C2C60, 2, 28);  // barrels
        e.tube([=](float x, float y) { return slab(x - s * 17, y - 3.6f, 1.8f, 1.4f, 1); }, 0xFF3C5C, 5);
        e.flat([=](float x, float y) { return disc(x - s * 11, y - 43, 2.5f); }, 0x58B8FF, .9f, 7);
    }
    e.tall([](float x, float y) { return hull(x, y, {{-19, 18}, {-26, 28}, {-22, 38}, {22, 38}, {26, 28}, {19, 18}}); }, 0x142C6C, 0x6CC0FF, 18, 38);
    e.flat([](float x, float y) { return slab(x, y - 37.4f, 21, .6f, .5f); }, 0xE8F6FF);
    e.flat([](float x, float y) { return std::min(stick(fabsf(x), y, 9, 19, 12, 37, .6f), slab(fabsf(x) - 19, y - 29, 4, .6f, .5f)); }, 0x08143C, .9f);
    e.tall([](float x, float y) { return hull(x, y, {{-4, 8}, {-9, 22}, {-8, 42}, {8, 42}, {9, 22}, {4, 8}}); }, 0xA8D4FF, 0x1C3478, 8, 42);
    e.tall([](float x, float y) { return hull(x, y, {{-2, 13}, {-5, 23}, {5, 23}, {2, 13}}); }, 0xFF6C7C, 0x3C0A1C, 12, 24);
    e.tube([](float x, float y) { return slab(x, y - 32, 4, 1.3f, 1); }, 0xFF3C5C, 5);
}

void tank(Easel& e)  // 80x72
{
    for (const int s : {-1, 1}) for (const float at : {14.f, 27.f}) e.flat([=](float x, float y) { return disc(x - s * at, y - 66, 3); }, 0xFF9A3C, .9f, 9);
    e.tall([](float x, float y) { return hull(x, y, {{-22, 12}, {-37, 30}, {-37, 50}, {-26, 64}, {26, 64}, {37, 50}, {37, 30}, {22, 12}}); }, 0x240C50, 0x9C5CE8, 12, 64);
    e.flat([](float x, float y) { return fabsf(hull(x, y, {{-21, 14}, {-35, 31}, {-35, 49}, {-25, 62}, {25, 62}, {35, 49}, {35, 31}, {21, 14}})) - .6f; }, 0xE0C0FF, .6f);
    for (const int s : {-1, 1}) {
        e.tall([=](float x, float y) { return slab(x - s * 27, y - 24, 3, 20, 1.5f); }, 0xE8D4FF, 0x2A1258, 4, 44);
        e.tube([=](float x, float y) { return slab(x - s * 27, y - 5.6f, 2.2f, 1.6f, 1); }, 0xFF4CB0, 6);
        e.tall([=](float x, float y) { return disc(x - s * 27, y - 40, 7.4f); }, 0x1A0A3C, 0xB88CFF, 32, 48);
        e.flat([=](float x, float y) { return disc(x - s * 27, y - 40, 4.4f); }, 0x140630);
        e.tube([=](float x, float y) { return slab(x - s * 27, y - 40, 2.6f, .9f, .8f); }, 0xFF4CB0, 5);
        for (int i = 0; i < 3; ++i) e.flat([=](float x, float y) { return slab(x - s * 16, y - 52 - i * 3.4f, 5, .9f, .5f); }, 0x140630);
    }
    e.tall([](float x, float y) { return hull(x, y, {{-7, 5}, {-14, 22}, {-14, 44}, {-8, 58}, {8, 58}, {14, 44}, {14, 22}, {7, 5}}); }, 0xD0A8FF, 0x341468, 5, 58);
    e.flat([](float x, float y) { return disc(x, y - 32, 11); }, 0x0C0418);
    e.tube([](float x, float y) { return fabsf(disc(x, y - 32, 9)) - 1; }, 0xFF9A3C, 6);
    e.tube([](float x, float y) { return disc(x, y - 32, 4.6f); }, 0xFFB45C, 8);
}

void small(Easel& e, Id id)
{
    if (id == SHOT) {  // 16x32
        e.put([](float x, float y) { return slab(x, y - 16, 1.4f, 10, 1.4f); }, [](float, float) { return 0x1CC8FFu; }, .8f, 7);
        e.flat([](float x, float y) { return slab(x, y - 17, 1.5f, 9, 1.4f); }, 0xF0FFFF);
    } else if (id == BOLT) {  // 24x24
        e.flat([](float x, float y) { return disc(x, y - 12, 7); }, 0xFF1E8C, .75f, 9);
        e.flat([](float x, float y) { return disc(x, y - 12, 5); }, 0xFF5CB4);
        e.flat([](float x, float y) { return disc(x, y - 12, 2.8f); }, 0xFFFFFF, 1, 2);
    } else if (id == GIFT) {  // 48x48
        auto hex = [](float x, float y, float r) { x = fabsf(x); y = fabsf(y - 24); return std::max(x * .866f + y * .5f, y) - r; };
        e.flat([=](float x, float y) { return hex(x, y, 14); }, 0x39FF88, .5f, 18);
        e.tall([=](float x, float y) { return hex(x, y, 15); }, 0x054A2A, 0x9CFFD0, 8, 40);
        e.flat([=](float x, float y) { return hex(x, y, 12); }, 0x04180E);
        for (const float up : {0.f, 7.f}) e.tube([=](float x, float y) { return std::min(stick(x, y, -6, 17 + up, 0, 23 + up, 1.3f), stick(x, y, 0, 23 + up, 6, 17 + up, 1.3f)); }, 0x5CFFA8, 5);
    } else if (id == FLASH) {  // 64x64
        e.put([](float x, float y) { return disc(x, y - 32, 16); }, [](float x, float y) { return mix(0xFFE080, 0xFF3C1E, disc(x, y - 32, 6) / 22); }, 1, 30);
        e.flat([](float x, float y) { const float a = atan2f(y - 32, x); return disc(x, y - 32, 12 + 2.5f * sinf(a * 5) + 2.5f * sinf(a * 11 + 1) + 1.5f * sinf(a * 17 + 2)); }, 0xFFF8D8, 1, 7);
    } else {  // 64x64
        e.flat([](float x, float y) { return fabsf(disc(x, y - 32, 26)) - 1.5f; }, 0xFFB46C, .8f, 6);
        e.flat([](float x, float y) { return fabsf(disc(x, y - 32, 27)) - .6f; }, 0xFFF4DC);
    }
}

// ---- Backgrounds ----
// 480 dots along, where it repeats, and 320 across
class Picture {
public:
    Picture() : px_(static_cast<uint8_t*>(calloc(480 * 320, 3))) {}
    ~Picture() { free(px_); }
    explicit operator bool() const { return px_; }
    uint8_t* at(int x, int y) { return px_ + (y * 480 + (x % 480 + 480) % 480) * 3; }
    void set(int x, int y, uint32_t c, float k = 1)
    {
        if (y < 0 || y >= 320) return;
        uint8_t* p = at(x, y);
        const int n = k * 256;
        for (int i = 0; i < 3; ++i) p[i] += ((static_cast<int>(c >> (16 - i * 8) & 255) - p[i]) * n) >> 8;
    }
    void add(int x, int y, uint32_t c, float k)
    {
        if (y < 0 || y >= 320) return;
        uint8_t* p = at(x, y);
        const int n = k * 256;
        for (int i = 0; i < 3; ++i) p[i] = std::min(255, p[i] + (static_cast<int>(c >> (16 - i * 8) & 255) * n >> 8));
    }
    void box(int x, int y, int w, int h, uint32_t c, float k = 1) { for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) set(i, j, c, k); }
    void light(int x, int y, int rx, int ry, uint32_t c, float k)
    {
        for (int j = -ry; j <= ry; ++j) for (int i = -rx; i <= rx; ++i) { const float d = 1 - float(i * i) / (rx * rx) - float(j * j) / (ry * ry); if (d > 0) add(x + i, y + j, c, k * d * d); }
    }
    static uint16_t dot(const uint8_t* p, int x, int y)  // dithered: 565 alone shows steps in the dark
    {
        static constexpr uint8_t D[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};
        const int d = D[y & 3][x & 3];
        return __builtin_bswap16(std::min(255, p[0] + d) >> 3 << 11 | std::min(255, p[1] + d / 2) >> 2 << 5 | std::min(255, p[2] + d) >> 3);
    }

private:
    uint8_t* px_;
};

void towers(Picture& p, int depth)  // 0: the farthest
{
    static constexpr uint32_t WALL[] = {0x43296C, 0x23184E, 0x0B0C24}, EDGE[] = {0x8A5CB8, 0x5C48A8, 0x3A4C9C};
    static constexpr uint32_t NEON[] = {0xFF2E88, 0x00E5FF, 0xB06CFF, 0xFF9A3C, 0x39FFB0};
    const int narrow = depth == 0 ? 13 : depth == 1 ? 20 : 27;
    for (int x = 0, i = depth * 100; x < 480; ++i) {
        int w = narrow + hash(i) % (narrow / 2 + 4);
        if (480 - x - w < narrow) w = 480 - x;
        const float r = rnd(i + 900) * (x + w > 290 && x < 370 ? .5f : 1);  // the moon stays in sight
        const int most = depth == 0 ? 74 : depth == 1 ? 66 : 50, h = 14 + most * r * (depth == 2 ? r : 1), top = HORIZON - h, style = hash(i + 50) % 4;
        for (int y = top; y < HORIZON; ++y) {
            int in = style == 1 && y - top < h / 4 ? w / 5 : style == 2 && y - top < 7 ? (7 - (y - top)) * w / 18 : 0;
            const float haze = std::max(0.f, (y - HORIZON + 34) / 34.f) * (depth == 2 ? .12f : .45f - depth * .1f);
            for (int u = in; u < w - in - 1; ++u) p.set(x + u, y, mix(mix(WALL[depth], EDGE[depth], u < in + 1 ? .8f : u < w / 3 ? .16f : 0), 0xC83C90, haze));
        }
        const int gap = depth == 0 ? 3 : 4;
        for (int y = top + (style == 1 ? h / 4 : 5) + 2; y < HORIZON - 3; y += gap) for (int u = 3; u < w - 4; u += gap - (depth == 0)) {
            const uint32_t n = hash(i * 977 + y * 31 + u);
            if (n % 100 < (depth == 0 ? 26u : 34u)) p.box(x + u, y, depth == 2 ? 2 : 1, depth ? 2 : 1, n >> 8 & 3 ? (n >> 10 & 1 ? 0xFFC27A : 0xFFE0B0) : 0x5CE4FF, depth == 0 ? .5f : .5f + .4f * rnd(n));
        }
        const uint32_t c = NEON[hash(i + 70) % 5];
        if (depth && h > 26 && hash(i + 31) % 3 != 0) {  // a sign down its wall, or along its roof
            const bool down = hash(i + 32) & 1;
            const int sx = down ? x + w - 7 : x + 4, sy = down ? top + 9 : top + 3, sw = down ? 3 : w - 9, sh = down ? std::min(24, h - 16) : 2;
            p.light(sx + sw / 2, sy + sh / 2, sw / 2 + 9, sh / 2 + 9, c, .4f);
            p.box(sx, sy, sw, sh, mix(c, 0xFFFFFF, .3f));
            if (down) for (int k = 3; k < sh; k += 5) p.box(sx, sy + k, sw, 1, WALL[depth]);
        }
        if (style == 3 || h > 60) {  // a mast with a red light
            p.box(x + w / 2, top - 10, 1, 10, EDGE[depth], .8f);
            p.light(x + w / 2, top - 10, 4, 4, 0xFF3030, .7f);
            p.set(x + w / 2, top - 10, 0xFFB0B0);
        }
        x += w;
    }
}
}  // namespace

void paint(Set& s, Id id, void* (*take)(size_t))
{
    static constexpr struct { int16_t w, h, ground; } SIZE[COUNT] = {
        {160, 80, 70}, {176, 80, 70}, {192, 80, 70}, {208, 80, 70}, {224, 80, 70}, {160, 88, 78}, {160, 72, 62}, {160, 112, 102}, {64, 72, 66}, {80, 176, 172}, {128, 144, 141}, {128, 144, 141}, {128, 144, 141}, {144, 176, 172}, {256, 128, 124},
        {64, 64, 64}, {64, 64, 64}, {16, 32, 32}, {48, 48, 48}, {48, 48, 48}, {48, 48, 48}, {48, 48, 48}, {48, 48, 48}, {56, 48, 48}, {80, 72, 72}, {16, 32, 32}, {24, 24, 24}, {48, 48, 48}, {64, 64, 64}, {64, 64, 64}};
    Easel e(SIZE[id].w, SIZE[id].h, SIZE[id].ground);
    switch (id) {
        case OWN: coupe(e, 0); break;
        case OWN_TURN: case OWN_TURN2: case OWN_TURN3: case OWN_TURN4: coupe(e, id - OWN_TURN + 1); break;
        case SEDAN: sedan(e); break;
        case WEDGE: wedge(e); break;
        case HAULER: hauler(e); break;
        case CELL: cell(e); break;
        case LAMP: lamp(e); break;
        case SIGN: case SIGN2: case SIGN3: sign(e, id - SIGN); break;
        case PALM: palm(e); break;
        case GATE: gate(e); break;
        case SHIP: ship(e, 0); break;
        case SHIP_LEAN: ship(e, 1); break;
        case FLAME: flame(e); break;
        case SCOUT: scout(e); break;
        case WEAVER: case WEAVER2: case WEAVER3: case WEAVER4: weaver(e, (id - WEAVER) * 2.0944f / 4); break;
        case GUNNER: gunner(e); break;
        case TANK: tank(e); break;
        default: small(e, id); break;
    }
    e.save(s, id >= SHIP, take);
}

namespace {
// One row of the panel: n dots, taken from a picture's row from place u on, step apart (both times 65536)
[[gnu::optimize("O3")]] void run(uint16_t* p, int step, int n, const uint16_t* color, const uint8_t* alpha, int u, int du, int strength, int32_t only)
{
    constexpr uint32_t SPREAD = 0x07E0F81F;  // room between the colors, to weigh all three at once
    const uint32_t one = (only | only << 16) & SPREAD;
    for (; n > 0; --n, p += step, u += du) {
        const int i = u >> 16, k = (alpha[i] * strength + 128) >> 8;
        if (!k) continue;
        const uint32_t c = color[i];
        if (k >= 31 && only < 0) { *p = c >> 8 | c << 8; continue; }
        const uint32_t v = *p, bg = (v >> 8 | v << 8) & 0xFFFF, f = only < 0 ? (c | c << 16) & SPREAD : one;
        uint32_t b = (bg | bg << 16) & SPREAD;
        b = (b + (((f - b) * k) >> 5)) & SPREAD;
        b = (b | b >> 16) & 0xFFFF;
        *p = b >> 8 | b << 8;
    }
}
}  // namespace

void stamp(uint16_t* panel, int way, const Set& s, float cx, float base, const Look& l)
{
    int m = 0;
    while (m < SIZES - 1 && l.wide * (2 << m) <= 1.01f && s.size[m + 1].color) ++m;
    const Art& a = s.size[m];
    if (!a.color || l.strength <= 0 || s.turned != (way != 0)) return;
    const float w = s.size[0].w * l.wide, h = s.size[0].h * l.high;
    const int x0 = lroundf(cx - w / 2), y0 = lroundf(base - h), wide = std::max(1L, lroundf(w)), high = std::max(1L, lroundf(h));
    // Along: in the direction of the panel's rows, which is down when it stands up
    const int lines = way ? wide : high, along = way ? high : wide, first = way ? x0 : y0;
    const int across = way ? a.h : a.w, dl = ((way ? a.w : a.h) << 16) / lines, da = (across << 16) / along;
    for (int j = std::max(0, (way ? 0 : l.top) - first); j < lines && first + j < 320; ++j) {
        int row = j * dl >> 16, begin = way ? y0 : x0 + static_cast<int>(lroundf(l.lean * (lines - 1 - j) / lines));
        if (way && l.flip) row = a.w - 1 - row;
        int left = a.ends[row * 2], right = a.ends[row * 2 + 1];
        if (left > right) continue;
        const bool mirror = !way && l.flip;
        if (mirror) { const int was = left; left = across - 1 - right; right = across - 1 - was; }
        const int from = std::max({0, (way ? l.top : 0) - begin, (left << 16) / da}), to = std::min({along, 480 - begin, ((right + 1) << 16) / da + 1});
        uint16_t* p = panel + (way == 1 ? 319 - first - j : first + j) * 480 + (way == 2 ? 479 - begin - from : begin + from);
        const int u = mirror ? (across << 16) - 1 - from * da : from * da;
        run(p, way == 2 ? -1 : 1, to - from, a.color + row * across, a.alpha + row * across, u, mirror ? -da : da, l.strength, l.only);
    }
}

void skyline(uint16_t* px)
{
    Picture p;
    if (!p) return;
    for (int y = 0; y < HORIZON; ++y) {
        const float t = y / float(HORIZON);
        const uint32_t c = t < .55f ? mix(0x05061A, 0x24105A, t / .55f) : mix(0x24105A, 0xD8408C, (t - .55f) / .45f * (t - .55f) / .45f);
        for (int x = 0; x < 480; ++x) p.set(x, y, c);
    }
    for (int i = 0; i < 90; ++i) p.add(hash(i + 300) % 480, 32 + hash(i + 600) % 60, 0xC8D8FF, .15f + .6f * rnd(i + 10));
    // A moon with a ring, low over the city
    p.light(330, 66, 90, 60, 0xFF5CA8, .35f);
    for (int j = -30; j <= 30; ++j) for (int i = -30; i <= 30; ++i) {
        const float d = disc(i, j, 29);
        if (d > .5f) continue;
        const float t = (j + 30) / 60.f, spot = std::max({city::rise(disc(i + 9, j + 8, 7), 4), city::rise(disc(i - 11, j + 1, 5), 3), city::rise(disc(i + 2, j - 12, 9), 5)});
        p.set(330 + i, 66 + j, mix(mix(0xFFE8C8, 0xFF5C98, t), 0xB04890, spot * .4f), std::clamp(.5f - d, 0.f, 1.f));
    }
    for (int i = -58; i <= 58; ++i) for (int j = -20; j <= 20; ++j) {
        const float a = j + i * .22f, d = fabsf(sqrtf(i * i / 3364.f + a * a / 64.f) - 1), in = disc(i, j, 29);
        if (d < .1f && (in > 0 || a > 0)) p.set(330 + i, 66 + j, 0xFFD0F0, .75f * (1 - d * 10));
    }
    for (const int at : {90, 212, 430}) for (int y = 34; y < HORIZON; ++y) {  // searchlights
        const float x = at + (HORIZON - y) * (at == 212 ? -.45f : .35f), half = 1 + (HORIZON - y) * .07f;
        for (int u = -half; u <= half; ++u) p.add(x + u, y, 0x7CA8FF, .16f * (y - 20) / 108.f * (1 - fabsf(u) / (half + 1)));
    }
    towers(p, 0);
    towers(p, 1);
    towers(p, 2);
    for (int x = 0; x < 480; ++x) for (int k = -9; k <= 0; ++k) p.add(x, HORIZON + k, 0xFF3C9C, .5f * (1 + k / 10.f) * (1 + k / 10.f));
    // Wet ground: the city upside down, drawn long, darker toward us
    for (int y = HORIZON; y < 320; ++y) {
        const float t = (y - HORIZON) / 192.f, shine = .62f * (1 - t) * (1 - t) + .1f;
        const int from = std::max(33, HORIZON - 1 - static_cast<int>((y - HORIZON) * .55f));
        const int wave = lroundf((1 + t * 5) * sinf(y * .9f + 3 * sinf(y * .23f)));
        for (int x = 0; x < 480; ++x) {
            int sum[3] = {};
            for (int u = -2; u <= 2; ++u) { const uint8_t* q = p.at(x + wave + u, from); for (int i = 0; i < 3; ++i) sum[i] += q[i]; }
            const uint32_t c = static_cast<uint32_t>(sum[0] * shine / 5) << 16 | static_cast<uint32_t>(sum[1] * shine / 5) << 8 | static_cast<uint32_t>(sum[2] * shine / 5);
            p.set(x, y, c);
            p.add(x, y, 0x0E0826, .9f);
        }
    }
    for (int y = 0; y < 320; ++y) for (int x = 0; x < 480; ++x) px[y * 480 + x] = Picture::dot(p.at(x, y), x, y);
}

void streets(uint16_t* px, int way)
{
    Picture p;  // x: along the flight, 0 at the top. y: across
    if (!p) return;
    static constexpr uint32_t NEON[] = {0xFF2E88, 0x00E5FF, 0xB06CFF, 0xFF9A3C, 0x39FFB0};
    p.box(0, 0, 480, 320, 0x070818);
    static constexpr int LANES[] = {-14, 46, 112, 178, 262, 334};  // streets along the flight, and those that cross
    static constexpr int CROSS[] = {20, 118, 196, 292, 388, 500};
    for (const int y : LANES) for (int x = 0; x < 480; ++x) {
        p.set(x, y, 0x2A2C50);
        if (x % 24 == 0) p.light(x, y - 9, 11, 11, 0xFF9A4C, .5f), p.light(x + 12, y + 9, 11, 11, 0xFF9A4C, .5f);
    }
    for (int k = 0; k < 5; ++k) for (int y = 0; y < 320; ++y) if (y % 26 == 0) p.light(CROSS[k], y, 9, 11, 0x4CA8FF, .4f);
    for (int l = 0; l < 5; ++l) for (int k = 0; k < 5; ++k) {  // blocks, cut into houses
        const int x0 = CROSS[k] + 9, x1 = CROSS[k + 1] - 9, y0 = LANES[l] + 10, y1 = LANES[l + 1] - 10;
        const int shape = hash(l * 17 + k * 5 + 2) % 6;  // 0: one big house, 1 and 2: two
        for (int half = 0; half < (shape < 2 ? 1 : 2); ++half) for (int part = 0; part < (shape == 0 || shape == 2 ? 1 : 2); ++part) {
            const int id = l * 40 + k * 4 + half * 2 + part + 7, cut = x0 + (x1 - x0) * (.35f + .3f * rnd(l * 9 + k + 60 + half * 30)), mid = (y0 + y1) / 2;
            const int ax = part ? cut + 2 : x0, bx = part || shape == 0 || shape == 2 ? x1 : cut - 2, ay = half ? mid + 1 : y0, by = half || shape < 2 ? y1 : mid - 1, high = 5 + hash(id) % (shape == 0 ? 22 : 12);
            const uint32_t c = NEON[hash(id + 3) % 5], roof = mix(0x12152F, 0x272C58, rnd(id + 4));
            p.box(ax - 2, ay - 2, bx - ax + 4, by - ay + 4, 0x02030A, .75f);
            // Its wall toward us, with windows
            for (int x = bx - high; x < bx; ++x) for (int y = ay; y < by; ++y) p.set(x, y, mix(0x0A0C20, roof, .25f));
            for (int x = bx - high + 2; x < bx - 1; x += 3) for (int y = ay + 2; y < by - 2; y += 3) if (hash(id * 131 + x * 7 + y) % 5 < 2) p.box(x, y, 1, 2, hash(x * y + id) & 3 ? 0xFFC27A : 0x5CE4FF, .75f);
            const int rx = bx - high;
            for (int x = ax; x < rx; ++x) for (int y = ay; y < by; ++y) p.set(x, y, mix(roof, 0x0A0C1E, .5f * (x - ax) / std::max(1, rx - ax)));
            p.box(ax, ay, rx - ax, 1, 0x4C5AA0, .7f); p.box(ax, by - 1, rx - ax, 1, 0x05060F, .7f);
            p.box(ax, ay, 1, by - ay, 0x6C7CC8, .7f); p.box(rx - 1, ay, 1, by - ay, 0x5C6CB8, .7f);
            const int wide = by - ay, len = rx - ax, cx = (ax + rx) / 2, cy = (ay + by) / 2;
            switch (hash(id + 5) % 5) {
                case 0:  // a landing pad
                    if (std::min(wide, len) > 20) { const float r = std::min(wide, len) * .32f; for (int j = -r - 2; j <= r + 2; ++j) for (int i = -r - 2; i <= r + 2; ++i) if (const float d = fabsf(disc(i, j, r)); d < 1.4f) p.set(cx + i, cy + j, c, .8f * (1.4f - d)); p.box(cx - 3, cy - 3, 7, 1, c, .7f); p.box(cx - 3, cy + 3, 7, 1, c, .7f); p.box(cx, cy - 3, 1, 7, c, .7f); p.light(cx, cy, r * 1.6f, r * 1.6f, c, .25f); }
                    break;
                case 1: case 2:  // light around the edge
                    p.light(cx, cy, len / 2 + 12, wide / 2 + 12, c, .22f);
                    p.box(ax + 3, ay + 3, len - 6, 1, c, .8f); p.box(ax + 3, by - 4, len - 6, 1, c, .8f); p.box(ax + 3, ay + 3, 1, wide - 6, c, .8f); p.box(rx - 4, ay + 3, 1, wide - 6, c, .8f);
                    break;
                case 3:  // glass
                    for (int x = ax + 4; x < rx - 4; x += 5) for (int y = ay + 4; y < by - 5; y += 6) p.box(x, y, 3, 4, hash(x + y * 9 + id) % 3 ? 0x1C4C7C : 0x7CE0FF, .7f);
                    break;
                default: break;
            }
            for (int i = 0; i < 3 && len > 16 && hash(id + 5) % 5; ++i) {  // machines
                const int mx = ax + 4 + hash(id * 7 + i) % (len - 12), my = ay + 4 + hash(id * 5 + i + 9) % std::max(1, wide - 13);
                p.box(mx + 2, my + 1, 5, 6, 0x03040C, .6f); p.box(mx, my, 5, 5, 0x3C4678, .9f); p.box(mx, my, 1, 5, 0x8C9CD8, .8f);
            }
        }
    }
    for (int i = 0; i < 60; ++i) {  // cars: white ones come, red ones go
        const int lane = LANES[hash(i + 71) % 5 + (i & 1 ? 0 : 1)] + (i & 1 ? 3 : -4), x = hash(i + 90) % 480;
        const uint32_t c = i & 1 ? 0xFFF0D0 : 0xFF3040;
        p.light(x, lane, 6, 4, c, .5f);
        p.box(x, lane, 3, 1, c); p.box(x, lane + 2, 3, 1, c);
    }
    for (int y = 0; y < 320; ++y) for (int x = 0; x < 480; ++x) {  // dimmed, or you couldn't see what flies over it
        const uint8_t* q = p.at(x, y);
        const uint8_t d[3] = {static_cast<uint8_t>(q[0] * .5f + 3), static_cast<uint8_t>(q[1] * .5f + 3), static_cast<uint8_t>(q[2] * .56f + 12)};
        const int row = way == 1 ? 319 - y : y, col = way == 1 ? x : 479 - x;
        px[row * 480 + col] = Picture::dot(d, col, row);
    }
}
}  // namespace neon
