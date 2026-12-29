#include <buddy.h>
#include <code.h>
#include <drive.h>
#include <drop.h>
#include <echo.h>
#include <neon.h>
#include <puck.h>
#include <raid.h>
#include <reversi.h>
#include <rivals.h>

#include <array>

#include "game_kit.h"

using namespace gfx;
using audio::Tone;

// Data Drop, Neon Drive, Sky Raid, Echo, Code Breaker, Reversi and Puck Storm.
namespace games {
namespace {
constexpr uint32_t LIME = 0xB6FF3C;

Model& m = model::get();
Big<core::Drop> drop;
Big<core::Drive> drive;
Big<core::Raid> raid;
Big<core::Echo> echo;
Big<core::Code> code;
Big<core::Reversi> reversi;
Big<core::Puck> puck;
core::Goalie goalie;
core::Rng dice;
int slots[4];            // the guess being made in Code Breaker
float flash = 0;         // counts down after something good
char shout[20];          // and what it says
float thinking = 0;
float flip[64];          // chips that are turning over, 1..0

void say(const char* s) { strlcpy(shout, s, sizeof shout); flash = 1.1f; }
void drawShout(int x, int y, uint32_t c, float dt)
{
    if (flash <= 0) return;
    flash -= dt;
    if (!over) title(shout, x, y - (1.1f - flash) * 24, 14, mix(DARK, c, std::min(1.f, flash * 2.5f)), Align::Center);
}

void number(const char* name, int v, int x, int y, uint32_t c)
{
    char b[12];
    text(name, x, y, 16, DIM, Align::Center);
    snprintf(b, sizeof b, "%d", v);
    title(b, x, y + 21, 14, c, Align::Center);
}

// ---- Data Drop ----
constexpr uint32_t BLOCK[] = {CYAN, 0x2F8CFF, YELLOW, MAGENTA, ORANGE, 0x7A6CFF, GREEN, RED, VIOLET, 0xE8EEFF};
}  // namespace

void playDrop(float dt)
{
    constexpr int C = 25, X0 = 8, Y0 = 44;
    static int ax, ay;
    static float down = 0;
    static bool live = false, moved = false, hurry = false;
    if (drop->over()) { if (over == 0) ended(drop->score(), m.bestDrop); over += dt; live = false; if (again()) { begin(DROP); return; } }
    core::Drop::Events e;
    if (one.pressed && !drop->over()) { ax = one.x; ay = one.y; down = 0; live = true; moved = hurry = false; }
    if (live && one.down) {
        down += dt;
        for (; one.x - ax > 22; ax += 22) { drop->move(1); moved = true; }
        for (; ax - one.x > 22; ax -= 22) { drop->move(-1); moved = true; }
        if (moved && !hurry && down > .3f) ay = std::max(ay, one.y - 20);
        hurry = one.y - ay > 34;
    }
    if (live && !one.down) {
        live = false;
        if (hurry && down < .35f) e = drop->slam();  // a flick
        else if (!moved && !hurry && drop->rotate()) audio::tone(Tone::Tap);
        hurry = false;
    }
    if (!e.landed) { e = drop->step(dt, hurry); if (e.landed) live = hurry = false; }  // the next one shouldn't fall fast too
    if (e.landed && !drop->over()) audio::tone(e.cleared > 1 ? Tone::Chime : e.cleared ? Tone::Jump : Tone::Land);
    if (e.cleared) {
        static const char* NAME[] = {"", "CLEAN", "DOUBLE", "TRIPLE", "QUAD", "TOTAL WIPE"};
        say(NAME[std::min(5, e.cleared)]);
        for (int i = 0; i < 9; ++i) burst(X0 + i * C + C / 2, Y0 + 13 * C, 4, BLOCK[random(10)], 260);
    }

    backdrop();
    cutBox(X0 - 4, Y0 - 5, C * drop->COLS + 8, C * drop->ROWS + 9, 0x02030A, 185);
    frame(X0 - 4, Y0 - 5, C * drop->COLS + 8, C * drop->ROWS + 9, 0x7A6CFF);
    for (int c = 1; c < drop->COLS; ++c) box(X0 + c * C, Y0, 1, C * drop->ROWS, 0x5A6A9A, 40);
    for (int r = 0; r < drop->ROWS; ++r)
        for (int c = 0; c < drop->COLS; ++c) if (const int k = drop->at(c, r)) slab(X0 + c * C + 1, Y0 + r * C, C - 1, C, BLOCK[k - 1], 4);
    const auto& p = drop->piece();
    if (!drop->over()) {
        const int ghost = drop->shadow();
        for (int i = 0; i < p.count; ++i) if (const int r = ghost + p.cell[i].y; r >= 0) { const int x = X0 + (drop->x() + p.cell[i].x) * C + 2, y = Y0 + r * C + 1; box(x, y, C - 3, C - 3, BLOCK[p.kind], 60); box(x, y + C - 5, C - 3, 2, BLOCK[p.kind], 170); }
        for (int i = 0; i < p.count; ++i) if (const int r = drop->y() + p.cell[i].y; r >= 0) slab(X0 + (drop->x() + p.cell[i].x) * C + 1, Y0 + r * C, C - 1, C, mix(BLOCK[p.kind], 0xFFFFFF, .15f), 4);
    }
    drawSparks(dt);
    header();
    constexpr int PX = 279;
    glass(244, Y0 - 5, 70, 96, VIOLET);
    text("Next", PX, Y0 + 1, 16, DIM, Align::Center);
    const auto& n = drop->next();
    for (int i = 0; i < n.count; ++i) slab(PX - 7 + n.cell[i].x * 15 - (n.kind == 2 ? 7 : 0), Y0 + 45 + n.cell[i].y * 15, 14, 15, BLOCK[n.kind], 3);
    number("Score", drop->score(), PX, Y0 + 112, TEXT);
    number("Rows", drop->rows(), PX, Y0 + 166, CYAN);
    number("Level", drop->level(), PX, Y0 + 220, YELLOW);
    number("Best", std::max(m.bestDrop, drop->score()), PX, Y0 + 274, DIM);
    if (!drop->rows()) paragraph("Tap to turn. Flick down to drop.", PX, Y0 + 334, 16, DIM, 72, Align::Center);
    drawShout(X0 + C * 9 / 2, Y0 + 150, YELLOW, dt);
    if (drop->over()) soloOver(drop->score(), m.bestDrop);
}

namespace {
// What Neon Drive and Sky Raid are made of. Each picture is painted when it is first needed
struct Gallery {
    neon::Set sets[neon::COUNT];
    // Paints for a moment. False: not all are ready yet, and the screen says so
    bool open(int from, int to)
    {
        const uint32_t began = millis();
        for (int i = from; i <= to; ++i) {
            if (sets[i].size[0].color) continue;
            if (millis() - began > 30) {
                const int x = width() / 2 - 110, y = height() / 2 - 20;
                backdrop();
                header();
                title("LOADING", width() / 2, y, 14, TEXT, Align::Center);
                for (int k = 0; k < 20; ++k) box(x + k * 11, y + 28, 9, 6, k * (to - from + 1) < (i - from) * 20 ? mix(CYAN, MAGENTA, k / 19.f) : 0x2A3050);
                return false;
            }
            neon::paint(sets[i], static_cast<neon::Id>(i), [](size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); });
        }
        return true;
    }
};
Big<Gallery> gallery;
void stamp(int id, float cx, float base, const neon::Look& l = {}) { neon::stamp(target(), way(), gallery->sets[id], cx, base, l); }

// ---- Neon Drive ----
constexpr int HORIZON = neon::HORIZON;
constexpr float DEEP = 9;
float roadBend = 0;
float nearness(float z) { return DEEP / (z + DEEP); }  // 1 at our own bumper, 0 at the horizon
float road(float p) { return 5 + 262 * p; }            // half the width of the road
int roadX(float x, float p) { return lroundf(W / 2 + (x - drive->x() * .8f) * road(p) + roadBend * (1 - p) * (1 - p)); }

// Wet asphalt: half of what is there (the city, upside down) and a little of its own color
[[gnu::optimize("O3")]] void asphalt(uint16_t* p, int n, uint32_t own)
{
    const uint32_t c = (own >> 9 & 0x7800) | (own >> 6 & 0x03E0) | (own >> 4 & 0x000F), two = c | c << 16;
    if (n > 0 && reinterpret_cast<uintptr_t>(p) & 2) { *p = __builtin_bswap16((__builtin_bswap16(*p) >> 1 & 0x7BEF) + c); ++p; --n; }
    auto* q = reinterpret_cast<uint32_t*>(p);  // two dots at once. No color can run over: both halves are at most half
    for (; n > 1; n -= 2, ++q) {
        uint32_t v = *q;
        v = (v >> 8 & 0x00FF00FF) | (v << 8 & 0xFF00FF00);
        v = (v >> 1 & 0x7BEF7BEF) + two;
        *q = (v >> 8 & 0x00FF00FF) | (v << 8 & 0xFF00FF00);
    }
    if (n > 0) { p = reinterpret_cast<uint16_t*>(q); *p = __builtin_bswap16((__builtin_bswap16(*p) >> 1 & 0x7BEF) + c); }
}

void drawRoad(float at)
{
    // Light falls off to both sides of a rail
    auto rail = [](int x, int y, float p, uint32_t c, bool bright) {
        const int core = 1 + lroundf(5 * p), soft = 2 + lroundf(9 * p);
        box(x - core - soft, y, soft, 1, c, 45);
        box(x + core, y, soft, 1, c, 45);
        box(x - core, y, core * 2, 1, bright ? c : mix(DARK, c, .55f));
        if (core > 2) box(x - core / 3, y, std::max(1, core * 2 / 3), 1, mix(c, 0xFFFFFF, bright ? .8f : .3f));
    };
    int cellBefore = 0;
    for (int y = HORIZON + 1; y < H; ++y) {
        const float p = (y - HORIZON) / float(H - HORIZON - 14), z = DEEP / p - DEEP + at;
        const int l = roadX(-1, p), r = roadX(1, p), cell = floorf(z / 8);
        if (cell != cellBefore && p > .05f) {  // lines across the ground, so that you feel the speed there too
            const uint8_t k = std::min(110.f, 30 + 160 * p);
            box(0, y, l, 1, 0xB04CFF, k);
            box(r, y, W - r, 1, 0xB04CFF, k);
        }
        cellBefore = cell;
        // The lamps stand 28 m apart: brighter below each
        const float lamp = fabsf(z / 28 - roundf(z / 28)) * 2, pool = std::max(0.f, 1 - lamp * 1.7f);
        const int x0 = std::max(0, l), x1 = std::min<int>(W, r);
        asphalt(target() + y * W + x0, x1 - x0, mix(cell & 1 ? 0x171B34 : 0x10132A, 0x6A4A58, pool * .55f));
        rail(l, y, p, CYAN, cell & 1);
        rail(r, y, p, MAGENTA, cell & 1);
        if (static_cast<int>(floorf(z / 5)) % 3 == 0) for (const float lane : {-core::Drive::LANE / 2, core::Drive::LANE / 2}) {
            const int w = 1 + lroundf(road(p) * .022f), x = roadX(lane, p) - w / 2;
            box(x - w / 2, y, w * 2, 1, 0x8CA8FF, 60);
            box(x, y, w, 1, 0xE8EEFF);
        }
    }
}

void drawCar(int id, float x, float base, float half, float roll, bool flip = false)  // half: of its width, in dots
{
    neon::Look l;
    l.flip = flip;
    l.wide = l.high = half * 2 / neon::CAR_BODY;
    l.lean = roll;
    stamp(id, x, base + 10 * l.high, l);
}
}  // namespace

