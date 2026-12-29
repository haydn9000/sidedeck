#include "buddy.h"

#include "pen.h"

namespace city {
namespace {
struct Map { float x, y, u, v, sx, sy, c, s; };  // the dot (u, v) of the picture lands on (x, y)

constexpr uint32_t MASK = 0x07E0F81F;  // the three colors of a dot, spread out so that they can be mixed at once
uint32_t spread(uint16_t c) { return (c | c << 16) & MASK; }
uint32_t blend(uint32_t a, uint32_t b, uint32_t k) { return (a + (((b - a) * k) >> 5)) & MASK; }

// Draws a turned and stretched picture. shade: 0..32. tint(u, v, color) may change a dot.
// mirror: faint and coarse, for the wet street
template <class Tint> void place(const Pen& p, const Sprite& s, const Map& m, int shade, bool mirror, float wobble, const Tint& tint)
{
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < 4; ++i) {
        const float a = ((i & 1 ? s.w : 0) - m.u) * m.sx, b = ((i & 2 ? s.h : 0) - m.v) * m.sy, x = m.x + a * m.c - b * m.s, y = m.y + a * m.s + b * m.c;
        x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
    }
    const int ux = m.c / m.sx * 65536, vx = -m.s / m.sy * 65536;  // steps in the picture, in 1/65536 dots
    const int from = floorf(x0), to = floorf(x1), step = mirror ? 2 : 1;
    for (int y = floorf(y0); y <= y1; y += step) {
        const float dx = from + .5f - m.x, dy = y + .5f - m.y;
        int u = ((dx * m.c + dy * m.s) / m.sx + m.u - .5f) * 65536, v = ((dy * m.c - dx * m.s) / m.sy + m.v - .5f) * 65536;
        const int sway = mirror ? lroundf(sinf(wobble + y * .8f)) : 0;
        for (int x = from; x <= to; ++x, u += ux, v += vx) {
            const int iu = u >> 16, iv = v >> 16;
            if (iv < -1 || iv >= s.h || iu < -1 || iu >= s.w) continue;
            const int cu = std::max(iu, 0), cv = std::max(iv, 0), i = cv * s.w + cu;
            if (mirror) { if (s.alpha[i] > 128) p.glow(x + sway, y, s.color[i], 12); continue; }
            const int right = iu >= 0 && iu + 1 < s.w, down = iv >= 0 && iv + 1 < s.h ? s.w : 0;
            const uint32_t fu = u >> 11 & 31, fv = v >> 11 & 31;
            const uint8_t* q = s.alpha + i;
            const uint16_t* k = s.color + i;
            int a0 = q[0], a1 = q[right], a2 = q[down], a3 = q[down + right];
            if (!(a0 | a1 | a2 | a3)) continue;
            if (iu < 0) a0 = a2 = 0;
            if (iu + 1 >= s.w) a1 = a3 = 0;
            if (iv < 0) a0 = a1 = 0;
            if (iv + 1 >= s.h) a2 = a3 = 0;
            const int a = ((a0 * (32 - fu) + a1 * fu) * (32 - fv) + (a2 * (32 - fu) + a3 * fu) * fv) >> 13;  // 0..31
            if (a < 2) continue;
            uint32_t mix = blend(blend(spread(k[0]), spread(k[right]), fu), blend(spread(k[down]), spread(k[down + right]), fu), fv);
            if (shade < 32) mix = blend(0, mix, shade);
            uint16_t color = mix | mix >> 16;
            tint(u, v, color);
            p.dot(x, y, color, a >= 30 ? 32 : a);
        }
    }
}
void plain(int, int, uint16_t&) {}
int at(float v) { return v * 65536; }  // a place in the picture, as tint() gets it
float ease(float from, float to, float k) { return from + (to - from) * std::min(1.f, k); }
}  // namespace

