#include "city.h"
#include "buddy.h"
#include "pen.h"

namespace city {
namespace {
// A flying car with its light trail. dir: 1 = to the right
void car(const Pen& p, const Sprite& s, float x, int y, int dir, bool small, uint32_t trail)
{
    const int w = small ? s.w / 2 : s.w, h = small ? s.h / 2 : s.h, back = dir > 0 ? x : x + w, front = dir > 0 ? x + w : x, tail = small ? 26 : 60;
    const uint16_t c = to565(trail);
    for (int i = 0; i < tail; ++i) { const int k = 22 - 22 * i / tail; p.glow(back - dir * i, y + h * 2 / 3, c, k, 3); if (!small) p.glow(back - dir * i, y + h * 2 / 3 + 1, c, k / 2, 3); }
    p.stamp(s, x, y, dir < 0, small, 32, 3);
    for (int i = 2; i < w - 2; ++i) { p.glow(x + i, y + h, c, 16, 3); p.glow(x + i, y + h + 1, c, 7, 3); }
    p.halo(front, y + h * 2 / 3, small ? 4 : 8, 0xFFE9B0, 20, 3);
}

// A carp of light swims between the towers
void koi(const Pen& p, const Sprite& s, float t)
{
    const float lap = fmodf(t * 13, 900) - 160, y0 = 150 + 16 * sinf(t * .23f);
    const bool stutter = frac(t * .37f) < .02f;
    for (int u = 0; u < s.w; ++u) {
        const float back = 1 - u / float(s.w);  // its head is on the right
        const int bend = lroundf(sinf(t * 2.4f + back * 4) * (1 + 7 * back * back));
        for (int v = 0; v < s.h; ++v) {
            const int i = v * s.w + u, y = y0 + v + bend;
            if (!s.alpha[i] || (y + static_cast<int>(t * 12)) % 3 == 0) continue;  // the lines of a projection
            p.glow(lap + u + (stutter && v % 7 < 3 ? 6 : 0), y, s.color[i], stutter ? 9 : 19, 3);
        }
    }
}

// Every so often a train crosses: which one, how long, and from where is drawn for each
void train(const Pen& p, const uint8_t* sprites, float t)
{
    constexpr float EVERY = 17;
    constexpr int SPEED[] = {110, 62, 270, 92, 58, 80};  // express, freight, bullet, double-decker, tram, repair cart
    const int run = static_cast<int>(t / EVERY);
    const uint32_t luck = hash(run * 7 + 3);
    const int kind = (run * 5 + run / 6 * 2) % 6, dir = luck & 1 ? 1 : -1;  // all six pass, then in another order
    const int more = luck >> 4 & 3;
    uint8_t cars[10];
    int n = 0;
    auto add = [&](int c, int times = 1) { while (times-- > 0) cars[n++] = c; };
    // From the front to the back. The last one of a train that drives both ways is a front turned around
    switch (kind) {
        case 0: add(NOSE); add(WAGON, more); add(NOSE); break;
        case 1: add(ENGINE); for (int i = 0; i < 4 + more; ++i) add((const uint8_t[]){BOX, BOX3, TANK, BOX2, REACTOR, BOX, TANK, BOX2}[((luck >> 8) + i) & 7]); break;
        case 2: add(BULLET); add(BULLET_WAGON, 3 + more); add(BULLET); break;
        case 3: add(DECKER); add(DECKER_WAGON, 1 + more / 2); add(DECKER); break;
        case 4: add(TRAM, 1 + (more > 2)); break;
        default: add(CART); break;
    }
    const float went = (t - run * EVERY) * SPEED[kind];
    int x = dir > 0 ? static_cast<int>(went) - 10 : W + 10 - static_cast<int>(went);  // of its front
    if (dir > 0 ? x < 0 : x > W) return;
    p.halo(x, 257, 14, 0xFFF2C0, 24, 3);
    const uint16_t lit = to565(kind == 2 ? 0x60D0FF : 0xFFC070);
    for (int i = 0; i < n; ++i) {
        const Sprite s = sprite(sprites, cars[i]);
        const int left = dir > 0 ? x - s.w : x;
        const bool back = i && i == n - 1 && (cars[i] == NOSE || cars[i] == BULLET || cars[i] == DECKER);
        if (left < W && left + s.w > 0) {
            p.stamp(s, left, 266 - s.h, (dir < 0) != back, false, 32, 3);
            for (int u = 0; u < s.w; ++u) p.glow(left + u, 267, lit, 8, 3);
        }
        if (cars[i] == CART && frac(t * 1.4f) < .4f) p.halo(left + (dir > 0 ? 23 : 11), 247, 12, 0xFF9020, 26, 3);
        if (cars[i] == REACTOR) p.halo(left + s.w / 2, 249, 18, 0xA040FF, 12 + lroundf(6 * sinf(t * 5)), 3);
        const int gap = kind == 2 ? 0 : 2;
        if (gap && i < n - 1) p.box(dir > 0 ? left - gap : left + s.w, 258, gap, 2, 0x202438, 32, 3);
        x -= dir * (s.w + gap);
        if (dir > 0 ? x < 0 : x > W) break;
    }
}

void billboard(const Pen& p, const Look& k)
{
    const int x0 = 206, y0 = 226, w = 113, h = 52;
    const float t = k.t;
    const bool flash = k.alert && frac(t / .8f) < .6f;
    const uint32_t bg = k.alert ? (flash ? 0xFCD80A : 0xC01860) : 0x071626;
    if (k.alert) for (int y = 0; y < h; ++y) {  // it is dark in the picture already
        const uint16_t c = to565(mix(bg, k.alert ? 0xFFFFFF : 0x2A1050, y / float(h) * (k.alert ? .2f : 1.f)));
        for (int x = 0; x < w; ++x) p.dot(x0 + x, y0 + y, c, y % 3 == 2 ? 26 : 32);
    }
    if (!k.alert) {
        // A little skyline of bars runs along its foot; with music it dances
        for (int i = 0; i < 19; ++i) {
            const float beat = k.music ? k.level * (.4f + .6f * fabsf(sinf(t * 7 + i * 1.3f))) : .16f + .1f * sinf(t * 1.3f + i * .8f);
            const int b = 2 + beat * 26;
            p.box(x0 + 2 + i * 6, y0 + h - b, 5, b, mix(MAGENTA, CYAN, i / 18.f), 13);
        }
        const int sweep = static_cast<int>(t * 30) % (h + 40);
        if (sweep < h) p.beam(x0, y0 + sweep, w, 2, 0x60A0FF, 9);
    }
    const uint32_t a = k.alert ? 0x14060E : CYAN, b = k.alert ? 0x14060E : 0xFFE6F2;
    auto fit = [&](const char* s, float want) { return std::min(want, (w - 12) * want / std::max(1.f, Pen::wide(s, want))); };
    const float s1 = fit(k.top, 3), s2 = fit(k.bottom, 1.9f);
    p.word(k.top, x0 + w / 2, y0 + 7 + (3 - s1) * 3, s1, a);
    p.word(k.bottom, x0 + w / 2, y0 + 34 + (1.9f - s2) * 3, s2, b);
}

}  // namespace

void turnPicture(uint16_t* out, const uint16_t* in, int first, int end)
{
    for (int y = first; y < end; y += 16)  // in small tiles, to stay in the cache
        for (int x = 0; x < W; x += 16)
            for (int j = y; j < y + 16 && j < end; ++j)
                for (int i = x; i < x + 16; ++i) out[i * H + j] = in[j * W + i];
}

void unpackDepth(uint8_t* out, const uint8_t* p, bool byColumn)
{
    for (int y = 0; y < STREET; ++y)
        for (int n = *p++, x = 0; n; --n, p += 2)
            for (const int end = (p[0] | p[1] << 8) & 0x3FFF; x < end && x < W; ++x) out[byColumn ? x * STREET + y : y * W + x] = p[1] >> 6;
}

void neonWord(uint16_t* panel, int way, const char* s, float cx, float y, float size, uint32_t rgb) { Pen{panel, way, 0, 0, way ? PW : PH, way ? PH : PW}.word(s, cx, y, size, rgb); }

int farShift(float pan) { return lroundf(pan * .75f); }

void compose(uint16_t* out, int way, float pan, const uint16_t* pic, const uint8_t* depth, int first, int end)
{
    // Each layer moves by whole dots and a part of one, in 1/32: only then does a slow move look smooth
    struct Slide { int whole, part; };
    auto slide = [](float by) { const int n = lroundf(by * 32); return Slide{n >> 5, n & 31}; };
    const Slide off[] = {slide(pan), slide(pan * .75f), slide(pan * .45f)};
    const int back = pan > 0 ? -1 : 1, nx = way ? H : 1, mx = way ? STREET : 1;  // nx, mx: from one column to the next
    auto edge = [](int x) { return x < 0 ? -x : x >= W ? 2 * W - 2 - x : x; };
    auto between = [](uint32_t a, uint32_t b, int k) -> uint16_t {
        if (a == b || !k) return a;
        a = (a | a << 16) & 0x07E0F81F;
        b = (b | b << 16) & 0x07E0F81F;
        a = (a + (((b - a) * k) >> 5)) & 0x07E0F81F;
        return a | a >> 16;
    };
    auto dot = [&](int x, const uint16_t* row, const uint8_t* map) {
        if (map[x * mx] == 3) return row[x * nx];
        for (int l = 2; l >= 0; --l) {
            const int u = edge(x + off[l].whole);
            if (map[u * mx] != l) continue;
            const int v = edge(x + off[l].whole + 1);
            return map[v * mx] == l ? between(row[u * nx], row[v * nx], off[l].part) : row[u * nx];
        }
        int u = edge(x + off[0].whole);  // something nearer covered this in the picture: take what is beside it
        const int cover = map[u * mx];
        for (int k = 0; k < 14 && map[u * mx] >= cover && cover; ++k) u = edge(u + back);
        return row[u * nx];
    };
    // The top is darker, to read the status bar on a bright sky
    auto dim = [](uint16_t c, int y) -> uint16_t { const int k = y < 20 ? 13 : 13 + (y - 19) * 3 / 2; return y >= 32 ? c : ((c & 0xF800) * k >> 5 & 0xF800) | ((c & 0x7E0) * k >> 5 & 0x7E0) | (c & 31) * k >> 5; };
    Slide road[H - STREET];  // the nearer, the more it moves
    for (int y = STREET; y < H; ++y) road[y - STREET] = slide(-pan * (y - STREET) / 50.f);
    if (!way)
        for (int y = first; y < end; ++y) {
            const int from = std::min(y + H - WIDE_ROWS, H - 1);
            const uint16_t* row = pic + from * W;
            uint16_t* line = out + y * PW;
            if (from >= STREET) { const Slide d = road[from - STREET]; for (int x = 0; x < W; ++x) line[x] = __builtin_bswap16(between(row[edge(x + d.whole)], row[edge(x + d.whole + 1)], d.part)); }
            else for (int x = 0; x < W; ++x) line[x] = __builtin_bswap16(dim(dot(x, row, depth + from * W), y));
        }
    else
        for (int x = first; x < end; ++x) {
            uint16_t* line = out + (way == 1 ? W - 1 - x : x) * PW;
            for (int y = 0; y < PW; ++y) {
                const int from = std::min(y, H - 1);
                uint16_t c;
                if (from >= STREET) { const Slide d = road[from - STREET]; c = between(pic[edge(x + d.whole) * H + from], pic[edge(x + d.whole + 1) * H + from], d.part); }
                else c = dim(dot(x, pic + from, depth + from), y);
                line[way == 1 ? y : PW - 1 - y] = __builtin_bswap16(c);
            }
        }
}

void skyColors(float hour, Weather w, uint32_t& top, uint32_t& bottom)
{
    struct Key { float h; uint32_t top, bottom; };
    static constexpr Key KEYS[] = {{0, 0x04141C, 0x4A1458}, {5, 0x120A30, 0x742060}, {7, 0x2A3D7B, 0xFF7A5C}, {10, 0x5AA0A8, 0xE8CCA8}, {16, 0x4A949C, 0xF0BE90},
                                   {18.6f, 0x263A78, 0xFF6A50}, {20.5f, 0x08202A, 0x8A2478}, {24, 0x04141C, 0x4A1458}};
    int i = 0;
    while (i < 6 && hour >= KEYS[i + 1].h) ++i;
    const float t = (hour - KEYS[i].h) / (KEYS[i + 1].h - KEYS[i].h), grey = w == Clear ? 0 : .4f;
    top = mix(mix(KEYS[i].top, KEYS[i + 1].top, t), 0x3A4458, grey);
    bottom = mix(mix(KEYS[i].bottom, KEYS[i + 1].bottom, t), 0x4A5468, grey);
}

float draw(uint16_t* panel, int way, int left, float pan, const uint8_t* sprites, const Look& k)
{
    const float t = k.t;
    const Pen p{panel, way, way ? left : 0, way ? 0 : H - WIDE_ROWS, way ? H : WIDE_ROWS, way ? PH : W};

    // The wet street ripples
    constexpr int BAND = 16;
    static uint16_t line[W];
    for (int from = STREET; from < H; from += BAND)  // in bands, to stay in the cache when standing up
        for (int y = from; y < from + BAND && y < H; ++y) {
            const int d = lroundf(sinf(t * 1.7f + (y - STREET) * .55f) * (.5f + (y - STREET) * .035f));
            if (!d) continue;
            uint16_t* const at = way == 0 ? panel + (y - p.top) * PW : panel + (way == 1 ? (PH - 1) * PW + y : PW - 1 - y);
            const int step = way == 0 ? 1 : way == 1 ? -PW : PW;
            for (int x = 0; x < p.cols; ++x) line[x] = at[x * step];
            for (int x = 0; x < p.cols; ++x) at[x * step] = line[std::clamp(x + d, 0, p.cols - 1)];
        }

    // Powering up: the city lights come on block by block
    if (k.lights < 1) {
        for (int x = p.left; x < p.left + p.cols; ++x) {
            const float on = k.lights * 1.6f - .5f * rnd(x / 34 + 5);
            const int shade = 32 - std::clamp(static_cast<int>(32 * on), 0, 32);
            if (shade) for (int y = p.top; y < H; ++y) p.dot(x, y, 0, shade);
        }
        if (k.lights < .75f) return W / 2;
    }

    const float n = k.night;
    Pen sky = p;  // what flies between the towers moves with them
    sky.left += farShift(pan);
    // Searchlights behind the houses
    if (k.weather != Snow && n > .5f)
        for (int s = 0; s < 2; ++s) {
            const float a = (s ? .35f : -.3f) + .32f * sinf(t * (.21f + s * .07f) + s * 2);
            for (int d = 0; d < 250; ++d) {
                const float cx = (s ? 400 : 150) + a * d;
                const int half = 1 + d / 15;
                for (int x = -half; x <= half; ++x) if ((x + d) & 1) sky.glow(cx + x, 300 - d, 0x9EFF, 4 - d / 80, 3);
            }
        }
    if (n > .3f) koi(sky, sprite(sprites, KOI), t);
    // Traffic in the air: far and small, near and large
    for (int i = 0; i < 7; ++i) {
        const int dir = i % 2 ? 1 : -1;
        const bool small = i < 5;
        const float run = fmodf(t * (17 + i * 7) + rnd(i + 11) * 700, W + 240) - 120;
        car(small ? sky : p, sprite(sprites, i % 3 == 2 ? VAN : CAR), dir > 0 ? run : W - run, (small ? 168 + i * 17 : 196 + i * 5) + lroundf(2 * sinf(t * .8f + i)), dir, small, i % 3 == 0 ? CYAN : i % 3 == 1 ? 0xFFB03C : MAGENTA);
    }
    train(p, sprites, t);

    // Clock
    if (k.clock) {
        const float mh = (k.minutes % 720) / 720.f * 6.2832f, mm = (k.minutes % 60) / 60.f * 6.2832f;
        p.line(60, 287, 60 + sinf(mh) * 6.5f, 287 - cosf(mh) * 6.5f, 2, YELLOW);
        p.line(60, 287, 60 + sinf(mm) * 10, 287 - cosf(mm) * 10, 1, 0xFFFFFF);
    }
    billboard(p, k);
    // Neon that is about to die
    if (rnd(154 + static_cast<int>(t * 11)) < .5f && rnd(62 + static_cast<int>(t / 3)) < .3f) p.box(311, 290, 15, 57, 0x05040A, 20);
    // REC blinks, the mast warns the traffic, music goes out on the air
    if (frac(t / 1.6f) > .55f) p.box(398, 283, 14, 14, 0x24100E, 22);
    if (frac(t / 1.4f) < .5f) p.halo(360, 63, 8, 0xFF3030, 30);
    if (frac(t / 1.4f) > .5f) p.halo(361, 104, 6, 0xFF3030, 24);
    if (k.music)
        for (int i = 0; i < 3; ++i) {
            const float r = frac(t * .7f + i / 3.f), size = 10 + r * (30 + k.level * 26);
            const int steps = size * 6;
            for (int a = 0; a < steps; ++a) p.glow(lroundf(361 + cosf(a * 6.2832f / steps) * size), lroundf(164 + sinf(a * 6.2832f / steps) * size), to565(CYAN), (1 - r) * 32);
        }
    // Steam from the drains
    for (int s = 0; s < 3; ++s) {
        const int x0 = s == 0 ? 199 : s == 1 ? 330 : 99;
        for (int i = 0; i < 7; ++i) {
            const float r = frac(t * .22f + i / 7.f + s * .3f);
            p.halo(x0 + lroundf(sinf(t * .7f + i * 2 + s) * 5 * r + r * 7), 374 - lroundf(r * 46), 4 + r * 9, s == 1 ? 0xC060A0 : 0x7088B0, 6 * (1 - r));
        }
    }

    // Whoever lives here does a round, and stops now and then to look about
    static Buddy buddy;
    static float way1 = 0, last = 0;
    using Act = Buddy::Act;
    const float dt = std::clamp(t - last, 0.f, .1f);
    last = t;
    const bool free = !k.sleeping && !k.alert && !k.music && !k.cheer, walk = free && frac(t / 17) < .72f;
    const float before = 240 + sinf(way1) * 185;
    if (walk) way1 += dt * .2f;
    const float x = 240 + sinf(way1) * 185;
    buddy.step(dt, k.alert ? Act::Alert : k.cheer ? Act::Cheer : k.music ? Act::Dance : k.sleeping ? Act::Sleep : walk && fabsf(cosf(way1)) > .12f ? Act::Walk : Act::Idle, walk ? std::clamp(cosf(way1) * 4, -1.f, 1.f) : 0, 0, fabsf(x - before));
    buddy.draw(p, x, 411, 46, sprites, true);
    if (k.alert && frac(t / .6f) < .66f) { p.box(x + 29, 346, 4, 14, YELLOW); p.box(x + 29, 363, 4, 4, YELLOW); }
    if (k.sleeping) for (int i = 0; i < 2; ++i) { const float r = frac(t * .4f + i * .5f); p.word("Z", x + 26 + r * 8, 352 - r * 22, 1 + r, 0xCFD8F5); }

    if (k.weather == Rain) {
        for (int i = 0; i < 150; ++i) {
            const int near = i % 3, y = fmodf(rnd(i + 900) * 600 + t * (330 + near * 110), H + 30) - 20;
            const int x1 = static_cast<int>(rnd(i + 700) * (W + 80) + 1e4f - t * 24 - y * .16f) % W;
            for (int j = 0; j < 7 + near * 4; ++j) p.glow(x1 - j / 6, y + j, to565(0x9FC4FF), 6 + near * 3);
        }
        for (int i = 0; i < 26; ++i) {  // splashes
            const int id = static_cast<int>(t * 5 + i * .37f), r = 1 + static_cast<int>(frac(t * 5 + i * .37f) * 4);
            const int x1 = rnd(i * 53 + id) * W, y = STREET + rnd(i * 97 + id) * (H - STREET);
            p.glow(x1 - r, y, 0xBDFF, 14); p.glow(x1 + r, y, 0xBDFF, 14); p.glow(x1, y - r / 2, 0xBDFF, 8);
        }
    }
    if (k.weather == Snow)
        for (int i = 0; i < 130; ++i) {
            const int size = 1 + (i % 5 == 0), y = fmodf(rnd(i + 900) * 600 + t * (22 + i % 4 * 9), H + 10) - 5;
            const int x1 = static_cast<int>(rnd(i + 700) * W + 1e4f + sinf(t * .8f + i) * 9) % W;
            p.box(x1, y, size, size, 0xFFFFFF, 22);
        }
    return x;
}
}  // namespace city