void playDrive(float dt)
{
    if (!gallery->open(neon::OWN, neon::GATE)) return;
    if (drive->over()) { if (over == 0) ended(drive->score(), m.bestDrive); over += dt; if (again()) { begin(DRIVE); return; } }
    if (one.down) drive->steer((one.x - W / 2) / 170.f);
#if SIDEDECK_DEV
    if (ui::fake().autopilot) {
        float near = 999;
        bool full[3] = {};
        for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < drive->CARS; ++i) {
            const auto& k = drive->thing(i);
            if (k.kind < 0 || k.kind > 2 || k.z < -drive->LENGTH - 1) continue;
            if (!pass) near = std::min(near, k.z); else if (k.z < near + 8) full[lroundf(k.x / drive->LANE) + 1] = true;
        }
        float best = 9;
        for (int l = 0; l < 3; ++l) if (const float x = (l - 1) * drive->LANE; !full[l] && fabsf(x - drive->x()) < fabsf(best - drive->x())) best = x;
        drive->steer(best);
    }
#endif
    const float before = drive->x();
    const auto e = drive->step(dt);
    static float roll = 0;
    roll += ((drive->x() - before) / std::max(.001f, dt) * .6f - roll) * std::min(1.f, dt * 8);
    char b[20];
    const float carX = W / 2 + drive->x() * 52;
    if (e.cell) { audio::tone(Tone::Jump); say(e.shield ? "SHIELD UP" : "+50"); burst(carX, 250, 14, GREEN); }
    if (e.close) { audio::tone(Tone::Land); snprintf(b, sizeof b, drive->combo() > 1 ? "CLOSE x%d! +%d" : "CLOSE! +20", drive->combo(), drive->combo() * 20); say(b); }
    if (e.crash) { burst(carX, 270, 48, ORANGE, 300); if (!drive->over()) { audio::tone(Tone::Alert); say(drive->shields() > 1 ? "HIT!" : "LAST SHIELD"); } }
    const float at = drive->distance();
    roadBend = 150 * sinf(at * .0031f) + 60 * sinf(at * .0083f);
    // Its nose follows the road, and points where you steer
    static float yaw = 0;
    yaw += (std::clamp(roadBend / 210 * .55f + drive->heading() * 1.1f, -1.f, 1.f) - yaw) * std::min(1.f, dt * 11);

    const int slide = static_cast<int>(floorf(-roadBend * .6f + at * .04f)) % W;  // the city moves aside as the road bends
    if (!scroll(0xD21, slide < 0 ? slide + W : slide, neon::skyline)) backdrop();
    drawRoad(at);

    // Far things first: what stands beside the road, and what drives on it
    struct Item { float z, x; int id; };
    Item items[core::Drive::CARS + 24];
    int n = 0;
    constexpr float APART = 28;
    for (int i = static_cast<int>((at - DEEP * .5f) / APART) + 1; i * APART - at < drive->FAR && n < 20; ++i) {
        const float z = i * APART - at;
        if (i % 9 == 0) { items[n++] = {z, 0, neon::GATE}; continue; }
        for (const int s : {-1, 1}) {
            const int what = (i * 7 + s * 2 + (i >> 2)) & 3;
            items[n++] = {z, s * 1.34f, (i + (s > 0)) & 1 ? neon::LAMP : what == 3 ? neon::PALM : neon::SIGN + what};
        }
    }
    for (int i = 0; i < drive->CARS; ++i) if (const auto& k = drive->thing(i); k.kind >= 0 && k.z > -DEEP * .55f) items[n++] = {k.z, k.x, k.kind == 3 ? neon::CELL : neon::SEDAN + k.kind};
    std::sort(items, items + n, [](const Item& a, const Item& b) { return a.z > b.z; });
    bool drawn = false;
    auto own = [&] {
        drawn = true;
        if (drive->safe() && fmodf(ui::seconds(), .24f) < .1f) return;  // it blinks after a hit
        drawCar(neon::OWN + std::min(4L, lroundf(fabsf(yaw) * 4.4f)), carX, H - 16, road(1) * core::Drive::CAR, -roll * 6, yaw > 0);
    };
    for (int i = 0; i < n; ++i) {
        const Item& k = items[i];
        if (k.z < 0 && !drawn) own();
        const float p = nearness(k.z), y = HORIZON + (H - HORIZON - 14) * p;
        neon::Look l;
        l.strength = std::clamp<int>((drive->FAR - k.z) * .6f, 0, 32);  // fades in at the horizon
        if (k.id >= neon::SEDAN && k.id <= neon::HAULER) { drawCar(k.id, roadX(k.x, p), y, road(p) * core::Drive::CAR, 0); continue; }
        l.wide = l.high = road(p) * (k.id == neon::GATE ? 2.24f / neon::GATE_ROAD : 1 / 180.f);
        l.flip = k.id == neon::LAMP && k.x > 0;
        stamp(k.id, roadX(k.x, p), y + (k.id == neon::CELL ? 4 * p : 3 * l.high), l);
    }
    if (!drawn) own();
    // Rain in the light of the lamps, blown aside by the speed
    const float t = ui::seconds();
    for (int i = 0; i < 26; ++i) {
        const int x = (i * 137 + static_cast<int>(t * 60)) % W, y = 34 + static_cast<int>(i * 71 + t * (330 + i % 5 * 40)) % (H - 40);
        box(x, y, 1, 6 + i % 4, 0xB0C8FF, 70);
    }
    drawSparks(dt);
    snprintf(b, sizeof b, "%d", drive->score());
    header(b);
    cutBox(8, 40, 126, 38, 0x05060F, 170);
    snprintf(b, sizeof b, "%d", static_cast<int>(drive->speed() * 3.6f));
    title(b, 82, 45, 22, 0xFFFFFF, Align::Right);
    text("km/h", 88, 51, 16, 0xC8D4FF);
    const int full = (drive->speed() - 26) / 48 * 14;
    for (int i = 0; i < 14; ++i) box(22 + i * 7, 71, 5, 3, i <= full ? mix(CYAN, MAGENTA, i / 13.f) : 0x2A3050);
    // Shields, and the cells towards the next one
    cutBox(8, 82, 126, 22, 0x05060F, 170);
    for (int i = 0; i < drive->SHIELDS; ++i) {
        const bool on = i < drive->shields();
        stamp(painted(80 + on, CYAN, 25, 25, [on](Ink& k, float x, float y) {
            const float d = std::max(block(x, y, 6, 7, 1), (fabsf(x) + y * .8f - 7.5f) * .75f);
            if (on) k.lay(CYAN, .5f * halo(d, 5)), k.lay(mix(CYAN, 0xFFFFFF, .3f - y * .05f), fill(d));
            else k.lay(0x5A6A9A, line(d + .8f, 1.4f));
        }), 25 + i * 19, 93);
    }
    for (int i = 0; i < drive->CELLS; ++i) box(82 + i * 9, 89, 6, 8, i < drive->cells() ? GREEN : 0x2A3050);
    if (at < 90) { cutBox(W / 2 - 180, 146, 360, 32, 0x05060F, 190); text("Hold a finger where you want to go", W / 2, 151, 20, TEXT, Align::Center); }
    drawShout(W / 2, 200, YELLOW, dt);
    if (drive->over()) soloOver(drive->score(), m.bestDrive);
}