void Buddy::step(float dt, Act act, float dir, float vy, float moved)
{
    t_ += dt;
    const float side = dir < 0 ? -1 : 1, fast = act == Act::Run ? 1 : 0, v = std::clamp(vy / 430, -1.f, 1.f);
    if (act == Act::Air && act_ != Act::Air) squashV_ += vy < 0 ? 4 : 0;               // springs off
    if (act != Act::Air && act_ == Act::Air) squashV_ -= 2.5f + 4.5f * std::clamp(fall_ / 430, 0.f, 1.3f);  // and lands
    act_ = act;
    fall_ = vy;
    Foot to[2];
    float up = 0, lean = 0, shift = 0, stretch = 0, quick = 14;
    const float was = phase_;
    switch (act) {
        case Act::Walk: case Act::Run: {
            const float reach = fast ? 14 : 6.5f, high = fast ? 12 : 4.5f;
            phase_ += std::min(moved * 3.1416f / (reach * 2), dt * 21);
            for (int i = 0; i < 2; ++i) {
                const float a = phase_ + i * 3.1416f, turn = frac(a / 6.2832f);  // first half: on the ground, moving back
                const bool swing = turn >= .5f;
                const float k = swing ? turn * 2 - 1 : turn * 2;
                to[i] = {cosf(a) * reach * side, swing ? sinf(k * 3.1416f) * high : 0,
                         (swing ? .9f + (-.45f - .9f) * k : k < .25f ? -.45f * (1 - k * 4) : k > .6f ? .9f * (k - .6f) / .4f : 0) * side * (fast ? 1 : .6f)};
            }
            up = fabsf(sinf(phase_)) * (fast ? 4.5f : 1.3f);
            lean = side * (fast ? .17f : .04f) + sinf(phase_) * (fast ? .05f : .06f);
            stretch = cosf(phase_ * 2) * (fast ? -.05f : -.015f);
            quick = fast ? 40 : 25;
            break;
        }
        case Act::Air: {
            const float k = (v + 1) / 2, paddle = sinf(t_ * 24) * 2.5f * k;
            to[0] = {side * (11 - 5 * k), 9 - 10 * k + paddle, side * (-.5f + .3f * k)};   // knee up, then reaching for the ground
            to[1] = {side * (-11 + 5 * k), 2 - 3 * k - paddle, side * (1.1f - .9f * k)};
            lean = side * (-.16f + .3f * k);
            stretch = .13f * v * v;
            up = 2;
            quick = 18;
            break;
        }
        case Act::Cheer: {
            const float jump = fabsf(sinf(t_ * 6.5f));
            for (int i = 0; i < 2; ++i) to[i] = {(i ? 1.f : -1.f) * (6 + 6 * jump), jump * 15, (i ? -1.f : 1.f) * jump * .5f};
            up = jump * 17; lean = sinf(t_ * 6.5f) * .14f; stretch = (jump - .5f) * .2f; quick = 40;
            break;
        }
        case Act::Dance: {
            const float beat = sinf(t_ * 6.3f);
            for (int i = 0; i < 2; ++i) { const float k = std::max(0.f, i ? beat : -beat); to[i] = {(i ? 1.f : -1.f) * (6 + 2 * k), k * 5, (i ? -1.f : 1.f) * k * .5f}; }
            shift = beat * 3; lean = beat * .13f; up = fabsf(beat) * 2; stretch = cosf(t_ * 12.6f) * .05f; quick = 30;
            break;
        }
        case Act::Sleep:
            to[0] = {-10, 1, -1.1f}; to[1] = {10, 1, 1.1f};
            up = -6.5f; lean = .07f; stretch = -.03f + .025f * sinf(t_ * 1.4f); quick = 4;
            break;
        case Act::Sad:
            to[0] = {-7, 0, 0}; to[1] = {7, 0, 0};
            up = -2; lean = .1f + .03f * sinf(t_ * 1.6f); stretch = -.08f; quick = 5;
            break;
        case Act::Alert:
            for (int i = 0; i < 2; ++i) { const float k = std::max(0.f, sinf(t_ * 22 + i * 3.14f)); to[i] = {i ? 6.f : -6.f, k * 4, 0}; }
            shift = sinf(t_ * 44) * 1.2f; up = 1.5f; stretch = .06f; quick = 50;
            break;
        case Act::Idle: {
            const bool tap = frac(t_ / 9) < .16f;  // waiting is boring
            to[0] = {-6, 0, 0}; to[1] = {6, 0, tap ? -.45f * std::max(0.f, sinf(t_ * 13)) : 0};
            lean = .025f * sinf(t_ * 1.1f); stretch = .018f * sinf(t_ * 2.3f); quick = 10;
            break;
        }
    }
    foot_ = (act == Act::Walk || act == Act::Run) && static_cast<int>(was / 3.1416f) != static_cast<int>(phase_ / 3.1416f);
    const float before = up_, leaned = lean_;
    for (int i = 0; i < 2; ++i) { feet_[i].x = ease(feet_[i].x, to[i].x, dt * quick); feet_[i].y = ease(feet_[i].y, to[i].y, dt * quick); feet_[i].pitch = ease(feet_[i].pitch, to[i].pitch, dt * quick); }
    up_ = ease(up_, up, dt * quick);
    lean_ = ease(lean_, lean, dt * quick);
    side_ = ease(side_, shift, dt * quick);
    // The head turns first, at a speed the eye can follow, and the body comes after it
    const float todo = (act == Act::Cheer || act == Act::Dance || act == Act::Alert ? 0 : dir) - face_;
    face_ += std::clamp(todo, -dt * 7, dt * 7) * std::min(1.f, .25f + fabsf(todo) * 2);
    body_ = ease(body_, face_, dt * 16);
    // Springs, in small steps so they stay calm at a low frame rate
    for (float left = dt; left > 0; left -= .008f) {
        const float h = std::min(left, .008f);
        squashV_ += ((stretch - squash_) * 420 - squashV_ * 17) * h;
        squash_ += squashV_ * h;
        aerialV_ += ((-lean_ * .6f - (fast ? side * .5f : 0) - aerial_) * 170 - aerialV_ * 6) * h;
        aerial_ += aerialV_ * h;
    }
    aerialV_ += (up_ - before) * .35f * (face_ < 0 ? -1 : 1) - (lean_ - leaned) * 9 + squashV_ * dt * 2;
    squash_ = std::clamp(squash_, -.34f, .3f);
    aerial_ = std::clamp(aerial_, -1.3f, 1.3f);
}

