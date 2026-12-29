#include "games.h"

#include <breaker.h>
#include <fourline.h>
#include <hopper.h>
#include <ice.h>
#include <quickdraw.h>
#include <rally.h>
#include <rivals.h>
#include <trails.h>
#include <worm.h>

#include "game_kit.h"
#include <buddy.h>

#include "scene.h"

using namespace gfx;
using audio::Tone;

namespace games {
namespace {
struct Info { const char *a, *b; uint32_t color; };
constexpr Info INFO[COUNT] = {{"ROOF", "HOPPER", YELLOW}, {"DATA", "WORM", GREEN}, {"ICE", "BREAKER", CYAN},
                              {"SOLITAIRE", "", MAGENTA}, {"MINE", "FIELD", RED}, {"NEON", "MERGE", 0xB24DFF},
                              {"NEON", "RALLY", CYAN}, {"LIGHT", "TRAILS", MAGENTA}, {"QUICK", "DRAW", YELLOW},
                              {"FOUR IN", "A ROW", GREEN}, {"CHECKERS", "", CYAN}, {"DOTS AND", "BOXES", YELLOW},
                              {"DATA", "DROP", 0x7A6CFF}, {"NEON", "DRIVE", MAGENTA}, {"SKY", "RAID", CYAN}, {"ECHO", "", 0xFF9A3C},
                              {"CODE", "BREAKER", GREEN}, {"REVERSI", "", 0xFF9A3C}, {"PUCK", "STORM", CYAN},
                              {"SUDOKU", "", CYAN}, {"PIXEL", "CODE", MAGENTA}, {"POWER", "GRID", GREEN}, {"BLACKOUT", "", YELLOW}};

Model& m = model::get();
int current = HOPPER;
bool duo = false;  // which half of the menu

core::Hopper hopper;
core::Worm worm;
core::Breaker breaker;
core::Rally rally;
core::Trails trails;
core::QuickDraw quick;
core::FourLine four;
int fourCol = 0, fourRow = -1;
float fourWait = 0;
core::Goalie goalie;
core::Rng dice;
bool paused = false, live[COUNT], alone[COUNT];  // live: left in the middle. alone: against the computer
float countdown = 0, toastFor = 0;
char toastText[64];
float fourDrop = 0;  // how far the last chip still has to fall

}  // namespace

// ---- Shared by all games ----
Touch one, half[2];
float over = 0;

static void readTouch()
{
    ui::Finger f[5];
    const int n = ui::fingers(f);
    const bool was = one.down, wasHalf[2] = {half[0].down, half[1].down};
    one.down = half[0].down = half[1].down = false;
    for (int i = n - 1; i >= 0; --i) {
        if (f[i].y < TOP) continue;  // the bar
        Touch& h = half[f[i].x < W / 2 ? 0 : 1];
        one.down = h.down = true;
        one.x = h.x = f[i].x;
        one.y = h.y = f[i].y;
    }
    one.pressed = one.down && !was;
    for (int s = 0; s < 2; ++s) half[s].pressed = half[s].down && !wasHalf[s];
}

bool again() { return over > .8f && one.pressed; }

static_assert(COUNT <= Model::GAMES);
static bool counted = false, beaten = false, improved = false;  // the result is in; a new best; and there was one before
bool computer = true;
Match matches[COUNT];
bool solo() { return computer && current != QUICK; }
static bool rivals(int id) { return id == RALLY || id == TRAILS || id == FOUR || id == CHECKERS || id == DOTS || id == REVERSI || id == PUCK; }
// These don't wait for you
static bool rushes(int id) { return id == HOPPER || id == WORM || id == BREAKER || id == RALLY || id == TRAILS || id == QUICK || id == DROP || id == DRIVE || id == RAID || id == ECHOES || id == PUCK; }

void toast(const char* s) { strlcpy(toastText, s, sizeof toastText); toastFor = 2.6f; }

void begin(int id)
{
    if (id != current) forget();
    current = id;
    over = 0;
    paused = live[id] = counted = beaten = improved = false;
    if (alone[id] != computer) matches[id] = {};
    alone[id] = computer;
    countdown = toastFor = 0;
    noSparks();
    one = half[0] = half[1] = {true};  // the finger that got us here doesn't count
    const uint32_t seed = esp_random();
    dice = core::Rng(seed);
    switch (id) {
        case HOPPER: hopper.reset(seed); break;
        case WORM: worm.reset(seed); break;
        case BREAKER: breaker.reset(seed); break;
        case RALLY: rally.reset(seed); goalie = {}; break;
        case TRAILS: trails.reset(); break;
        case QUICK: quick.reset(seed); break;
        case FOUR: four.clear(matches[FOUR].first); fourRow = -1; fourWait = fourDrop = 0; break;
        default: id < DROP ? startTable(id) : id < SUDOKU ? startNew(id) : startPuzzle(id); break;
    }
}

void start(int id)
{
    if (!live[id] || (rivals(id) && alone[id] != computer)) { begin(id); return; }
    if (id != current) forget();
    current = id;
    over = countdown = toastFor = 0;
    noSparks();
    one = half[0] = half[1] = {true};
    paused = rushes(id);
}

void away() { if (live[current] && rushes(current)) paused = true; }
void pause() { if (!paused) { paused = true; countdown = 0; audio::tone(Tone::Tap); } }

void header(const char* right)
{
    char b[32];
    snprintf(b, sizeof b, *INFO[current].b ? "%s %s" : "%s", INFO[current].a, INFO[current].b);
    ui::bar(b, INFO[current].color);
    if (right) title(right, ui::barEnd() - (turns() ? 4 : 16), 8, 14, TEXT, Align::Right);
}

void ended(int score, int& best)
{
    audio::tone(score > best ? Tone::Win : Tone::Lose);
    beaten = score > best;
    improved = beaten && best;
    if (beaten && best) audio::say(core::Line::NewRecord, 1.1f);
    if (score > best) { best = score; storage::saveSettings(); }
}

bool faster(int value, int& best)
{
    beaten = value > 0 && (!best || value < best);
    improved = beaten && best;
    if (improved) audio::say(core::Line::NewRecord, 1.1f);
    if (beaten) best = value;
    return beaten;
}

void tally(bool won)
{
    if (counted) return;
    counted = true;
    ++m.played[current];
    m.won[current] += won;
    storage::saveSettings();
}

const char* clock(float seconds)
{
    static char b[2][24];
    static int n = 0;
    const int s = std::clamp(seconds, 0.f, 359999.f);
    n = 1 - n;  // two may go into one line
    if (s < 3600) snprintf(b[n], sizeof b[n], "%d:%02d", s / 60, s % 60);
    else snprintf(b[n], sizeof b[n], "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    return b[n];
}

void soloOver(const char* headline, const char* line)
{
    const int x = width() / 2, y = height() / 2 - 56;
    cutBox(x - 150, y, 300, 112, 0x080A16, 225);
    frame(x - 150, y, 300, 112, INFO[current].color);
    glitch(headline, x, y + 18, 22, TEXT, Align::Center);
    static city::Buddy buddy;
    buddy.step(ui::frameSeconds(), beaten || (strcmp(headline, "GAME OVER") && strcmp(headline, "YOU LOSE")) ? city::Buddy::Act::Cheer : city::Buddy::Act::Sad);
    buddy.draw(target(), way(), x, y + 1, 46, art::sprites());
    text(line, x, y + 50, 20, INFO[current].color, Align::Center);
    text(improved ? "New best! Tap to play again" : "Tap to play again", x, y + 78, 18, improved ? YELLOW : DIM, Align::Center);
}

void soloOver(int score, int best)
{
    char b[40];
    snprintf(b, sizeof b, "Score %d   Best %d", score, std::max(score, best));
    soloOver("GAME OVER", b);
}

void sidePanels(const int (&number)[2], int turn, int winner, bool draw)
{
    char b[8];
    if (solo()) {  // one reader: everything the right way up
        for (int s = 0; s < 2; ++s) {
            const int x = s ? 408 : 6;
            if (turn == s) { box(x, TOP + 8, 66, 128, mix(DARK, SIDE[s], .3f)); frame(x, TOP + 8, 66, 128, SIDE[s]); }
            title(s ? "CPU" : "YOU", x + 33, TOP + 20, 14, TEXT, Align::Center);
            snprintf(b, sizeof b, "%d", number[s]);
            title(b, x + 33, TOP + 50, 22, SIDE[s], Align::Center);
            text(turn == s ? s ? "Thinking" : "You play" : "", x + 33, TOP + 92, 16, TEXT, Align::Center, 64);
        }
        if (winner >= 0 || draw) tally(winner == 0);
        char t[32];
        snprintf(t, sizeof t, "Won %d of %d", m.won[current], m.played[current]);
        if (over > 1.1f) soloOver(draw ? "DRAW" : winner == 0 ? "YOU WIN" : "YOU LOSE", t);
        return;
    }
    for (int s = 0; s < 2; ++s) {
        const int x = s == 0 ? 0 : 402;
        if (turn == s) { box(x + 6, TOP + 8, 66, H - TOP - 16, mix(DARK, SIDE[s], .3f)); frame(x + 6, TOP + 8, 66, H - TOP - 16, SIDE[s]); }
        snprintf(b, sizeof b, "%d", number[s]);
        turned(b, s == 0 ? 24 : 456, MID, 22, SIDE[s], s);
        turned(turn == s ? "YOUR TURN" : winner == s ? "YOU WIN" : winner >= 0 ? "YOU LOSE" : draw ? "DRAW" : "", s == 0 ? 52 : 428, MID, 14, TEXT, s);
        if (over > .8f) turned("TAP TO PLAY AGAIN", s == 0 ? 78 : 402, MID, 10, TEXT, s);
    }
}

void duelOver(int winner, int a, int b)
{
    if (solo()) {
        tally(winner == 0);
        char t[40];
        snprintf(t, sizeof t, "%d : %d   Won %d of %d", a, b, m.won[current], m.played[current]);
        soloOver(winner == 0 ? "YOU WIN" : "YOU LOSE", t);
        return;
    }
    for (int s = 0; s < 2; ++s) {
        const int x = s == 0 ? 0 : W / 2;
        box(x, TOP, W / 2, H - TOP, winner == s ? mix(DARK, SIDE[s], .35f) : DARK, 215);
        turned(winner < 0 ? "DRAW" : winner == s ? "YOU WIN" : "YOU LOSE", s == 0 ? 110 : 370, MID, 22, winner == s ? 0xFFFFFF : SIDE[s], s);
        if (over > .8f) turned("TAP TO PLAY AGAIN", s == 0 ? 170 : 310, MID, 10, DIM, s);
    }
}

namespace {
void middle() { for (int y = TOP + 6; y < H; y += 20) box(W / 2 - 1, y, 2, 10, 0x5468B8), box(W / 2 - 4, y - 1, 8, 12, 0x5468B8, 40); }
// A field for two: cyan on the left, magenta on the right
void court()
{
    circuitry(0, TOP - 2, W / 2, H - TOP + 2, CYAN, 5);
    circuitry(W / 2, TOP - 2, W / 2, H - TOP + 2, MAGENTA, 9);
    for (int s = 0; s < 2; ++s) {
        for (int i = 0; i < 90; i += 3) box(s ? W - 3 - i : i, TOP, 3, H - TOP, SIDE[s], 46 - i / 2);
        for (int k = 0; k < 6; ++k) box(s ? W / 2 : 0, TOP + k, W / 2, 1, SIDE[s], k < 2 ? 255 : 90 - k * 16), box(s ? W / 2 : 0, H - 1 - k, W / 2, 1, SIDE[s], k < 2 ? 255 : 90 - k * 16);
    }
}

}  // namespace

void scores(int a, int b, int cap)
{
    char t[8];
    snprintf(t, sizeof t, "%d", a);
    if (solo()) {
        title(t, 200, MID - cap / 2, cap, mix(DARK, CYAN, .45f), Align::Center);
        snprintf(t, sizeof t, "%d", b);
        title(t, 280, MID - cap / 2, cap, mix(DARK, MAGENTA, .55f), Align::Center);
        return;
    }
    turned(t, 200, MID, cap, mix(DARK, CYAN, .45f), 0);
    snprintf(t, sizeof t, "%d", b);
    turned(t, 280, MID, cap, mix(DARK, MAGENTA, .55f), 1);
}

namespace {
// ---- One player ----
void playHopper(float dt)
{
    using S = core::Hopper::State;
    if (again() && hopper.state() == S::Over) { begin(HOPPER); hopper.tap(); }
    const bool wasBoosted = hopper.boosted(), wasUp = hopper.airborne();
    if (one.pressed && hopper.state() == S::Running) { hopper.tap(); if (hopper.airborne() != wasUp || hopper.boosted() != wasBoosted) audio::tone(Tone::Jump); }
    else if (one.pressed && hopper.state() == S::Ready) hopper.tap();
    const bool air = hopper.airborne(), leapt = air && !wasUp, fired = hopper.boosted() && !wasBoosted;
#if SIDEDECK_DEV
    if (ui::fake().autopilot) for (const auto& r : hopper.roofs()) {
        const float x = hopper.distance() + core::Hopper::PLAYER_X, left = r.x + r.w - x;
        if (left > 0 && left < hopper.speed() * .06f && x > r.x && !hopper.airborne()) hopper.tap(), live[HOPPER] = true;
    }
#endif
    const int chips = hopper.chips();
    hopper.step(dt);
    if (hopper.chips() > chips) { audio::tone(Tone::Tap); burst(core::Hopper::PLAYER_X, hopper.y() - 24, 8, YELLOW, 120); }
    if (air && !hopper.airborne()) audio::tone(Tone::Land);
    if (hopper.state() == S::Over) { if (over == 0) ended(hopper.score(), m.best); over += dt; }

    if (!scene::towers()) backdrop();
    for (const auto& r : hopper.roofs()) {
        const int x = lroundf(r.x - hopper.distance()), y = lroundf(r.y), w = lroundf(r.w);
        shade(x, y, w, H - y, 0x1A2148, 0x080A18);
        for (int i = 0; i < 8; ++i) box(x + w + i, y + i / 2 + 1, 1, H - y, 0x05060E);  // the side of the house
        box(x, y, w, 3, CYAN);
        box(x, y + 3, w, 6, CYAN, 60);
        slab(x + w * 2 / 3, y - 13, 18, 13, 0x4A58A0, 4);
        for (int row = 0; row < 5; ++row)
            for (int wx = x + 10, k = 0; wx < x + w - 18; wx += 15, ++k) {
                const int id = static_cast<int>(r.x) * 7 + row * 31 + k * 17;
                if (id % 5) box(wx, y + 18 + row * 20, 8, 11, id % 3 ? 0xFFC27A : MAGENTA, id % 4 ? 190 : 90);
            }
    }
    for (const auto& c : hopper.onTheWay()) {
        const int x = lroundf(c.x - hopper.distance());
        if (c.taken || x < -20 || x > W + 20) continue;
        stamp(painted(5, YELLOW, 33, 33, [](Ink& k, float x, float y) {
            const float d = hexagon(x, y, 7);
            k.lay(YELLOW, .6f * halo(d, 9));
            k.lay(mix(0x2A2604, YELLOW, .35f - y * .04f), fill(d));
            k.lay(0xFFFBC0, line(d + 1, 1.8f));
            k.lay(0xFFFFFF, fill(block(x, y, 2, 2, .5f)));
        }), x, lroundf(c.y + 2 * sinf(ui::seconds() * 4 + c.x * .02f)));
    }
    // The jump: a burst of light where it left the ground, fire from the boots, and a ribbon of light behind
    struct Spot { float x, y; };
    static Spot trail[22];
    static float ring = 9, ringX = 0, ringY = 0, jet = 0;
    static bool big = false;
    const float feet = hopper.y() - 3;
    if (hopper.state() == S::Ready) { for (Spot& s : trail) s = {0, 0}; ring = 9; jet = 0; }
    if (hopper.state() == S::Running) {
        std::copy_backward(trail, trail + 21, trail + 22);
        trail[0] = air ? Spot{core::Hopper::PLAYER_X - 6, feet} : Spot{0, 0};
        for (int i = 1; i < 22; ++i) trail[i].x -= trail[i].y ? hopper.speed() * dt : 0;
        ringX -= hopper.speed() * dt;
    }
    if (leapt || fired) { ring = 0; ringX = core::Hopper::PLAYER_X; ringY = feet; big = fired; jet = fired ? .34f : .2f; }
    ring += dt;
    jet = std::max(0.f, jet - dt);
    const uint32_t hot = hopper.boosted() ? MAGENTA : CYAN;
    for (int i = 21; i > 0; --i) {
        const Spot a = trail[i], b = trail[i - 1];
        if (!a.y || !b.y) continue;
        const int k = 22 - i, x0 = lroundf(a.x), x1 = lroundf(b.x);
        for (int x = x0; x < x1; x += 2) {
            const int y = lroundf(a.y + (b.y - a.y) * (x - x0) / std::max(1, x1 - x0)), w = std::min(2, x1 - x);
            box(x, y - k / 4, w, 1 + k / 2, hot, k * 7);
            box(x, y, w, 1 + k / 11, 0xFFFFFF, k * 9);
        }
    }
    if (ring < .4f) {
        const float u = ring / .4f, rx = (big ? 58 : 40) * sqrtf(u), ry = rx * (big ? .8f : .28f), thick = 5 * (1 - u) + 1;
        for (int i = 0; i < 72; ++i) {
            const float a = i * 6.2832f / 72;
            box(lroundf(ringX + cosf(a) * rx), lroundf(ringY + sinf(a) * ry), thick, thick, i % 3 ? hot : 0xFFFFFF, 230 * (1 - u));
        }
    }
    if (jet > 0) {
        const float force = std::min(1.f, jet * 6) * (big ? 1.5f : 1);
        for (int b = 0; b < 2; ++b)
            for (int i = 0; i < 9; ++i) {
                const float u = i / 9.f, r = (5.5f - 4.5f * u) * force;
                ball(lroundf(core::Hopper::PLAYER_X - 6 + b * 11 - i * 2.2f), lroundf(feet + i * 4.2f * force + random(3)), std::max(1, static_cast<int>(r)), u < .25f ? 0xFFFFFF : mix(0xFFE060, hot, u));
            }
    }
    // Dust from boots and landings, and the one who runs
    struct Puff { float x, y, vx, age; };
    static Puff puffs[24];
    static int nextPuff = 0;
    auto dust = [&](int n, float force) { while (n--) puffs[nextPuff++ % 24] = {float(core::Hopper::PLAYER_X) - 4 + random(9), hopper.y() - 1, (random(200) - 100) / 100.f * force, 0}; };
    const bool running = hopper.state() == S::Running;
    if (air && !hopper.airborne()) dust(9, 90);
    for (Puff& p : puffs) {
        if (p.age >= .45f) continue;
        p.age += dt;
        p.x += (p.vx - (running ? hopper.speed() * .55f : 0)) * dt;
        const int r = 2 + p.age * 12;
        ball(lroundf(p.x), lroundf(p.y - p.age * 16), r, mix(0x8FA0D8, 0x141830, p.age / .45f));
    }
    using Act = city::Buddy::Act;
    static city::Buddy buddy;
    buddy.step(dt, hopper.state() == S::Ready ? Act::Idle : hopper.airborne() || !running ? Act::Air : Act::Run, hopper.state() == S::Ready ? 0 : 1, hopper.falling(), running ? hopper.speed() * dt : 0);
    if (buddy.footfall()) dust(1, 20);
    if (hopper.y() < H + 40) buddy.draw(target(), way(), core::Hopper::PLAYER_X, hopper.y() + 1, 42, art::sprites());
    drawSparks(dt);
    char b[16];
    snprintf(b, sizeof b, "%d", hopper.score());
    header(b);
    if (hopper.state() == S::Ready) glitch("TAP TO JUMP", 240, 88, 22, TEXT, Align::Center), text("Again in the air: boost. Chips give 10.", 240, 120, 20, CYAN, Align::Center);
    if (hopper.state() == S::Over) soloOver(hopper.score(), m.best);
}

const Sprite& wormHead(int dx, int dy)  // it looks where it goes
{
    return painted(10 + dx + dy * 2, GREEN, 41, 41, [=](Ink& k, float x, float y) {
        const float u = x * dx + y * dy, v = fabsf(x * dy - y * dx);  // forward, and to the side
        const float d = block(u + 1, v, 11, 9.5f - std::max(0.f, u) * .38f, 4), jaw = block(u - 9, v - 4, 4, 1.6f, 1);
        k.lay(GREEN, .5f * halo(d, 9));
        k.lay(mix(DARK, GREEN, .5f), fill(jaw));
        k.lay(mix(0x0A1A1E, GREEN, .12f - y * .012f), fill(d));
        k.lay(mix(GREEN, 0xFFFFFF, .35f), line(d + 1, 2));
        k.lay(GREEN, .6f * fill(block(u + 5, v, 3.5f, 1, 1)));
        const float eye = block(u - 3 - v * .35f, v - 4.6f, 3.2f, 1.7f, 1.4f);
        k.lay(YELLOW, .6f * halo(eye, 4));
        k.lay(0xFFFBD0, fill(eye));
    });
}
const Sprite& wormPlate(int shade)  // darker towards the tail
{
    return painted(20 + shade, GREEN, 29, 29, [=](Ink& k, float x, float y) {
        const uint32_t c = mix(GREEN, 0x1470C8, shade / 5.f);
        const float d = block(x, y, 8.5f, 8.5f, 3.5f), core = (fabsf(x) + fabsf(y) - 4) * .7071f;
        k.lay(c, .3f * halo(d, 6));
        k.lay(mix(0x0B1420, c, .2f - y * .014f), fill(d));
        k.lay(mix(c, 0xFFFFFF, std::clamp(.1f - (x + y) * .03f, 0.f, .5f)), line(d + 1, 1.8f));
        k.lay(c, .5f * halo(core, 4));
        k.lay(mix(c, 0xFFFFFF, .5f), fill(core));
    });
}
const Sprite& dataCube()
{
    return painted(30, MAGENTA, 45, 45, [](Ink& k, float x, float y) {
        const float d = hexagon(y, x, 7.5f);  // a cube seen from above one corner
        k.lay(MAGENTA, .55f * halo(d, 14));
        const bool top = y < -fabsf(x) * .577f;
        k.lay(top ? 0xFFB0D4 : x < 0 ? 0xE0206E : 0x8A1048, fill(d));
        k.lay(0xFFFFFF, .8f * line(d + .6f, 1.4f));
        const float seam = y < 0 ? fabsf(y + fabsf(x) * .577f) * .866f : fabsf(x);
        k.lay(0xFFFFFF, .6f * fill(d) * line(seam, 1.2f));
    });
}

void playWorm(float dt)
{
    using S = core::Worm::State;
    using D = core::Worm::Dir;
    constexpr int C = 20, Y0 = 38;
    static int ax, ay;
    static bool held = false, swiped = false;
    if (again() && worm.state() == S::Over) { begin(WORM); swiped = held = true; }
    auto toward = [](int dx, int dy) { worm.turn(abs(dx) > abs(dy) ? (dx > 0 ? D::Right : D::Left) : dy > 0 ? D::Down : D::Up); };
    if (one.pressed) { ax = one.x; ay = one.y; held = true; swiped = false; }
    if (held && one.down && std::max(abs(one.x - ax), abs(one.y - ay)) > 22) { toward(one.x - ax, one.y - ay); ax = one.x; ay = one.y; swiped = true; }
    if (held && !one.down) {
        held = false;
        const auto h = worm.body().front();
        if (!swiped) toward(one.x - h.x * C - C / 2, one.y - Y0 - h.y * C - C / 2);  // a tap means "go that way"
    }
    static float eaten = 9, stop = 0;
    static int eatX = 0, eatY = 0;
    static core::Worm::Cell head{}, last{}, tail{};  // tail: where the last one comes from
    const bool prize = worm.bonus() > 0;
    const auto dish = worm.food(), extra = worm.extra();
    const int had = worm.score();
    if (worm.step(dt)) {
        const bool rich = prize && worm.score() - had == worm.EXTRA;
        const auto meal = rich ? extra : dish;
        audio::tone(rich ? Tone::Chime : Tone::Jump);
        eaten = 0;
        eatX = meal.x * C + C / 2;
        eatY = Y0 + meal.y * C + C / 2;
        burst(eatX, eatY, 18, MAGENTA, 170);
    }
    if (worm.state() == S::Over) { if (over == 0) ended(worm.score(), m.bestWorm); over += dt; }

    baked(0x303, [] {
        circuitry(0, Y0 - 6, W, H - Y0 + 6, GREEN, 77);
        for (int y = 0; y < worm.ROWS; ++y) for (int x = y & 1; x < worm.COLS; x += 2) box(x * C, Y0 + y * C, C, C, 0x3C78FF, 14);
        for (int y = 0; y <= worm.ROWS; ++y) for (int x = 0; x <= worm.COLS; ++x) box(x * C - 1, Y0 + y * C, 3, 1, GREEN, 70), box(x * C, Y0 + y * C - 1, 1, 3, GREEN, 70);
        rim(0, Y0 - 2, W, H - Y0 + 2, GREEN);
    });
    char b[16];
    snprintf(b, sizeof b, "%d", worm.score());
    header(b);
    const float t = ui::seconds();
    const auto& body = worm.body();
    const int n = body.size();
    if (worm.state() == S::Ready) tail = last = {body.back().x - 1, body.back().y}, head = body.front(), stop = 0;
    if (!(body.front() == head)) { head = body.front(); tail = last; last = body.back(); }
    if (worm.state() == S::Over) stop = std::min(1.f, stop + dt * 12);
    const float u = std::max(worm.along(), stop);  // it glides from one place to the next
    auto at = [&](int i) { const auto a = body[i], from = i + 1 < n ? body[i + 1] : tail; return Point{static_cast<int>(lroundf((from.x + (a.x - from.x) * u) * C)) + C / 2, static_cast<int>(lroundf((from.y + (a.y - from.y) * u) * C)) + Y0 + C / 2}; };
    const auto f = worm.food();
    const int fx = f.x * C + C / 2, fy = Y0 + f.y * C + C / 2;
    stamp(light(MAGENTA, 24), fx, fy, .3f + .2f * sinf(t * 6));
    stamp(dataCube(), fx, fy + lroundf(1.5f * sinf(t * 3)));
    if (worm.bonus() > 0) {  // a golden one, with the time it has left around it
        const int x = worm.extra().x * C + C / 2, y = Y0 + worm.extra().y * C + C / 2;
        stamp(light(YELLOW, 26), x, y, .5f + .3f * sinf(t * 9));
        orb(x, y, 7, YELLOW);
        for (int i = 0; i < 28 * worm.bonus() / 7; ++i) { const float a = i * .2244f - 1.57f; box(lroundf(x + cosf(a) * 13), lroundf(y + sinf(a) * 13), 2, 2, 0xFFFBC0); }
    }
    if ((eaten += dt) < .35f) for (int i = 0; i < 40; ++i) { const float a = i * .15708f, r = 6 + eaten * 110; box(lroundf(eatX + cosf(a) * r), lroundf(eatY + sinf(a) * r), 2, 2, MAGENTA, 255 * (1 - eaten / .35f)); }
    // A cable through all of it, along the way it went, with light running to the tail
    Point p = at(0);
    for (int i = 1; i <= n; ++i) {
        const Point q = i < n ? Point{body[i].x * C + C / 2, body[i].y * C + C / 2 + Y0} : at(n - 1);
        const int x = std::min(p.x, q.x), y = std::min(p.y, q.y), w = abs(p.x - q.x), h = abs(p.y - q.y);
        box(x - 4, y - 4, w + 9, h + 9, 0x06281C);
        box(x - 1, y - 1, w + 3, h + 3, mix(GREEN, 0x1470C8, i / float(n)));
        p = q;
    }
    for (int i = n - 1; i > 0; --i) {
        const Point q = at(i);
        stamp(wormPlate(i * 5 / n), q.x, q.y);
        if (const float beat = fmodf(t * 9 - i, 7); beat >= 0 && beat < 1) ball(q.x, q.y, 3, 0xFFFFFF);
    }
    const auto neck = n > 1 ? body[1] : tail;
    const Point h = at(0);
    stamp(wormHead(body[0].x - neck.x, body[0].y - neck.y), h.x, h.y);
    drawSparks(dt);
    if (worm.state() == S::Ready) { glitch("SWIPE TO STEER", 240, 96, 22, TEXT, Align::Center); text("or tap where the worm should go", 240, 128, 18, DIM, Align::Center); }
    if (worm.state() == S::Over) soloOver(worm.score(), m.bestWorm);
}

// ---- Ice Breaker ----
struct Shard { float x, y, dx, dy, life; uint32_t color; int size; };
struct Frozen {
    uint16_t blocks[ice::ROWS][ice::STATES][ice::KINDS][ice::W * ice::H];
    Shard shards[90];
    int was[core::Breaker::ROWS][core::Breaker::COLS], next = 0;
    float flash[core::Breaker::ROWS][core::Breaker::COLS], tail[core::Breaker::BALLS][14][2], hum = 0;
    Frozen()
    {
        memset(this, 0, sizeof *this);
        for (int r = 0; r < ice::ROWS; ++r) for (int s = 0; s < ice::STATES; ++s) for (int k = 0; k < ice::KINDS; ++k) ice::block(blocks[r][s][k], r, static_cast<ice::State>(s), k);
    }
};
Big<Frozen> frozen;

float chance(int n) { const float s = sinf(n * 91.7f + 3.1f) * 43758.5f; return s - floorf(s); }

// A soft light: strong in the middle, nothing at r
void glow(int cx, int cy, int r, uint32_t rgb, float strength)
{
    for (int y = -r; y <= r; ++y)
        for (int x = -r; x <= r; x += 2) {
            const float d = 1 - sqrtf(x * x + y * y) / r;
            if (d > .05f) box(cx + x, cy + y, 2, 1, rgb, 255 * strength * d * d);
        }
}

// A dark cave of ice with a neon grid on its floor
void iceCave()
{
    shade(0, 31, W, 200, 0x0A2444, 0x070A1E);
    shade(0, 231, W, H - 231, 0x070A1E, 0x0C1236);
    for (int i = 0; i < 9; ++i) {  // big splinters in the back wall
        const int x = i * 58 - 20 + 30 * chance(i), lean = 40 * chance(i + 20) - 20, w = 22 + 30 * chance(i + 40);
        for (int y = 31; y < 231; ++y) { const int in = (y - 31) * w / 420; box(x + in + lean * (y - 31) / 200, y, w - 2 * in, 1, 0x3C8CD0, 26 * (231 - y) / 200 + 3); box(x + in + lean * (y - 31) / 200, y, 1, 1, 0x9FE4FF, 60 * (231 - y) / 200); }
    }
    for (int i = 0; i < 7; ++i) box(0, 232 + i * i * 2 + i, W, 1, CYAN, 26 + i * 7);
    for (int i = -12; i <= 12; ++i) for (int y = 232; y < H; ++y) box(W / 2 + i * (14 + (y - 232) * 34 / 88), y, 1, 1, MAGENTA, 12 + (y - 232) * 2 / 3);
    for (int side = 0; side < 2; ++side) for (int i = 0; i < 44; ++i) {  // frost grows in from the walls
        const int y = 31 + i * 6, len = 2 + 9 * chance(i + side * 60 + 200) * chance(i + 300);
        for (int k = 0; k < len; ++k) box(side ? W - 1 - k : k, y - (len - k) / 3, 1, 1 + (len - k) * 2 / 3, mix(0xE8FBFF, 0x3C8CD0, k / float(len)), 130);
    }
    for (int x = 0; x < W;) {  // icicles
        const int w = 4 + 7 * chance(x + 500), len = 3 + 15 * chance(x + 600) * chance(x + 700);
        for (int k = 0; k < len; ++k) {
            const int half = std::max(1, w * (len - k) / len), at = x + (w - half) / 2;
            box(at, 32 + k, half, 1, mix(0xDDF6FF, 0x2F78B8, k / float(len)), 235);
            box(at, 32 + k, 1, 1, 0xFFFFFF, 200);
        }
        x += w;
    }
}

void shatter(int x, int y, uint32_t color, int count)
{
    for (int i = 0; i < count; ++i) {
        Shard& s = frozen->shards[frozen->next++ % std::size(frozen->shards)];
        const auto r = [] { return (esp_random() & 1023) / 1023.f; };
        s = {x + (r() - .5f) * 38, y + (r() - .5f) * 10, (r() - .5f) * 210, -110 * r() + 20, .5f + .5f * r(), i % 3 ? mix(0xBFEFFF, 0xFFFFFF, r()) : color, 2 + static_cast<int>(4 * r())};
    }
}

void playBreaker(float dt)
{
    using S = core::Breaker::State;
    static bool aiming = false;
    if (again() && breaker.state() == S::Over) begin(BREAKER);
    if (one.pressed) aiming = true;
    if (one.down && aiming) breaker.aim(one.x);
    if (!one.down && aiming) { aiming = false; breaker.launch(); }
#if SIDEDECK_DEV
    if (ui::fake().autopilot && breaker.state() != S::Over) {
        float x = breaker.x(), low = 0;
        for (int i = 0; i < breaker.BALLS; ++i) if (const auto& b = breaker.ball(i); b.on && b.dy > 0 && b.y > low) low = b.y, x = b.x;
        if (low < 200 && breaker.gift().kind >= 0) x = breaker.gift().x;
        breaker.launch();
        breaker.aim(x + 28 * sinf(ui::seconds() * 3));
    }
#endif
    const auto e = breaker.step(dt);
    static constexpr uint32_t GIFT[] = {CYAN, YELLOW, GREEN, MAGENTA};
    static const char *GIFT_NAME[] = {"WIDE PADDLE", "MORE BALLS", "SLOW MOTION", "EXTRA LIFE"}, *caught = "";
    static float told = 0;
    if (breaker.state() == S::Ready) told = 0;
    if (e.gift >= 0) { caught = GIFT_NAME[e.gift]; told = 1.2f; burst(breaker.paddle(), breaker.PADDLE_Y, 24, GIFT[e.gift], 220); }
    if (e.cleared || e.gift >= 0) audio::tone(Tone::Chime);
    else if (e.broke) audio::tone(Tone::Jump);
    else if (e.bounce) audio::tone(Tone::Tap);
    if (e.lost && breaker.state() != S::Over) audio::tone(Tone::Land);
    if (breaker.state() == S::Over) { if (over == 0) ended(breaker.score(), m.bestIce); over += dt; }

    Frozen& f = *frozen;
    baked(0x1CE, iceCave);
    char b[24];
    snprintf(b, sizeof b, "%d", breaker.score());
    header(b);

    // What just broke or cracked
    for (int r = 0; r < breaker.ROWS; ++r)
        for (int c = 0; c < breaker.COLS; ++c) {
            const int left = e.cleared && f.was[r][c] ? 0 : breaker.block(c, r), x = breaker.blockX(c), y = breaker.blockY(r);
            if (e.broke && left < f.was[r][c]) { shatter(x + breaker.BLOCK_W / 2, y + 8, ice::GLOW[r], left ? 5 : 14); f.flash[r][c] = 1; }
            f.was[r][c] = breaker.block(c, r);
        }
    for (int r = 0; r < breaker.ROWS; ++r)
        for (int c = 0; c < breaker.COLS; ++c) {
            const int left = breaker.block(c, r), x = breaker.blockX(c), y = breaker.blockY(r);
            if (left) {
                const uint16_t* from = f.blocks[r][left > 1 ? ice::Armour : breaker.armoured(r) ? ice::Cracked : ice::Clear][(c * 3 + r) % ice::KINDS];
                for (int j = 0; j < ice::H; ++j) {
                    uint16_t* to = target() + (y + j) * W + x;
                    for (int i = 0; i < ice::W; ++i, ++from) if (*from) to[i] = *from;
                }
                const int shine = static_cast<int>(fmodf(ui::seconds() * 190, 1500)) - y - r * 8;  // a light runs over the wall now and then
                if (shine > x + 5 && shine < x + ice::W - 7) for (int j = 1; j < 15; ++j) box(shine - j / 2, y + j, 4, 1, 0xFFFFFF, 90);
            }
            if (float& k = f.flash[r][c]; k > 0) { cutBox(x - 1, y - 1, ice::W + 2, 18, 0xE8FBFF, 200 * k); k -= dt * 6; }
        }

    // Lives and level, below the paddle's way
    for (int i = 0; i < breaker.lives(); ++i) orb(12 + i * 13, 313, 4, MAGENTA);
    snprintf(b, sizeof b, "LEVEL %d", breaker.level());
    title(b, 472, 308, 10, 0x9FC4E8, Align::Right);

    // The paddle: dark metal, a line of light, and a jet at each end
    if (e.bounce && breaker.y() > 250) f.hum = 1;
    f.hum = std::max(0.f, f.hum - dt * 4);
    const int w = breaker.width(), px = static_cast<int>(breaker.paddle()) - w / 2, py = breaker.PADDLE_Y;
    for (int i = 0; i < 6; ++i) box(px + 4 + i * 3, py + 11 + i, w - 8 - i * 6, 1, CYAN, (70 + 90 * f.hum) * (6 - i) / 6);
    cutBox(px, py, w, 12, 0x141C3C);
    box(px + 4, py, w - 10, 1, mix(CYAN, 0xFFFFFF, .6f));
    box(px + 12, py + 4, w - 24, 3, mix(CYAN, 0xFFFFFF, .25f + .75f * f.hum));
    box(px + 12, py + 3, w - 24, 5, CYAN, 70);
    for (const int x : {px + 3, px + w - 9}) { box(x, py + 3, 6, 6, MAGENTA); box(x + 1, py + 4, 3, 2, 0xFFC4F0); }

    if (breaker.wide() > 0 && breaker.wide() < 3 && fmodf(breaker.wide(), .4f) < .2f) frame(px - 2, py - 2, w + 4, 16, 0xFFFFFF);  // nearly over

    if (const auto& g = breaker.gift(); g.kind >= 0) {  // a capsule falls
        const uint32_t c = GIFT[g.kind];
        const int x = lroundf(g.x), y = lroundf(g.y);
        stamp(light(c, 24), x, y, .6f + .3f * sinf(ui::seconds() * 10));
        stamp(painted(70 + g.kind, c, 45, 33, [c, kind = g.kind](Ink& k, float x, float y) {
            const float d = block(x, y, 14, 8, 7);
            float mark = 9;
            if (kind == core::Breaker::Wide) mark = std::min(block(x, y, 7, 1.2f, .5f), std::max(fabsf(fabsf(fabsf(x) - 7) + fabsf(y)) - 3, 5 - fabsf(x)));
            else if (kind == core::Breaker::Split) mark = std::min({hypotf(x, y + 2.5f), hypotf(x - 5, y - 2), hypotf(x + 5, y - 2)}) - 2;
            else if (kind == core::Breaker::Slow) mark = std::min(fabsf(hypotf(x, y) - 5) - .8f, std::max(fabsf(x) - .7f, std::max(-y - 4, y)));
            else mark = std::min(block(x, y, 5, 1.4f, .3f), block(x, y, 1.4f, 5, .3f));
            k.lay(c, .5f * halo(d, 7));
            k.lay(mix(DARK, c, .3f - y * .02f), fill(d));
            k.lay(mix(c, 0xFFFFFF, .3f), line(d + 1, 1.8f));
            k.lay(0xFFFFFF, fill(mark));
        }), x, y);
    }

    // The balls are hot: they glow and leave a trail
    constexpr int TAIL = std::size(f.tail[0]);
    for (int n = 0; n < breaker.BALLS && breaker.state() != S::Over; ++n) {
        const auto& ball_ = breaker.ball(n);
        auto& tail = f.tail[n];
        static bool there[core::Breaker::BALLS];
        const bool flies = ball_.on && there[n] && breaker.state() == S::Running && hypotf(tail[0][0] - ball_.x, tail[0][1] - ball_.y) < 60;
        there[n] = ball_.on;
        if (!ball_.on) continue;
        if (flies) { if (dt > 0) { memmove(tail[1], tail[0], sizeof tail - sizeof tail[0]); tail[0][0] = ball_.x; tail[0][1] = ball_.y; } }
        else for (auto& p : tail) { p[0] = ball_.x; p[1] = ball_.y; }
        const int bx = lroundf(ball_.x), by = lroundf(ball_.y);
        for (int i = TAIL - 1; i > 0 && flies; --i) {
            const int s = 9 - i / 2, x = tail[i][0], y = tail[i][1];
            const uint32_t c = mix(0xFF9A3C, breaker.slow() > 0 ? GREEN : MAGENTA, i / 8.f);
            box(x - s / 2, y - s / 2 + 1, s, s - 2, c, 130 * (TAIL - i) / TAIL);
            box(x - s / 2 + 1, y - s / 2, s - 2, s, c, 90 * (TAIL - i) / TAIL);
        }
        glow(bx, by, 15, MAGENTA, .75f);
        ball(bx, by, 5, 0xFF6AC8);
        ball(bx, by, 3, 0xFFFFFF);
    }
    drawSparks(dt);
    if (told > 0) { told -= dt; title(caught, 240, 210 - (1.2f - told) * 20, 14, mix(DARK, 0xFFFFFF, std::min(1.f, told * 3)), Align::Center); }

    for (Shard& s : f.shards) {
        if (s.life <= 0) continue;
        s.life -= dt;
        s.dy += 420 * dt;
        s.x += s.dx * dt;
        s.y += s.dy * dt;
        const uint8_t a = 255 * std::clamp(s.life * 3, 0.f, 1.f);
        for (int j = 0; j < s.size; ++j) box(s.x + j / 2, s.y + j, s.size - j, 1, s.color, a);  // a splinter
    }

    if (breaker.state() == S::Ready) {
        snprintf(b, sizeof b, "LEVEL %d", breaker.level());
        glitch(b, 240, 186, 22, TEXT, Align::Center);
        text("Slide to aim, let go to shoot", 240, 220, 20, 0xBFE6FF, Align::Center);
    }
    if (breaker.state() == S::Over) soloOver(breaker.score(), m.bestIce);
}

void playRally(float dt)
{
    using S = core::Rally::State;
    constexpr int TAIL = 12;
    static float tx[TAIL], ty[TAIL];
    if (again() && rally.state() == S::Over) begin(RALLY);
    if (solo()) { if (one.down) rally.aim(0, one.y); rally.aim(1, goalie.rally(rally, m.rival, dt, dice)); }
    else for (int s = 0; s < 2; ++s) if (half[s].down) rally.aim(s, half[s].y);
    const auto e = rally.step(dt);
    if (e.point) audio::tone(rally.state() == S::Over ? solo() && rally.winner() ? Tone::Lose : Tone::Win : Tone::Land);
    else if (e.hit) audio::tone(Tone::Jump);
    else if (e.bounce) audio::tone(Tone::Tap);
    static float struck[2];
    const int near = rally.x() < W / 2 ? 0 : 1;
    if (e.hit) struck[near] = 1;
    if (e.hit || e.bounce) burst(rally.x(), rally.y(), e.hit ? 14 : 6, e.hit ? SIDE[near] : 0xBFD0FF, 160);
    if (e.point) burst(near ? W - 8 : 8, std::clamp<float>(rally.y(), TOP, H), 40, SIDE[1 - near], 300);
    if (rally.state() == S::Over) over += dt;
    for (int i = TAIL - 1; i > 0; --i) { tx[i] = tx[i - 1]; ty[i] = ty[i - 1]; }
    tx[0] = rally.x();
    ty[0] = rally.y();
    if (rally.state() == S::Serving) for (int i = 1; i < TAIL; ++i) { tx[i] = tx[0]; ty[i] = ty[0]; }

    baked(keyOf({0x4A11, uint32_t(rally.score(0)), uint32_t(rally.score(1))}), [] {
        court();
        middle();
        scores(rally.score(0), rally.score(1));
    });
    header();
    for (int s = 0; s < 2; ++s) {
        struck[s] = std::max(0.f, struck[s] - dt * 5);
        const int x = (s == 0 ? rally.EDGE - 5 : W - rally.EDGE + 4) + lroundf((s ? 3 : -3) * struck[s]), y = lroundf(rally.paddle(s));
        const Sprite bat = painted(40, SIDE[s], 35, rally.PADDLE_H + 21, [s](Ink& k, float x, float y) {
            const float d = block(x, y, 6, rally.PADDLE_H / 2.f, 5), face = s ? -x : x;
            k.lay(SIDE[s], .5f * halo(d, 10));
            k.lay(mix(DARK, SIDE[s], .3f + face * .03f), fill(d));
            k.lay(SIDE[s], line(d + 1, 2));
            k.lay(mix(SIDE[s], 0xFFFFFF, .7f), fill(block(face - 3, y, 1.2f, rally.PADDLE_H / 2.f - 7, 1)));
            for (const int g : {-1, 0, 1}) k.lay(SIDE[s], .7f * line(hypotf(face + 2, (y - g * 16)) - 1, 2));
        });
        stamp(bat, x, y);
        if (struck[s] > 0) stamp(light(SIDE[s], 30), s ? x - 8 : x + 8, rally.y(), struck[s] * .8f);
    }
    for (int i = TAIL - 1; i > 0; --i) stamp(light(YELLOW, 9), tx[i], ty[i], .75f - .7f * i / TAIL);
    stamp(light(YELLOW, 22), rally.x(), rally.y(), .55f);
    ball(rally.x(), rally.y(), 7, 0xFFF6B0);
    ball(rally.x(), rally.y(), 4, 0xFFFFFF);
    drawSparks(dt);
    if (rally.state() == S::Serving && rally.score(0) + rally.score(1) == 0)
        { if (solo()) text("Slide up and down to move", 240, 270, 20, CYAN, Align::Center); else for (int s = 0; s < 2; ++s) turned("SLIDE TO MOVE", s == 0 ? 100 : 380, MID, 10, SIDE[s], s); }
    if (rally.state() == S::Over) duelOver(rally.winner(), rally.score(0), rally.score(1));
}

void playTrails(float dt)
{
    using S = core::Trails::State;
    constexpr int C = 8;
    if (again() && trails.state() == S::Over) begin(TRAILS);
    // Each rider's own left is the top of the screen for the left player, and the bottom for the right one
    if (solo()) {  // swipe, or tap where to go
        static int ax, ay;
        static bool held = false;
        static core::Trails::Cell was{};
        auto toward = [](int dx, int dy) {
            const int d = abs(dx) > abs(dy) ? dx > 0 ? 1 : 3 : dy > 0 ? 2 : 0, turn = (d - trails.way(0) + 4) % 4;
            if (turn & 1) { trails.turn(0, turn == 1 ? 1 : -1); audio::tone(Tone::Tap); }
            held = false;
        };
        if (one.pressed) { ax = one.x; ay = one.y; held = true; }
        const auto at = trails.head(0);
        if (held && one.down && std::max(abs(one.x - ax), abs(one.y - ay)) > 18) { toward(one.x - ax, one.y - ay); ax = one.x; ay = one.y; held = true; }
        else if (held && !one.down) { if (std::max(abs(one.x - ax), abs(one.y - ay)) < 6) toward(one.x - at.x * C, one.y - TOP - at.y * C); held = false; }
        if (const auto h = trails.head(1); trails.state() == S::Running && (h.x != was.x || h.y != was.y)) { was = h; if (const int turn = core::think(trails, m.rival, dice)) trails.turn(1, turn); }
    } else for (int s = 0; s < 2; ++s)
        if (half[s].pressed && trails.state() == S::Running) { trails.turn(s, (half[s].y < MID) == (s == 0) ? -1 : 1); audio::tone(Tone::Tap); }
    if (trails.step(dt)) {
        audio::tone(trails.state() == S::Over ? solo() && trails.winner() ? Tone::Lose : Tone::Win : Tone::Lose);
        for (int s = 0; s < 2; ++s) if (trails.lost() & (1 << s)) burst(trails.head(s).x * C + 4, TOP + trails.head(s).y * C + 4, 24, s ? 0xFF9AC4 : 0x9AF4FF, 260);
    }
    if (trails.state() == S::Over) over += dt;

    baked(0x7A11, [] {
        court();
        for (int x = 0; x < W; x += 4 * C) box(x, TOP, 1, H - TOP, 0x7A8CE0, 60);
        for (int y = 0; y < trails.ROWS; y += 4) box(0, TOP + y * C, W, 1, 0x7A8CE0, 60);
    });
    header();
    if (trails.state() == S::Ready) {
        if (solo()) text("Swipe to turn. Don't hit a wall of light.", 240, 270, 20, CYAN, Align::Center);
        else for (int s = 0; s < 2; ++s) {
            const int x = s == 0 ? 130 : 350;
            turned("TAP: LEFT", x, s == 0 ? 105 : 247, 10, SIDE[s], s);
            turned("TAP: RIGHT", x, s == 0 ? 247 : 105, 10, SIDE[s], s);
        }
        scores(trails.score(0), trails.score(1));
    }
    for (int y = 0; y < trails.ROWS; ++y)
        for (int x = 0; x < trails.COLS; ++x)
            if (const int who = trails.at(x, y)) {
                const int back = x && trails.at(x - 1, y) == who ? C : 0, up = y && trails.at(x, y - 1) == who ? C : 0;  // it joins what is drawn already
                const int px = x * C, py = TOP + y * C;
                const uint32_t c = SIDE[who - 1], hot = mix(c, 0xFFFFFF, .6f);
                box(px, py, C, C, mix(DARK, c, .42f));
                box(px + 2 - back, py + 2, C - 4 + back, C - 4, c);
                box(px + 2, py + 2 - up, C - 4, C - 4 + up, c);
                box(px + 3 - back, py + 3, 2 + back, 2, hot);
                box(px + 3, py + 3 - up, 2, 2 + up, hot);
            }
    for (int s = 0; s < 2; ++s) {
        const auto h = trails.head(s);
        const bool dead = trails.lost() & (1 << s);
        stamp(light(dead ? YELLOW : SIDE[s], 22), h.x * C + 4, TOP + h.y * C + 4, dead ? .6f + .4f * sinf(ui::seconds() * 20) : .8f);
        ball(h.x * C + 4, TOP + h.y * C + 4, dead ? 7 : 5, 0xFFFFFF);
    }
    drawSparks(dt);
    if (trails.state() == S::Crashed)
        { if (solo()) glitch(trails.lost() == 3 ? "DRAW" : trails.lost() & 1 ? "YOU CRASHED" : "+1", 240, MID - 11, 22, TEXT, Align::Center);
        else for (int s = 0; s < 2; ++s) turned(trails.lost() == 3 ? "DRAW" : trails.lost() & (1 << s) ? "CRASHED" : "+1", s == 0 ? 130 : 350, MID, 22, TEXT, s); }
    if (trails.state() == S::Over) duelOver(trails.winner(), trails.score(0), trails.score(1));
}

void playQuick(float dt)
{
    using S = core::QuickDraw::State;
    if (again() && quick.state() == S::Over) { begin(QUICK); return; }
    const bool decided = quick.press(half[0].pressed, half[1].pressed);
    if (decided && quick.won() >= 0 && !quick.foul() && faster(quick.ms(), m.fast[QUICK])) storage::saveSettings();
    if (decided) audio::tone(quick.state() == S::Over ? Tone::Win : quick.foul() ? Tone::Lose : Tone::Jump);
    if (quick.step(dt)) audio::tone(Tone::Tap);
    if (quick.state() == S::Over) over += dt;

    const bool go = quick.state() == S::Go, wait = quick.state() == S::Wait;
    baked(keyOf({0x9D4A, uint32_t(quick.state()), uint32_t(quick.won())}), [=] {
        for (int s = 0; s < 2; ++s) {
            const int x = s ? W / 2 + 2 : 0, w = W / 2 - 2, cx = s ? 380 : 100;
            const bool won = !wait && !go && quick.won() == s;
            if (go) shade(x, TOP, w, H - TOP, 0xFFF45A, 0xF0CE00);
            else { circuitry(x, TOP, w, H - TOP, wait ? RED : SIDE[s], 31 + s); if (won) box(x, TOP, w, H - TOP, SIDE[s], 70); }
            for (int y = TOP; y < H; ++y) for (const int e : {x, x + w - 10}) for (int i = 0; i < 10; ++i) if ((y + i) % 20 < 10) box(e + i, y, 1, 1, go ? DARK : wait ? 0x8A2030 : SIDE[s], go ? 255 : 150);  // hazard tape
            if (go || wait) for (const int r : {58, 74}) for (int i = 0; i < 240; ++i) if (i % 60 > 7 || r == 58) { const float a = i * .02618f; box(lroundf(cx + cosf(a) * r), lroundf(MID + sinf(a) * r), 2, 2, go ? DARK : SIDE[s], go ? 210 : 120); }  // a sight
        }
    });
    char b[24];
    for (int s = 0; s < 2; ++s) {
        const int cx = s == 0 ? 100 : 380;
        if (go) turned("TAP!", cx, MID, 22, DARK, s);
        else if (wait) {
            const float turn = ui::seconds() * 1.6f;
            for (int k = 0; k < 3; ++k) for (int i = 0; i < 12; ++i) { const float a = turn + k * 2.0944f + i * .05f; ball(lroundf(cx + cosf(a) * 66), lroundf(MID + sinf(a) * 66), 2, mix(DARK, SIDE[s], .3f + i * .06f)); }
            turned("WAIT...", cx, MID, 14, TEXT, s);
            turned("TOUCH WHEN IT TURNS YELLOW", s == 0 ? 24 : 456, MID, 10, DIM, s);
        } else {
            const bool won = quick.won() == s;
            if (won && !quick.foul() && quick.ms() < 1000) snprintf(b, sizeof b, "%d MS", quick.ms());
            else if (won && !quick.foul()) snprintf(b, sizeof b, "%.1f S", quick.ms() / 1000.f);
            else snprintf(b, sizeof b, "%s", won ? "+1" : quick.won() < 0 ? "TIE" : quick.foul() ? "TOO EARLY" : "TOO SLOW");
            turned(b, cx, MID, 22, TEXT, s);
        }
    }
    header();
    if (quick.state() != S::Go) scores(quick.score(0), quick.score(1), 22);
    if (quick.state() == S::Over) duelOver(quick.score(0) > quick.score(1) ? 0 : 1, quick.score(0), quick.score(1));
}

void playFour(float dt)
{
    constexpr int C = 44, X0 = 86, Y0 = 46;
    if (four.over() && again()) { matches[FOUR].first = 1 - matches[FOUR].first; begin(FOUR); }
    const bool cpu = solo() && four.turn() == 1 && !four.over() && fourDrop <= 0;
    if (cpu ? (fourWait += dt) > .5f : one.pressed && !four.over() && fourDrop <= 0) {
        const int who = four.turn(), col = cpu ? core::think(four, m.rival, dice) : one.x < X0 ? -1 : (one.x - X0) / C, row = four.drop(col);
        fourWait = 0;
        if (row >= 0) {
            fourCol = col;
            fourRow = row;
            fourDrop = (row + 1) * C;
            audio::tone(four.winner() >= 0 ? cpu ? Tone::Lose : Tone::Win : Tone::Tap);
            if (four.winner() >= 0) ++matches[FOUR].wins[who];
        } else if (col >= 0 && col < four.COLS) audio::tone(Tone::Land);  // that column is full
    }
    if (fourDrop > 0) fourDrop -= dt * 900;
    else if (four.over()) over += dt;

    auto chip = [](int who) -> const Sprite& { return token(SIDE[who - 1], 17, who == 1 ? Mark::Ring : Mark::Diamond); };
    auto cell = []() -> const Sprite& {  // the front of the board, with a hole in it
        return painted(50, 0x3A5CFF, C, C, [](Ink& k, float x, float y) {
            const float d = sqrtf(x * x + y * y) - 17.5f, bolt = hypotf(fabsf(x) - 19, fabsf(y) - 19) - 1.6f;
            k.lay(mix(0x101A4C, 0x2A44C0, .5f - y / C), 1 - fill(d + .5f));
            k.lay(0x7A94FF, .35f * halo(d, 3) * (1 - fill(d + .5f)));
            k.lay(y > 0 ? 0x8AA4FF : 0x060A20, line(d, 2.2f));
            k.lay(0x7088F0, .8f * fill(bolt));
        });
    };
    uint32_t board = 0x4F0;
    for (int i = 0; i < four.COLS * four.ROWS; ++i) board = keyOf({board, uint32_t(four.at(i % four.COLS, i / four.COLS))});
    const bool falls = fourDrop > 0;
    baked(keyOf({board, falls}), [&] {
        circuitry(0, TOP - 2, W, H - TOP + 2, 0x5A7CFF, 21);
        slab(X0 - 6, Y0 - 6, four.COLS * C + 12, four.ROWS * C + 14, 0x2038A0, 7);
        for (int r = 0; r < four.ROWS; ++r)
            for (int c = 0; c < four.COLS; ++c) {
                const int cx = X0 + c * C + C / 2, cy = Y0 + r * C + C / 2, who = four.at(c, r);
                shade(cx - C / 2, cy - C / 2, C, C, 0x03040A, 0x0C1230);
                if (who && !(falls && c == fourCol && r == fourRow)) stamp(chip(who), cx, cy);
                stamp(cell(), cx, cy);
            }
        rim(X0 - 7, Y0 - 7, four.COLS * C + 14, four.ROWS * C + 15, 0x5A7CFF);
    });
    header();
    if (falls) {  // behind the front
        stamp(chip(four.at(fourCol, fourRow)), X0 + fourCol * C + C / 2, std::max<int>(Y0 + 18, Y0 + fourRow * C + C / 2 - fourDrop));
        for (int r = 0; r < four.ROWS; ++r) stamp(cell(), X0 + fourCol * C + C / 2, Y0 + r * C + C / 2);
    } else for (int i = 0; i < four.COLS * four.ROWS; ++i) if (const int c = i % four.COLS, r = i / four.COLS; four.winning(c, r)) stamp(light(0xFFFFFF, 25), X0 + c * C + C / 2, Y0 + r * C + C / 2, .45f + .4f * sinf(ui::seconds() * 9));
    const bool settled = fourDrop <= 0;
    sidePanels(matches[FOUR].wins, four.over() ? -1 : four.turn(), settled ? four.winner() : -1, settled && four.over() && four.winner() < 0);
}

}  // namespace

void menu()
{
    struct Entry { const char *name, *about; int icon; const int* best; };
    static const Entry ALL[COUNT] = {
        {"Roof Hopper", "Jump the gaps", art::HOPPER, &m.best}, {"Data Worm", "Eat and grow", art::WORM, &m.bestWorm}, {"Ice Breaker", "Break it all", art::BREAKER, &m.bestIce},
        {"Solitaire", "The card game", art::SOLITAIRE, nullptr}, {"Minefield", "Find the mines", art::MINES, nullptr}, {"Neon Merge", "Join numbers", art::MERGE, &m.bestMerge},
        {"Neon Rally", "First to 7", art::RALLY, nullptr}, {"Light Trails", "Don't crash", art::TRAILS, nullptr}, {"Quick Draw", "Be the fastest", art::QUICK, nullptr},
        {"Four in a Row", "Drop your chips", art::FOUR, nullptr}, {"Checkers", "Jump them all", art::CHECKERS, nullptr}, {"Dots & Boxes", "Close the box", art::DOTS, nullptr},
        {"Data Drop", "Fill the rows", art::DROP, &m.bestDrop}, {"Neon Drive", "Dodge traffic", art::DRIVE, &m.bestDrive}, {"Sky Raid", "Shoot them down", art::RAID, &m.bestRaid},
        {"Echo", "Play it back", art::ECHO_PADS, &m.bestEcho}, {"Code Breaker", "Crack the code", art::CODE, nullptr}, {"Reversi", "Turn them over", art::REVERSI, nullptr},
        {"Puck Storm", "Air hockey", art::PUCK, nullptr}, {"Sudoku", "1 to 9", art::SUDOKU, nullptr}, {"Pixel Code", "Find the picture", art::PIXELS, nullptr},
        {"Power Grid", "Join the wires", art::CIRCUIT, nullptr}, {"Blackout", "Lights off", art::BLACKOUT, nullptr}};
    static constexpr int SOLO[] = {HOPPER, DRIVE, RAID, DROP, BREAKER, WORM, SUDOKU, PIXELS, CIRCUIT, MERGE, MINES, BLACKOUT, SOLITAIRE, CODE, ECHOES, CHECKERS, REVERSI, FOUR, DOTS, PUCK, RALLY, TRAILS}, DUEL[] = {PUCK, RALLY, TRAILS, QUICK, FOUR, CHECKERS, REVERSI, DOTS};
    auto section = [](int id) -> const char* { return duo ? id == PUCK ? "Fast hands" : id == FOUR ? "Take turns" : nullptr : id == HOPPER ? "Action" : id == SUDOKU ? "Puzzles" : id == SOLITAIRE ? "Cards and brains" : id == CHECKERS ? "Against the computer" : nullptr; };
    static char b[std::size(SOLO)][20];
    // What is worth telling about a game: its best, or how often you won
    auto told = [](int id, const Entry& e, char* to, size_t n) {
        const int fast = m.fast[id];
        const bool timed = id == SOLITAIRE || id == MINES || id == PIXELS || id == CIRCUIT;
        if (duo) { if (id == QUICK && fast) snprintf(to, n, "Best %d ms", fast); return id == QUICK && fast > 0; }
        if (id == BLACKOUT && m.bestLights) snprintf(to, n, "Level %d", m.bestLights + 1);
        else if (e.best && *e.best) snprintf(to, n, "Best %d", *e.best);
        else if (id == SUDOKU && m.won[id]) snprintf(to, n, "Solved %d", m.won[id]);
        else if (id == CODE && fast) snprintf(to, n, fast == 1 ? "Best 1 try" : "Best %d tries", fast);
        else if (timed && fast) snprintf(to, n, "Best %s", clock(fast));
        else if (rivals(id) && m.played[id]) snprintf(to, n, "Won %d of %d", m.won[id], m.played[id]);
        else if (timed && m.won[id]) snprintf(to, n, "Won %d", m.won[id]);  // with hints: no time
        else return false;
        return true;
    };
    ui::Tile all[std::size(SOLO)];
    const int n = duo ? std::size(DUEL) : std::size(SOLO);
    for (int i = 0; i < n; ++i) {
        const int id = duo ? DUEL[i] : SOLO[i];
        const Entry& e = ALL[id];
        const bool left = live[id] && (!rivals(id) || alone[id] == !duo);
        const bool scored = told(id, e, b[i], sizeof b[i]);
        all[i] = {e.icon, e.name, left ? "Go on" : scored ? b[i] : e.about, INFO[id].color, [id] { computer = !duo; start(id); ui::open(ui::Screen::Game); }, section(id)};
    }
    ui::tiles(all, n, 82, tall() ? 2 : duo ? 4 : 3);
    ui::bar("GAMES", MAGENTA);
    const int w = width() / 2 - 14;
    ui::button(10, 40, w, 38, tall() ? "Solo" : "One player", duo ? 0x5A6A9A : CYAN, [] { duo = false; });
    ui::button(18 + w, 40, w, 38, tall() ? "Duel" : "Two players", duo ? MAGENTA : 0x5A6A9A, [] { duo = true; });
}

bool turns() { return current == MERGE || current == ECHOES || current == CODE || current == SUDOKU || current == PIXELS || current == BLACKOUT; }
int way() { return turns() ? m.turn : current == DROP || current == RAID ? m.turn ? m.turn : 1 : 0; }  // some only work standing up

// ---- Pause ----
namespace {
constexpr const char* HOW[COUNT] = {
    "Tap to jump. Tap again in the air to boost, once per jump.", "Swipe, or tap where to go. Golden bits give 5, but don't wait long.", "Slide the paddle. Where the ball hits it decides where it flies. Catch what falls.",
    "Down in turns of red and black, up in suits from the ace. Every deal can be won.", "A number tells how many mines touch it. Tap it when all its flags are set. You never have to guess.", "Slide everything one way. Equal numbers join.",
    "Send the ball past the other paddle. First to 7.", "Leave a wall of light behind you, and don't hit one. First to 3.", "Touch your half when it turns yellow. First to 5.",
    "Four of your chips in a line, any direction.", "Move diagonally. If you can jump over another piece, you must. At the far end a piece becomes a king.", "Draw a line. Close a box to keep it and go again.",
    "Drag to move, tap to turn, flick down to drop. Full rows go away.", "Hold a finger where you want to go. Five green cells mend your shield. Close passes in a row pay more.", "Slide anywhere to fly. You fire by yourself.",
    "Watch, listen, then play it back.", "Find the four signs. Green: right place. Ring: right sign, wrong place.", "Put chips so that the others are between yours: they turn over.",
    "Push the puck into the other goal. First to 7.", "Each row, column and block holds 1 to 9 once.", "The numbers tell how many cells in a row are lit.", "Tap to turn the wires until everything has power.", "A touch switches a light and those beside it. Turn all off."};

void pauseMenu()
{
    const uint32_t color = INFO[current].color;
    ui::page();
    header();
    const bool up = tall(), pair = rivals(current);
    const int w = width(), left = 16, wide = w - 32, gap = 8;
    glitch(live[current] ? "PAUSED" : "MENU", w / 2, up ? 56 : 44, 22, TEXT, Align::Center);
    int y = ui::paragraph(HOW[current], w / 2, up ? 92 : 76, 18, DIM, wide - 20, Align::Center) + (up ? 22 : 8);
    if (!up) y = std::max(y, 126);
    const int h = up ? 54 : 50, cols = up ? 1 : 2, kw = (wide - gap * (cols - 1)) / cols;
    int n = 0;
    auto key = [&](const char* label, uint32_t c, std::function<void()> f) { ui::button(left + n % cols * (kw + gap), y + n / cols * (h + gap), kw, h, label, c, std::move(f)); ++n; };
    key(live[current] ? "Go on" : "Play", GREEN, [] { paused = false; countdown = rushes(current) && live[current] ? 2.1f : 0; one = half[0] = half[1] = {true}; });
    key("New game", MAGENTA, [] { current < DROP ? renewTable() : current >= SUDOKU ? renewPuzzle(current) : void(); begin(current); });
    if (pair) {
        static const char* LEVEL[] = {"Level: easy", "Level: normal", "Level: hard"};
        key(computer ? "Against: computer" : "Against: a person", YELLOW, [] { computer = !computer; begin(current); paused = true; });
        if (computer) key(LEVEL[m.rival], CYAN, [] { m.rival = (m.rival + 1) % 3; storage::saveSettings(); });
    }
    if (current == CHECKERS) key(m.mustJump ? "Must jump: yes" : "Must jump: no", ORANGE, [] { m.mustJump = !m.mustJump; storage::saveSettings(); });
    key("Leave", color, [] { ui::open(ui::Screen::Arcade); });
}
}  // namespace

void play(float dt)
{
    if (m.ringing) away();
    if (paused) { pauseMenu(); return; }
    readTouch();
    if (countdown > 0) {
        countdown -= dt;
        dt = 0;
        one.pressed = half[0].pressed = half[1].pressed = false;
    } else if (one.pressed && over == 0) live[current] = true;
    static constexpr void (*GAMES[COUNT])(float) = {playHopper, playWorm, playBreaker, playSolitaire, playMines, playMerge,
                                                       playRally, playTrails, playQuick, playFour, playCheckers, playDots,
                                                       playDrop, playDrive, playRaid, playEcho, playCode, playReversi, playPuck,
                                                       playSudoku, playPixels, playCircuit, playBlackout};
    GAMES[current](dt);
    if (over > 0) live[current] = false;
    if (countdown > 0) {
        const char n[] = {static_cast<char>('1' + static_cast<int>(countdown / .7f)), 0};
        const int x = width() / 2, y = height() / 2;
        ball(x, y, 40, 0x05060F);
        title(n, x, y - 22, 44, INFO[current].color, Align::Center);
    }
    if (toastFor > 0) {
        toastFor -= dt;
        const int w = std::min(width() - 12, textWidth(toastText, 18) + 28), x = (width() - w) / 2, y = height() - 40;
        cutBox(x, y, w, 32, 0x05060F, 235);
        frame(x, y, w, 32, YELLOW);
        text(toastText, width() / 2, y + 5, 18, 0xFFFFFF, Align::Center, w - 16);
    }
}
}  // namespace games