// ---- Sky Raid ----
namespace {
struct Blast { float x, y, age; bool big; };
Big<std::array<Blast, 8>> blasts;
int nextBlast = 0;
void blast(float x, float y, bool big) { (*blasts)[nextBlast++ % 8] = {x, y, 0, big}; }

struct Foe { neon::Id id; int half; };  // half: of the height of its picture
Foe looks(const core::Raid::Foe& k)
{
    switch (k.kind) {
        case core::Raid::Scout: return {neon::SCOUT, 24};
        case core::Raid::Weaver: return {static_cast<neon::Id>(neon::WEAVER + static_cast<int>(k.t * 14) % 4), 24};
        case core::Raid::Gunner: return {neon::GUNNER, 24};
        default: return {neon::TANK, 36};
    }
}
}  // namespace

void playRaid(float dt)
{
    if (!gallery->open(neon::SHIP, neon::RING)) return;
    constexpr int Y0 = 34;
    static float lean = 0;
    static int holdX, holdY;
    static float fromX, fromY;
    if (raid->over()) { if (over == 0) ended(raid->score(), m.bestRaid); over += dt; if (again()) { begin(RAID); return; } }
    // The ship moves as your finger moves, so the finger doesn't have to cover it
    if (one.pressed) { holdX = one.x; holdY = one.y; fromX = raid->x(); fromY = raid->y(); }
    const float was = raid->x();
    if (one.down) raid->aim(fromX + (one.x - holdX) * 1.25f, fromY + (one.y - holdY) * 1.25f);
    int heavy = 0;
    for (int i = 0; i < raid->FOES; ++i) heavy += raid->foe(i).kind == core::Raid::Tank;
    const auto e = raid->step(dt);
    for (int i = 0; i < raid->FOES; ++i) heavy -= raid->foe(i).kind == core::Raid::Tank;
    lean += (std::clamp((raid->x() - was) / std::max(.001f, dt) / 200, -1.5f, 1.5f) - lean) * std::min(1.f, dt * 10);
    if (e.blown) { audio::tone(Tone::Land); blast(e.x, e.y + Y0, heavy > 0); burst(e.x, e.y + Y0, 14, ORANGE, 170); }
    if (e.hit) { audio::tone(raid->over() ? Tone::Lose : Tone::Alert); blast(raid->x(), raid->y() + Y0, raid->over()); burst(raid->x(), raid->y() + Y0, 26, RED, 220); }
    if (e.gift) { audio::tone(Tone::Chime); say("POWER UP"); }
    char b[16];
    if (e.wave) { snprintf(b, sizeof b, raid->wave() % 5 ? "WAVE %d" : "HEAVY %d", raid->wave()); say(b); }

    static float flown = 0;
    flown = fmodf(flown + dt * 46, W);
    const int far = static_cast<int>(flown) % W, side = way();
    if (!scroll(0x5A1D0 + side, side == 1 ? (W - far) % W : far, [side](uint16_t* px) { neon::streets(px, side); })) backdrop();
    const float t = ui::seconds();
    for (int i = 0; i < 16; ++i) {  // the air rushes past
        const int depth = i % 3 + 2, y = static_cast<int>(i * 97 + t * depth * 90) % core::Raid::H;
        box((i * 71) % core::Raid::W, Y0 + y, 1, depth * 4, 0xC8D4FF, 30 + depth * 14);
    }
    // Shadows on the roofs below show how high everything flies
    neon::Look shadow;
    shadow.only = 0;
    shadow.strength = 13;
    shadow.wide = shadow.high = .75f;
    for (int i = 0; i < raid->FOES; ++i) if (const auto& k = raid->foe(i); k.kind >= 0) { const Foe f = looks(k); stamp(f.id, k.x + 16, k.y + Y0 + 24 + f.half * .75f, shadow); }
    const bool here = !raid->over() && (!raid->safe() || fmodf(t, .34f) < .2f);
    const int hull = fabsf(lean) > .45f ? neon::SHIP_LEAN : neon::SHIP;
    neon::Look l;
    l.flip = shadow.flip = lean < 0;
    const float sx = raid->x(), sy = raid->y() + Y0;
    if (here) stamp(hull, sx + 16, sy + 50, shadow);
    for (int i = 0; i < raid->SHOTS; ++i) if (const auto& s = raid->shot(i); s.on) stamp(neon::SHOT, s.x, s.y + Y0 + 16);
    for (int i = 0; i < raid->FOES; ++i) if (const auto& k = raid->foe(i); k.kind >= 0) {
        const Foe f = looks(k);
        stamp(f.id, k.x, k.y + Y0 + f.half);
        if (k.hurt > 0 && !raid->over()) { neon::Look hit; hit.only = 0xFFFF; hit.strength = 20; stamp(f.id, k.x, k.y + Y0 + f.half, hit); }
        if (k.kind == core::Raid::Tank && k.life < 6 && fmodf(t, .4f) < .2f) orb(k.x, k.y + Y0 + 4, 8, RED);  // nearly done
    }
    if (here) {
        for (const int s : {-1, 1}) { neon::Look f; f.high = .55f + random(40) / 100.f; stamp(neon::FLAME, sx + s * (hull == neon::SHIP ? 7 : 5), sy + 27 + 32 * f.high, f); }
        stamp(hull, sx, sy + 32, l);
    }
    if (const auto& g = raid->gift(); g.on) { neon::Look f; f.wide = f.high = 1 + .1f * sinf(t * 8); stamp(neon::GIFT, g.x, g.y + Y0 + 24 * f.high, f); }
    for (int i = 0; i < raid->BOLTS; ++i) if (const auto& s = raid->bolt(i); s.on) stamp(neon::BOLT, s.x, s.y + Y0 + 12);
    for (Blast& k : *blasts) {
        if (k.age >= .5f) continue;
        k.age += dt;
        const float grow = k.age / .5f, size = k.big ? 2 : 1;
        neon::Look f;
        f.wide = f.high = size * (.35f + grow * .9f);
        f.strength = 32 * (1 - grow);
        stamp(neon::RING, k.x, k.y + 32 * f.high, f);
        f.wide = f.high = size * (.6f + grow * .4f);
        f.strength = 40 * (1 - grow * 1.3f);
        if (f.strength > 0) stamp(neon::FLASH, k.x, k.y + 32 * f.high, f);
    }
    drawSparks(dt);
    snprintf(b, sizeof b, "%d", raid->score());
    header();
    cutBox(6, 38, 26 + titleWidth(b, 14), 24, 0x05060F, 170);
    title(b, 18, 43, 14, 0xFFFFFF);
    for (int i = 0; i < raid->lives(); ++i) { neon::Look f; f.wide = f.high = .34f; stamp(neon::SHIP, 306 - i * 21, 61, f); }
    if (raid->wave() == 0) { cutBox(50, 193, 220, 34, 0x05060F, 190); text("Slide anywhere to fly", 160, 199, 20, TEXT, Align::Center); }
    drawShout(160, 170, YELLOW, dt);
    if (raid->over()) soloOver(raid->score(), m.bestRaid);
}