// A round rod with a light along its upper side
void rod(const Pen& p, float x0, float y0, float x1, float y1, float r, uint32_t rgb)
{
    const float dx = x1 - x0, dy = y1 - y0, len = std::max(.01f, dx * dx + dy * dy), per = 1 / len, lamp = 1 / std::max(1.f, r);
    for (int y = floorf(std::min(y0, y1) - r); y <= std::max(y0, y1) + r + 1; ++y)
        for (int x = floorf(std::min(x0, x1) - r); x <= std::max(x0, x1) + r + 1; ++x) {
            const float t = std::clamp(((x - x0) * dx + (y - y0) * dy) * per, 0.f, 1.f), ex = x - x0 - dx * t, ey = y - y0 - dy * t, d2 = ex * ex + ey * ey;
            if (d2 > (r + .5f) * (r + .5f)) continue;
            const float d = sqrtf(d2);
            const float lit = -(ex * .5f + ey * .85f) * lamp;
            p.dot(x, y, to565(lit > 0 ? mix(rgb, 0xFFFFFF, lit * .55f) : mix(rgb, 0, -lit * .6f)), std::min(1.f, r + .5f - d) * 32);
        }
}

void Buddy::drawCourier(const Pen& p, float x, float y, float size, const uint8_t* sprites, bool mirror) const
{
    // Its parts are views of a round model (tools/art/courier.py), so it really turns. The places of eyes, arms and
    // legs are worked out in the same space: `out` to its left or right, `on` the way it looks
    constexpr float DOT = .142f, RAD = TURN * 3.1416f / 180;  // dots per unit of the model
    struct View { int i; float way, c, s; };  // which picture, which way round, and the turn itself
    auto view = [](float turn) {
        const int i = std::min<int>(VIEWS - 1, lroundf(fabsf(turn) * (VIEWS - 1)));
        const float a = i * RAD / (VIEWS - 1);
        return View{i, turn < 0 ? -1.f : 1.f, cosf(a), sinf(a)};
    };
    const float k = size / 46, legs = 7, px = size * .78f / 44, unit = DOT * px;
    const bool asleep = act_ == Act::Sleep, sad = act_ == Act::Sad, cheer = act_ == Act::Cheer, dance = act_ == Act::Dance, happy = cheer || dance, air = act_ == Act::Air, run = act_ == Act::Run, steps = run || act_ == Act::Walk;
    if (mirror) for (int j = -3; j <= 3; ++j) for (int i = -17; i <= 17; ++i) if (i * i + j * j * 30 < 289) p.dot(lroundf(x + i * k), y - 1 + j, 0, 17);
    const float glance = act_ == Act::Idle ? sinf(t_ * .8f) * (frac(t_ / 11) < .55f ? .3f : .06f) : 0;  // looks around when it has nothing to do
    const View b = view(body_ + glance * .25f), h = view(face_ + glance);
    const Sprite head = sprite(sprites, HEAD + h.i), coat = sprite(sprites, COAT + b.i), sleeve = sprite(sprites, ARM);
    const float tall = 1 + squash_, wide = 1 / sqrtf(tall);
    const float c = cosf(lean_), sn = sinf(lean_), bx = x + side_ * k, by = y - (legs * (1 + std::min(0.f, squash_) * 1.5f) + up_) * k;  // the hem
    const float neck = 160 * unit * tall, hx = bx + neck * sn, hy = by - neck * c, nod = lean_ * .5f + aerial_ * .3f * (1 - h.s * .5f) + (asleep ? .16f * sinf(t_ * .7f) : 0);  // the head swings after the body
    const float hc = cosf(nod), hs = sinf(nod), chin = head.h - 9 * DOT, hem = coat.h - 8 * DOT;
    if (mirror) {
        const float low = y + 3 + (legs + up_) * k * .7f;
        place(p, coat, {bx, low, coat.w / 2.f, hem, px * wide * b.way, -px * tall, c, -sn}, 32, true, t_ * 3, plain);
        place(p, head, {bx, low + neck, head.w / 2.f, chin, px * wide * h.way, -px * tall, c, -sn}, 32, true, t_ * 3, plain);
    }
    auto arm = [&](int i) {
        const float s = i ? 1 : -1, back = s * b.way * b.s;  // more than 0: on the far side
        float on = 0, out = .42f;  // how far it is raised forward, and aside
        if (steps) { on = -cosf(phase_ + i * 3.1416f) * (run ? 1.05f : .5f); out = run ? .3f : .25f; }
        else if (air) { on = 2.3f - .9f * std::clamp(fall_ / 430, -1.f, 1.f) + .35f * sinf(t_ * 22 + i) * std::max(0.f, fall_ / 430); out = .6f; }
        else if (cheer) { on = 2.7f; out = .55f + .3f * sinf(t_ * 13 + i); }
        else if (dance) { on = 1.5f + 1.1f * sinf(t_ * 6.3f + i * 3.1416f); out = .7f; }
        else if (act_ == Act::Alert) { on = 2.6f; out = .5f + .15f * sinf(t_ * 40 + i); }
        else if (asleep || sad) out = .2f;
        else out += .05f * sinf(t_ * 2.3f) + std::max(0.f, squash_) * 1.5f;
        const float dx = s * sinf(out) * b.c + sinf(on) * b.s * b.way, dy = cosf(out) * cosf(on), len = std::clamp(sqrtf(dx * dx + dy * dy), .6f, 1.f), a = lean_ - atan2f(dx, dy);
        const float ox = s * 58 * unit * b.c * wide, up = 138 * unit * tall;
        place(p, sleeve, {bx + up * sn + ox * c, by - up * c + ox * sn, sleeve.w / 2.f, 14 * DOT, px, px * len, cosf(a), sinf(a)}, back > .3f ? 22 : 32, false, 0, plain);
    };
    const int behind = b.way > 0 ? 1 : 0;
    if (b.s > .3f) arm(behind);
    for (int n = 0; n < 2; ++n) {
        const int i = n ? 1 - behind : behind;  // the far leg first
        const Foot& f = feet_[i];
        const float s = i ? 1 : -1, fx = x + f.x * k * .8f, fy = y - f.y * k;
        const int shade = !n && b.s > .5f ? 21 : 32;
        const View v = view(std::clamp(body_ + s * .25f * b.c, -1.f, 1.f));  // toes a little outward
        const Sprite boot = sprite(sprites, BOOT + v.i);
        rod(p, bx + s * (1.5f + 3 * b.c) * k, by - 2, fx, fy - 7 * k, 2.2f * k, shade < 32 ? 0xA09078 : 0xF0D8B8);
        place(p, boot, {fx, fy, boot.w / 2.f, static_cast<float>(boot.h), px * 1.1f * v.way, px * 1.1f, cosf(f.pitch), sinf(f.pitch)}, shade, false, 0, plain);
    }
    place(p, coat, {bx, by, coat.w / 2.f, hem, px * wide * b.way, px * tall, c, sn}, 32, false, 0, plain);
    if (b.s <= .3f) arm(behind);
    arm(1 - behind);
    // Its face is a dark round glass with two lights for eyes on it
    const bool shut = !asleep && !happy && frac(t_ / 3.9f) < .035f;
    const uint32_t glow = act_ == Act::Alert ? 0xFF5060 : 0x6CFFE2;
    const uint16_t lamp = to565(glow), soft = to565(mix(glow, 0x06141C, .55f)), white = 0xFFFF;
    const float cy = (176 + 10) * DOT + (air ? fall_ / 430 * 1.8f : 0) + (sad ? 1.5f : 0);
    struct Spot { float u, thin; };  // where something on the glass is in the picture, and how narrow it looks from here
    auto on = [&](float out) { const float z = 150 * sqrtf(1 - out * out / 24025); return Spot{head.w / 2.f + (out * h.c + z * h.s) * DOT, (z * h.c - out * h.s) / 150}; };
    const Spot eye[2] = {on(-44), on(44)}, mouth = on(0);
    place(p, head, {hx, hy, head.w / 2.f, chin, px * wide * h.way, px * tall, hc, hs}, 32, false, 0, [&](int fu, int fv, uint16_t& color) {
        const int red = color >> 11, other = std::min(color >> 6 & 31, color & 31);
        const float u = fu / 65536.f + .5f, ey = fv / 65536.f + .5f - cy;
        if (red - other > 6 || fabsf(ey) > 9) return;  // the hood and the rim
        for (int i = 0; i < 2; ++i) {
            if (eye[i].thin < .12f) continue;
            const float ex = (u - eye[i].u) / eye[i].thin;
            if (asleep || shut) { if (fabsf(ex) < 3.4f && fabsf(ey - 1) < .9f) color = asleep ? soft : lamp; }
            else if (happy) { const float d = sqrtf(ex * ex + (ey - 2.2f) * (ey - 2.2f)); if (ey < 2.4f && fabsf(d - 3.4f) < 1.1f) color = lamp; }  // smiling eyes
            else {
                const float d = ex * ex / 9.6f + ey * ey / 15.2f;
                if (sad && ey < -1.6f + (i ? ex : -ex) * .45f) continue;
                if (d < 1) color = (ex + 1) * (ex + 1) + (ey + 1.7f) * (ey + 1.7f) < 1.7f ? white : lamp;
                else if (d < 1.5f) color = soft;
            }
        }
        if (asleep || mouth.thin < .15f) return;
        const float mx = (u - mouth.u) / mouth.thin, my = ey - 4.6f;  // and a tiny mouth
        if (air || act_ == Act::Alert ? mx * mx + my * my < 1.9f : fabsf(mx) < 2.4f && fabsf(my - (sad ? .8f + fabsf(mx) * .5f : .9f - fabsf(mx) * .5f)) < .6f) color = soft;
    });
    if (!asleep) for (const Spot& e : eye) {
        if (e.thin < .12f) continue;
        const float u = (e.u - head.w / 2.f) * px * wide * h.way, v = (cy - chin) * px * tall;
        p.halo(hx + u * hc - v * hs, hy + u * hs + v * hc, 7 * k, glow, 8 * std::min(1.f, .3f + e.thin));
    }
}