// ---- Echo ----
namespace {
constexpr uint32_t PAD[] = {ORANGE, CYAN, VIOLET, LIME, MAGENTA, 0xE8EEFF};
// Each has its own sign too, so that it works without seeing the colors
float emblem(int i, float x, float y)
{
    switch (i) {
        case 0: { const float d = sqrtf(x * x + y * y); return std::min(fabsf(d - 13) - 2.f, d - 4.5f); }
        case 1: return std::min({block(x + 10, y - 5, 3, 7, 1), block(x, y, 3, 12, 1), block(x - 10, y + 3, 3, 9, 1)});
        case 2: return fabsf((fabsf(x) + fabsf(y) - 13) * .7071f) - 2.2f;
        case 3: { const float v = y - fabsf(x) * .7f; return std::max(fabsf(x) - 14, std::min(fabsf(v + 9), fabsf(v - 1)) * .82f - 2.2f); }
        case 4: return std::min({block(x, y, 2.2f, 14, 1), block(x * .5f + y * .866f, y * .5f - x * .866f, 2.2f, 14, 1), block(x * .5f - y * .866f, y * .5f + x * .866f, 2.2f, 14, 1)});
        default: return fabsf(hexagon(x, y, 12)) - 2.2f;
    }
}
constexpr int PAD_R = 57;  // from the middle to a flat side
const Sprite& pad(int i, bool lit)
{
    return painted(60 + i * 2 + lit, PAD[i], 157, 145, [=](Ink& k, float x, float y) {
        const uint32_t c = PAD[i];
        const float d = hexagon(x, y, PAD_R - 2), mark = emblem(i, x, y), far = sqrtf(x * x + y * y);
        k.lay(c, (lit ? .85f : .16f) * halo(d, 14));
        if (!lit) {  // it stands on a thick foot
            const float low = hexagon(x, y - 7, PAD_R - 2);
            k.lay(mix(0x04050C, c, .22f), fill(low));
            k.lay(c, .5f * line(low + 1, 1.3f));
        }
        k.lay(lit ? mix(0xFFFFFF, c, std::min(1.f, far / 50)) : mix(0x070A18, c, .20f - y * .0022f), fill(d));
        if (!lit && fmodf(y + 200, 4) < 1) k.lay(c, .1f * fill(d + 6));  // fine lines, as on a screen
        k.lay(0xFFFFFF, .10f * fill(d + 6) * std::clamp((-y - x * .4f - 14) / 40, 0.f, 1.f));
        k.lay(lit ? 0xFFFFFF : mix(c, 0xFFFFFF, std::clamp(.15f - (x + 2 * y) / 220, 0.f, .65f)), line(d + 1.5f, 3));
        k.lay(lit ? 0xFFFFFF : c, (lit ? .7f : .4f) * line(d + 9, 1.4f));
        const float corner = fabsf(fmodf(atan2f(y, x) + 6.2832f, 1.0472f));  // brackets at the six corners
        if (corner < .16f || corner > .887f) k.lay(lit ? 0xFFFFFF : c, line(d + 9, 3));
        k.lay(lit ? DARK : c, .5f * halo(mark, 7));
        k.lay(lit ? 0x0A0C18 : mix(c, 0xFFFFFF, .35f), fill(mark));
    });
}
// A ring of light that runs away from a pad
void ripple(int cx, int cy, int r, uint32_t c, int alpha)
{
    const int h = r * 866 / 1000;
    for (int j = -h; j <= h; ++j) {
        const int w = r - abs(j) * r / 2 / h;
        if (abs(j) > h - 2) { box(cx - w, cy + j, w * 2, 1, c, alpha); continue; }
        box(cx - w, cy + j, 3, 1, c, alpha);
        box(cx + w - 2, cy + j, 3, 1, c, alpha);
    }
}
}  // namespace

void playEcho(float dt)
{
    static float glow[6], wave[6] = {9, 9, 9, 9, 9, 9};
    const bool up = tall();
    const int R = 66;
    auto place = [&](int i) { return up ? Point{85 + i % 2 * 150, 122 + i / 2 * 126} : Point{88 + i % 3 * 152, 98 + i / 3 * 121}; };
    if (echo->state() == core::Echo::State::Over) { if (over == 0) ended(echo->score(), m.bestEcho); over += dt; if (again()) { begin(ECHOES); return; } }
    auto play = [&](int i) { audio::tone(static_cast<Tone>(static_cast<int>(Tone::Pad0) + i)); glow[i] = 1; wave[i] = 0; };
    if (const int i = echo->step(dt); i >= 0) play(i);
    if (one.pressed && echo->state() == core::Echo::State::Listening)
        for (int i = 0; i < 6; ++i) {
            const Point c = place(i);
            if (hypotf(one.x - c.x, one.y - c.y) > R) continue;
            if (echo->press(i)) play(i);
            if (echo->state() == core::Echo::State::Pause) say("GOOD");
            break;
        }
    baked(keyOf({0xEC40, uint32_t(way())}), [&] {
        circuitry(0, TOP - 2, width(), height() - TOP + 2, VIOLET, 41);
        const int mx = width() / 2, my = (place(0).y + place(5).y) / 2;
        for (int i = 0; i < 6; ++i) {  // each pad hangs on a cable
            const Point c = place(i);
            for (int k = 0; k <= 100; ++k) { const int x = c.x + (mx - c.x) * k / 100, y = c.y + (my - c.y) * k / 100; box(x - 2, y - 2, 5, 5, mix(DARK, PAD[i], .3f)); }
        }
        for (int i = 0; i < 6; ++i) { const Point c = place(i); stamp(pad(i, false), c.x, c.y); }
    });
    for (int i = 0; i < 6; ++i) {
        const Point c = place(i);
        glow[i] = echo->lit() == i ? 1 : std::max(0.f, glow[i] - dt * 4);
        if (glow[i] > 0) stamp(pad(i, true), c.x, c.y + 2, glow[i]);
        if ((wave[i] += dt) < .45f) for (const int late : {0, 9}) if (const int r = R + wave[i] * 90 - late; r > R) ripple(c.x, c.y + 2, r, mix(PAD[i], 0xFFFFFF, .3f), 230 * (1 - wave[i] / .45f));
    }
    char b[40];
    snprintf(b, sizeof b, "%d", echo->score());
    header(up ? nullptr : b);
    const bool mine = echo->state() == core::Echo::State::Listening;
    snprintf(b, sizeof b, mine ? "Your turn: %d of %d" : echo->state() == core::Echo::State::Showing ? "Watch and listen" : "", echo->done() + 1, echo->length());
    const int by = up ? 446 : 294, shown = std::min(echo->length(), 20), lx = width() / 2 - shown * 6;
    text(b, width() / 2, by, 20, mine ? YELLOW : TEXT, Align::Center);
    for (int i = 0; i < shown; ++i) {  // one lamp for each sound, the last twenty
        const int k = i + echo->length() - shown;
        const bool done = echo->state() == core::Echo::State::Pause || (mine && k < echo->done());
        box(lx + i * 12 + 1, by - 6, 10, 4, done ? GREEN : mine && k == echo->done() ? YELLOW : 0x2C3866);
    }
    drawShout(width() / 2, height() / 2 + 6, GREEN, dt);
    if (over) soloOver(echo->score(), m.bestEcho);
}