void Buddy::drawCrab(const Pen& p, float x, float y, float size, const uint8_t* sprites, bool mirror) const
{
    const float k = size / 46, dir = face_;
    const Sprite shell = sprite(sprites, SHELL), claw = sprite(sprites, CLAW);
    const bool asleep = act_ == Act::Sleep, down = asleep || act_ == Act::Sad, steps = act_ == Act::Walk || act_ == Act::Run, run = act_ == Act::Run;
    if (mirror) for (int j = -3; j <= 3; ++j) for (int i = -25; i <= 25; ++i) if (i * i + j * j * 64 < 625) p.dot(lroundf(x + i * k), y - 1 + j, 0, 17);
    const float tall = 1 + squash_, wide = 1 / sqrtf(tall), high = (down ? 3.5f : 11 * (1 + std::min(0.f, squash_) * 1.5f)) + (down ? 0 : up_);
    const float c = cosf(lean_ * .8f), sn = sinf(lean_ * .8f), bx = x + (side_ + dir * 1.5f) * k, by = y - high * k;  // the middle of its belly
    auto spot = [&](float u, float v, float& ox, float& oy) { u *= k * wide; v *= k * tall; ox = bx + u * c - v * sn; oy = by + u * sn + v * c; };
    auto limb = [&](int part, float x0, float y0, float x1, float y1, float thick, int shade) {  // a piece of leg between two joints
        const Sprite q = sprite(sprites, part);
        const float len = std::max(2.f, sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)));
        place(p, q, {x0, y0, q.w * .1f, q.h / 2.f, len / (q.w * .87f), thick * k / q.h * (x1 < x0 ? -1 : 1), (x1 - x0) / len, (y1 - y0) / len}, shade, false, 0, plain);
    };
    const float cu = shell.w / 2.f, sx = size / shell.w * wide, sy = size / shell.w * tall;
    if (mirror) place(p, shell, {bx, y + 4 + high * k * .8f, cu, static_cast<float>(shell.h) - 1, sx, -sy, c, -sn}, 32, true, t_ * 3, plain);
    // Six legs. Three of them carry it while the others step
    for (int i = 0; i < 6; ++i) {
        const float s = i & 1 ? 1 : -1;
        const int row = i / 2;  // the back ones first
        const float a = phase_ + (i % 2 == row % 2 ? 0 : 3.1416f), turn = frac(a / 6.2832f);
        float fx = s * (33 - row * 6), fy = 0;
        if (steps) { fx += cosf(a) * (run ? 8 : 4.5f) * (dir < 0 ? -1 : 1); fy = turn >= .5f ? sinf((turn * 2 - 1) * 3.1416f) * (run ? 8 : 4) : 0; }
        else if (act_ == Act::Air) { fx = s * (24 - row * 4 + 4 * sinf(t_ * 26 + i)); fy = std::clamp(fall_ / 430, -1.f, 1.f) * -5 + 2 + 2 * sinf(t_ * 21 + i * 2); }
        else if (act_ == Act::Cheer || act_ == Act::Dance || act_ == Act::Alert) fy = std::max(0.f, sinf(t_ * (act_ == Act::Dance ? 6.3f : 13) + i * 2.1f)) * 4 + (act_ == Act::Cheer ? up_ * .8f : 0);
        else if (down) fx = s * (34 - row * 5);
        else if (row == 2 && frac(t_ / 7 + i * .13f) < .07f) fy = 3;  // shuffles a foot
        float hx, hy;
        spot(s * (13 - row * 2), -5.5f, hx, hy);
        const float ex = x + fx * k, ey = y - fy * k - (row == 0 ? 3 * k : row == 1 ? 1.5f * k : 0), kx = hx + (ex - hx) * .7f, ky = std::min(hy, ey - 7 * k) - (down ? 3.5f : 4) * k;
        const int shade = row == 0 ? 17 : row == 1 ? 24 : 32;
        limb(LOWER, kx, ky, ex, ey, 8, shade);
        limb(UPPER, hx, hy, kx, ky, 9, shade);
        p.halo(lroundf(kx), lroundf(ky), 4 * k, 0x30E8FF, shade / 2 + static_cast<int>(5 * sinf(t_ * 5 + i)));  // the knee is powered
    }
    // Claws on short arms, driven by pistons
    const float snap = act_ == Act::Idle ? std::max(0.f, sinf(t_ * 9)) * (frac(t_ / 6) < .2f ? .22f : 0) : 0;
    for (int i = 0; i < 2; ++i) {
        const float s = i ? 1 : -1, beat = steps ? sinf(phase_ + i * 3.1416f) * (run ? .3f : .12f) : act_ == Act::Cheer ? sinf(t_ * 13 + i) * .4f - .25f : act_ == Act::Dance ? sinf(t_ * 6.3f + i * 3.1416f) * .45f : act_ == Act::Alert ? sinf(t_ * 30 + i) * .2f - .2f
                                         : act_ == Act::Air ? -.15f - .45f * std::clamp(fall_ / 430, -.6f, 1.f) : sinf(t_ * 1.7f + i * .8f) * .05f;
        const float turn = (down ? 1.5f : .1f + beat + snap - squash_ * 1.2f) * s + lean_;
        float ax, ay;
        spot(s * 19, -12, ax, ay);
        const float wx = ax + (s * (down ? 6 : 7) + dir * 1.2f) * k, wy = ay + (down ? 4 : -4 - beat * 5) * k;
        limb(UPPER, ax, ay + 1, wx, wy, 6, 28);
        const float px = 27 * k / claw.w;
        place(p, claw, {wx, wy + 1, claw.w * .24f, claw.h - 2.f, px * -s, px, cosf(turn), sinf(turn)}, 32, false, 0, plain);
        p.halo(lroundf(wx), lroundf(wy), 4 * k, 0x30E8FF, 14);
    }
    // Eyes sway on their stalks behind the shell, and look where it goes
    const bool shut = !asleep && frac(t_ / 4.1f) < .03f, red = act_ == Act::Alert;
    const float look = dir * .35f + (act_ == Act::Idle ? .22f * sinf(t_ * .8f) * (frac(t_ / 10) < .5f ? 1 : .3f) : 0);
    for (int i = 0; i < 2; ++i) {
        const float s = i ? 1 : -1, a = lean_ + s * .13f + look + aerial_ * .8f, len = (down ? 5 : 12 - squash_ * 6) * k;
        float ex, ey;
        spot(s * 8.5f, -23.5f, ex, ey);
        const float tx = ex + sinf(a) * len, ty = ey - cosf(a) * len;
        rod(p, ex, ey + 2, tx, ty, 1.3f * k, 0x7A6CA0);
        const float rad = 4.3f * k;
        const uint32_t lamp = asleep ? 0x6A2A58 : red ? 0xFF3040 : 0xFF4FC8;
        if (!asleep) p.halo(tx, ty, 11 * k, lamp, 13);
        for (int v = -rad; v <= rad; ++v) for (int u = -rad - 1; u <= rad + 1; ++u) {
            const float d = (u * u + v * v) / (rad * rad), edge = std::clamp((1.12f - d) * 3, 0.f, 1.f);
            if (edge <= 0) continue;
            if (d > .62f && !asleep) { p.dot(lroundf(tx) + u, lroundf(ty) + v, to565(v < 0 ? 0x9A8CC8 : 0x3A2E58), edge * 32); continue; }  // its housing
            const float shine = std::max(0.f, 1 - ((u + rad * .3f) * (u + rad * .3f) + (v + rad * .35f) * (v + rad * .35f)) / (rad * rad * .35f));
            p.dot(lroundf(tx) + u, lroundf(ty) + v, to565(shut || (asleep && v < 0) ? 0xB9A8C8 : mix(mix(lamp, 0x5A0C48, d * .55f), 0xFFFFFF, shine * .9f)), edge * 32);
        }
    }
    const Map m = {bx, by, cu, static_cast<float>(shell.h) - 1, sx, sy, c, sn};
    const int run1 = static_cast<int>(t_ * 26) % 40;  // current runs through the circuits
    place(p, shell, m, 32, false, 0, [&](int fu, int fv, uint16_t& color) {
        if (fv < at(shell.h * .56f)) return;
        const int r = color >> 11, g = color >> 5 & 63, b = color & 31;
        if (g / 2 > r + 3 && b > r + 3 && ((fu >> 16) + (fv >> 15)) % 40 / 8 == run1 / 8) color = std::min(31, r + 10) << 11 | std::min(63, g + 22) << 5 | std::min(31, b + 11);
    });
}

void Buddy::draw(const Pen& p, float x, float y, float size, const uint8_t* sprites, bool mirror) const
{
    // All lengths in here are for a body 46 dots wide
    if (kind == Kind::Crab) drawCrab(p, x, y, size, sprites, mirror);
    else drawCourier(p, x, y, size, sprites, mirror);
}

void Buddy::draw(uint16_t* panel, int way, float x, float y, float size, const uint8_t* sprites) const
{
    draw(Pen{panel, way, 0, 0, way ? PW : PH, way ? PH : PW}, x, y, size, sprites);
}
}  // namespace city