// ---- Code Breaker ----
void playCode(float dt)
{
    static constexpr uint32_t SIGN[] = {CYAN, MAGENTA, YELLOW, GREEN, ORANGE, VIOLET};
    static const char* NAME[] = {"1", "2", "3", "4", "5", "6"};  // so that it works without seeing the colors
    const bool up = tall();
    auto sign = [&](int s, int x, int y, int r) {
        const uint32_t color = s < 0 ? 0x6A7CC0 : SIGN[s];
        stamp(painted((s < 0 ? 100 : 200) + r, color, r * 2 + 15, r * 2 + 15, [=](Ink& k, float x, float y) {  // an empty socket, or a cut gem
            const float d = hexagon(y, x, r * .9f);
            if (s < 0) {
                k.lay(color, .2f * halo(d, 5));
                k.lay(mix(0x02030A, color, .03f + std::max(0.f, y / r) * .14f), fill(d));
                k.lay(y > 0 ? color : mix(DARK, color, .45f), line(d + .8f, 1.6f));
                k.lay(color, .5f * fill(hypotf(x, y) - r * .16f));
                return;
            }
            const float flat = hexagon(y, x, r * .62f);
            static constexpr float SHINE[] = {-.30f, -.5f, -.18f, .22f, .55f, .15f};  // of its six sides, clockwise from the lower right
            const float v = SHINE[static_cast<int>((atan2f(y, x) + 6.8068f) / 1.0472f) % 6];
            k.lay(color, .5f * halo(d, 7));
            k.lay(v < 0 ? mix(color, DARK, -v) : mix(color, 0xFFFFFF, v), fill(d));
            k.lay(mix(color, 0xFFFFFF, std::clamp(.22f - (x + y) / (3.f * r), 0.f, .6f)), fill(flat));
            k.lay(0xFFFFFF, .7f * line(d + .6f, 1.3f));
        }), x, y);
        if (s < 0) return;
        title(NAME[s], x + 1, y - (r > 14 ? 7 : 5), r > 14 ? 14 : 10, 0x05060E, Align::Center);
    };
    if (code->over()) { if (over == 0) { if (code->won()) faster(code->count(), m.fast[CODE]); tally(code->won()); } over += dt; if (again()) { begin(CODE); return; } }
    auto lamp = [](int kind, int x, int y) {  // 2: right, 1: somewhere else, 0: neither
        stamp(painted(300 + kind, GREEN, 21, 21, [=](Ink& k, float x, float y) {
            const float d = sqrtf(x * x + y * y) - 5.5f;
            const uint32_t c = kind == 2 ? GREEN : YELLOW;
            if (!kind) { k.lay(0x5A6AA8, .8f * fill(d + 3.5f)); return; }
            k.lay(c, (kind == 2 ? .7f : .3f) * halo(d, 5));
            if (kind == 2) k.lay(mix(c, 0xFFFFFF, .55f - (x + y) * .06f), fill(d)); else k.lay(0x05060E, fill(d)), k.lay(c, line(d + 1, 2.2f));
        }), x, y);
    };
    // The guesses so far
    const int rx = 10, rw = up ? 300 : 236, rh = up ? 29 : 31, rs = up ? 31 : 34;
    ui::page(keyOf({0xC0DE, uint32_t(code->count()), uint32_t(code->over()), code->count() ? uint32_t(code->at(0).sign[0] * 8 + code->at(0).sign[1]) : 9}), [&] {
        circuitry(rx - 6, 35, rw + 12, code->TRIES * rs + 7, GREEN, 63);
        for (int i = 0; i < code->TRIES; ++i) {
            const int y = 40 + i * rs, my = y + rh / 2;
            const bool now = i == code->count() && !code->over(), done = i < code->count();
            cutBox(rx, y, rw, rh, now ? 0x2A2606 : done ? 0x08202A : 0x04060F, now || done ? 225 : 170);
            frame(rx, y, rw, rh, now ? YELLOW : done ? CYAN : 0x3A4880, now ? 255 : done ? 170 : 110);
            const char n[] = {'0', char('1' + i), 0};
            title(n, rx + 10, my - 5, 10, now ? YELLOW : done ? CYAN : 0x4A5A94);
            for (int k = 0; k < 4; ++k) sign(done ? code->at(i).sign[k] : -1, rx + 50 + k * 30, my, 12);
            if (done) for (int k = 0; k < 4; ++k) lamp(k < code->at(i).right ? 2 : k < code->at(i).right + code->at(i).elsewhere ? 1 : 0, rx + 170 + k * 16, my);
        }
    });
    header();
    if (!code->over()) {  // a light sweeps the open row
        const int y = 40 + code->count() * rs, x = fmodf(ui::seconds() * 170, rw + 60) - 30;
        for (int i = 0; i < 30; i += 3) if (x + i > 6 && x + i < rw - 12) box(rx + x + i, y + 2, 3, rh - 4, YELLOW, i * 2);
    }
    if (up) text("Green: right place.  Ring: wrong place.", 160, 291, 16, DIM, Align::Center);
    else paragraph("Green: right place. Ring: wrong place.", 363, 40, 16, DIM, 216, Align::Center);
    // The next one
    const int cx = up ? 160 : 363, sy = up ? 334 : 108;
    for (int k = 0; k < 4; ++k) {
        sign(slots[k], cx - 81 + k * 54, sy, 21);
        ui::hit(cx - 108 + k * 54, sy - 26, 54, 52, [k] { slots[k] = -1; });
    }
    const int py = up ? 390 : 174, step = up ? 50 : 37;
    for (int s = 0; s < 6; ++s) {
        const int x = cx - step * 5 / 2 + s * step;
        sign(s, x, py, up ? 21 : 17);
        ui::hit(x - step / 2, py - 26, step, 52, [s] { for (int& k : slots) if (k < 0) { k = s; break; } });
    }
    const bool full = std::all_of(slots, slots + 4, [](int s) { return s >= 0; });
    ui::button(up ? 10 : 262, up ? 424 : 214, up ? 300 : 202, 48, "Try it", GREEN, [] {
        code->guess(slots);
        std::fill_n(slots, 4, -1);
        audio::tone(code->won() ? Tone::Win : code->over() ? Tone::Lose : Tone::Land);
    }, full && !code->over());
    if (!up) { char b[32]; snprintf(b, sizeof b, "%d tries left", code->TRIES - code->count()); text(b, cx, 270, 18, DIM, Align::Center);
        for (int i = 0; i < code->TRIES; ++i) box(cx - 100 + i * 25, 298, 22, 7, i < code->count() ? 0x1B2138 : code->count() > 5 ? RED : GREEN);
    }
    if (code->over() && over > .5f) {
        char b[40];
        if (code->won() && code->count() > 1) snprintf(b, sizeof b, "%d tries   Best %d", code->count(), m.fast[CODE]);
        else snprintf(b, sizeof b, code->won() ? code->count() == 1 ? "In one try!" : "In %d tries" : "It was %d %d %d %d", code->won() ? code->count() : code->secret(0) + 1, code->secret(1) + 1, code->secret(2) + 1, code->secret(3) + 1);
        soloOver(code->won() ? "CODE CRACKED" : "LOCKED OUT", b);
    }
}

// ---- Reversi ----
void playReversi(float dt)
{
    constexpr int C = 34, BX = 104, BY = 42;
    auto put = [](int sq) {
        const uint64_t t = reversi->turns(sq);
        const int who = reversi->turn();
        if (!reversi->play(sq)) return;
        for (int i = 0; i < 64; ++i) if (t >> i & 1) flip[i] = 1;
        const int w = reversi->winner();
        if (w >= 0) ++matches[REVERSI].wins[w];
        audio::tone(reversi->over() ? (w == 1 && computer ? Tone::Lose : Tone::Win) : Tone::Land);
        if (!reversi->over() && reversi->turn() == who) say("AGAIN");
    };
    if (reversi->over()) { over += dt; if (again()) { matches[REVERSI].first = 1 - matches[REVERSI].first; begin(REVERSI); return; } }
    else if (computer && reversi->turn() == 1) { if ((thinking += dt) > .8f) { thinking = 0; put(reversi->think(m.rival + 1 + (m.rival == 2))); } }
    else if (one.pressed && one.x >= BX && one.x < BX + 8 * C && one.y >= BY && one.y < BY + 8 * C) put((one.y - BY) / C * 8 + (one.x - BX) / C);

    const bool human = !reversi->over() && (!computer || reversi->turn() == 0);
    uint32_t board = keyOf({0x4E7, uint32_t(human), uint32_t(reversi->turn())});
    for (int sq = 0; sq < 64; ++sq) { flip[sq] = std::max(0.f, flip[sq] - dt * 3); board = keyOf({board, uint32_t(reversi->at(sq % 8, sq / 8) * 2 + (flip[sq] > 0))}); }
    auto chip = [](int who) -> const Sprite& { return token(SIDE[who - 1], 14, who == 1 ? Mark::Ring : Mark::Diamond); };
    baked(board, [&] {
        circuitry(0, TOP - 2, W, H - TOP + 2, ORANGE, 87);
        for (int sq = 0; sq < 64; ++sq) {
            const int x = BX + sq % 8 * C, y = BY + sq / 8 * C, who = reversi->at(sq % 8, sq / 8);
            shade(x, y, C, C, 0x08222C, 0x0E3440);
            box(x, y, C, 1, 0x2FA8B8, 120);
            box(x, y, 1, C, 0x2FA8B8, 120);
            box(x + 2, y + 2, 5, 1, 0x6FE8F0, 130);
            box(x + 2, y + 2, 1, 5, 0x6FE8F0, 130);
            if (who && flip[sq] <= 0) stamp(chip(who), x + C / 2, y + C / 2);
        }
        rim(BX - 2, BY - 2, C * 8 + 4, C * 8 + 4, ORANGE);
    });
    header();
    static uint32_t seen = 0;
    static uint64_t moves = 0;
    if (seen != board) { seen = board; moves = 0; for (int sq = 0; human && sq < 64; ++sq) if (!reversi->at(sq % 8, sq / 8) && reversi->turns(sq)) moves |= 1ull << sq; }
    for (int sq = 0; sq < 64; ++sq) {
        const int cx = BX + sq % 8 * C + C / 2, cy = BY + sq / 8 * C + C / 2;
        if (moves >> sq & 1) { stamp(light(SIDE[reversi->turn()], 11), cx, cy, .5f + .3f * sinf(ui::seconds() * 5)); ball(cx, cy, 3, mix(SIDE[reversi->turn()], 0xFFFFFF, .4f)); continue; }
        if (flip[sq] <= 0) continue;
        int who = reversi->at(sq % 8, sq / 8);
        if (flip[sq] > .5f) who = 3 - who;
        const uint32_t c = SIDE[who - 1];
        const int h = std::max(2.f, 14 * fabsf(cosf(flip[sq] * 3.14f)));
        for (int j = -h; j <= h; ++j) { const int w = 14 * sqrtf(1 - j * j / float(h * h + 1)); box(cx - w, cy + j, w * 2 + 1, 1, abs(j) > h - 3 ? mix(c, 0xFFFFFF, .3f) : mix(DARK, c, .5f)); }
    }
    sidePanels({reversi->count(0), reversi->count(1)}, reversi->over() ? -1 : reversi->turn(), reversi->winner(), reversi->over() && reversi->winner() < 0);
    drawShout(W / 2, 170, YELLOW, dt);
}

// ---- Puck Storm ----
void playPuck(float dt)
{
    using P = core::Puck;
    constexpr int TAIL = 8;
    static P::Spot tail[TAIL];
    if (again() && puck->state() == P::State::Over) begin(PUCK);
    if (solo()) {
        if (one.down) puck->aim(0, one.x + 26, one.y);
        const auto w = goalie.puck(*puck, m.rival, dt, dice);
        puck->aim(1, w.x, w.y);
    } else for (int s = 0; s < 2; ++s) if (half[s].down) puck->aim(s, half[s].x + (s == 0 ? 26 : -26), half[s].y);  // in front of the finger, where you can see it
    const auto e = puck->step(dt);
    const auto at = puck->puck();
    if (e.goal >= 0) { audio::tone(puck->state() == P::State::Over ? solo() && puck->winner() ? Tone::Lose : Tone::Win : solo() && e.goal ? Tone::Land : Tone::Chime); burst(e.goal == 0 ? W - 12 : 12, P::MIDDLE, 40, SIDE[e.goal], 300); for (auto& q : tail) q = at; }
    else if (e.hit) audio::tone(Tone::Land);
    else if (e.wall) audio::tone(Tone::Tap);
    if (puck->state() == P::State::Over) over += dt;
    for (int i = TAIL - 1; i > 0; --i) tail[i] = tail[i - 1];
    tail[0] = at;

    baked(keyOf({0x90C, uint32_t(puck->score(0)), uint32_t(puck->score(1)), solo()}), [] {
        circuitry(0, P::TOP, W / 2, P::BOTTOM - P::TOP, CYAN, 15);
        circuitry(W / 2, P::TOP, W / 2, P::BOTTOM - P::TOP, MAGENTA, 19);
        for (int x = 14; x < W; x += 16) for (int y = P::TOP + 14; y < P::BOTTOM - 6; y += 16) box(x, y, 2, 2, 0x5A74D0, 110);  // where the air comes out
        for (int k = 0; k < 6; ++k) for (const int y : {P::TOP + k, P::BOTTOM - 1 - k}) box(0, y, W, 1, 0x8A9AF0, k < 2 ? 255 : 110 - k * 18);
        for (int s = 0; s < 2; ++s) {
            const int up = P::MIDDLE - P::GOAL / 2 - P::TOP;
            for (int k = 0; k < 9; ++k) for (const int y : {int(P::TOP), int(P::MIDDLE + P::GOAL / 2)}) box(s ? W - 1 - k : k, y, 1, up, SIDE[s], k < 4 ? 255 : 150 - k * 16);
            for (int i = 0; i < 40; i += 2) box(s ? W - 42 + i : 40 - i, P::MIDDLE - P::GOAL / 2, 2, P::GOAL, SIDE[s], 4 + i * 2);  // the goal glows
        }
        const Sprite ring = painted(400, 0x7A8CF0, 121, 121, [](Ink& k, float x, float y) {
            const float d = sqrtf(x * x + y * y) - 45;
            k.lay(0x7A8CF0, .4f * halo(fabsf(d), 9));
            k.lay(0xAAB8FF, line(d, 2.4f));
            k.lay(0x7A8CF0, .5f * line(d + 9, 1.2f));
        });
        box(W / 2 - 1, P::TOP, 2, P::BOTTOM - P::TOP, 0x7A8CF0, 150);
        stamp(ring, W / 2, P::MIDDLE);
        for (int s = 0; s < 2; ++s) {
            char b[4];
            snprintf(b, sizeof b, "%d", puck->score(s));
            if (solo()) title(b, W / 2 + (s ? 26 : -26), P::TOP + 28, 22, SIDE[s], Align::Center);
            else turned(b, W / 2 + (s ? 26 : -26), s ? P::BOTTOM - 40 : P::TOP + 40, 22, SIDE[s], s);
        }
    });
    header();
    for (int i = TAIL - 1; i > 0; --i) stamp(light(YELLOW, 13), tail[i].x, tail[i].y, .5f - .06f * i);
    for (int s = 0; s < 2; ++s) stamp(light(SIDE[s], 38), puck->mallet(s).x, puck->mallet(s).y, .45f);
    for (int s = 0; s < 2; ++s) {
        const auto k = puck->mallet(s);
        ball(k.x + 3, k.y + 5, 25, 0x04070C);
        ball(k.x, k.y + 2, 25, mix(DARK, SIDE[s], .4f));
        ball(k.x, k.y - 1, 25, mix(SIDE[s], 0xFFFFFF, .25f));
        ball(k.x, k.y - 1, 23, mix(DARK, SIDE[s], .75f));
        ball(k.x, k.y - 1, 15, mix(DARK, SIDE[s], .4f));
        orb(k.x, k.y - 5, 12, SIDE[s]);
    }
    stamp(light(YELLOW, 22), at.x, at.y, .5f);
    ball(at.x + 2, at.y + 4, 13, 0x04070C);
    ball(at.x, at.y + 1, 13, 0x8A7A10);
    ball(at.x, at.y - 1, 13, 0xFFF6A0);
    ball(at.x, at.y - 1, 11, YELLOW);
    ball(at.x, at.y - 1, 6, 0xB8A810);
    drawSparks(dt);
    if (puck->state() == P::State::Waiting && puck->score(0) + puck->score(1) == 0) { if (solo()) text("Slide to move", 120, 280, 20, CYAN, Align::Center); else for (int s = 0; s < 2; ++s) turned("SLIDE TO MOVE", s == 0 ? 132 : 348, MID, 10, SIDE[s], s); }
    if (puck->state() == P::State::Over) duelOver(puck->winner(), puck->score(0), puck->score(1));
}

void startNew(int id)
{
    const uint32_t seed = esp_random();
    flash = thinking = 0;
    dice = core::Rng(seed);
    switch (id) {
        case DROP: drop->reset(seed); break;
        case DRIVE: drive->reset(seed); break;
        case RAID: raid->reset(seed); for (auto& k : *blasts) k.age = 9; break;
        case ECHOES: echo->reset(seed); break;
        case CODE: code->reset(seed); std::fill_n(slots, 4, -1); break;
        case REVERSI: reversi->clear(matches[REVERSI].first); std::fill_n(flip, 64, 0.f); break;
        case PUCK: puck->reset(seed); goalie = {}; break;
    }
}
}  // namespace games
