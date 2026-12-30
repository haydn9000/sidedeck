#include "tools.h"

#include <Arduino.h>
#include <calc.h>
#include <coin.h>
#include <die.h>
#include <esp_heap_caps.h>
#include <tip.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "gfx.h"
#include "model.h"
#include "services.h"
#include "signals.h"
#include "tools_kit.h"
#include "widgets.h"

using namespace gfx;
using audio::Tone;

namespace tools {
namespace {
constexpr uint32_t GREEN = 0x39FF88, ORANGE = 0xFF9A3C, VIOLET = 0xB24DFF;
constexpr uint32_t COLORS[] = {CYAN, MAGENTA, YELLOW, GREEN, ORANGE, VIOLET};

struct Info { int icon; const char *name, *about; uint32_t color; };
constexpr Info INFO[COUNT] = {{art::TIMER, "Timer", "Any length", YELLOW}, {art::STOPWATCH, "Stopwatch", "With laps", CYAN},
                              {art::TIP, "Tip", "Split the bill", YELLOW}, {art::DISCOUNT, "Discount", "Percent off", GREEN}, {art::CALC, "Calculator", "", CYAN}, {art::PAYS, "Who pays", "Pick someone", MAGENTA},
                              {art::DICE, "Dice", "Or a coin", ORANGE}, {art::SCORES, "Scores", "Keep count", VIOLET}, {art::LIGHT, "Light", "A lamp", 0xFFFFFF},
                              {art::SCAPE, "City sounds", "To sleep or work", 0x4A8CFF}, {art::METER, "Loudness", "Sound meter", GREEN}, {art::TUNER, "Tuner", "For instruments", YELLOW}, {art::PASSWORD, "Passwords", "Hard to guess", MAGENTA}, {art::CONVERT, "Converter", "Units", CYAN},
                              {art::FOCUS, "Focus", "Work and breaks", MAGENTA}, {art::WORKOUT, "Workout", "Train and rest", ORANGE}, {art::COUNTDOWN, "Countdown", "Days until...", VIOLET}, {art::BREATHE, "Breathe", "Calm down", 0x4CFFD8},
                              {art::SUBNET, "Subnet", "Split a network", CYAN}, {art::CRON, "Cron", "Job schedules", GREEN},
                              {art::WIFI, "Wi-Fi", "Networks nearby", CYAN}, {art::BLUETOOTH, "Bluetooth", "Devices nearby", VIOLET}, {art::TRACKER, "Trackers", "Hidden tags", ORANGE},
                              {art::ATTACK, "Attacks", "On Wi-Fi nearby", RED}, {art::NETWORK, "Network", "On your Wi-Fi", GREEN},
                              {art::CAPTURE, "Capture", "Record to SD", YELLOW}};
int current = TIMER;

// ---- Tip and discount: an amount, a percentage and a keypad ----
void money(char* out, size_t n, long cents) { snprintf(out, n, "%ld.%02ld", cents / 100, cents % 100); }

struct Sum {
    int percent;
    long amount = 0;
    bool own = false, typing = false, fresh = false;  // your own percentage: in use, being typed, first digit to come
};

void drawSum(Sum& s, const char* label, const char* ownLabel, const int (&preset)[4], int& own)
{
    char b[32];
    if (s.typing) snprintf(b, sizeof b, "%d%%", own);
    else money(b, sizeof b, s.amount);
    const bool up = tall();
    const int w = up ? width() : 270, each = up ? 60 : 50;
    text(s.typing ? ownLabel : label, 16, 44, 18, s.typing ? YELLOW : DIM);
    title(b, w - 14, 46, 22, s.typing ? YELLOW : s.amount ? TEXT : DIM, Align::Right);
    for (int i = 0; i < 4; ++i) {
        const int p = preset[i];
        snprintf(b, sizeof b, "%d%%", p);
        ui::button(12 + i * each, 80, each - 4, 38, b, !s.own && s.percent == p ? YELLOW : 0x5A6A9A, [&s, p] { s.percent = p; s.own = s.typing = false; });
    }
    if (own) snprintf(b, sizeof b, "%d%%", own);
    // First tap uses it, second changes it
    ui::button(12 + 4 * each, 80, each - 4, 38, s.typing ? "OK" : own ? b : "Own", s.own ? YELLOW : 0x5A6A9A, [&s, &own] {
        s.typing = !s.typing && (s.own || !own);
        s.own = s.fresh = true;
        s.percent = own;
    });
    static const char* KEYS[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "C", "0", LV_SYMBOL_BACKSPACE};
    for (int i = 0; i < 12; ++i)
        ui::button(up ? 12 + i % 3 * 100 : 272 + i % 3 * 67, up ? 274 + i / 3 * 51 : 42 + i / 3 * 68, up ? 96 : 62, up ? 47 : 62, KEYS[i], i == 9 ? MAGENTA : CYAN, [&s, &own, i] {
            const int digit = i == 10 ? 0 : i + 1;
            if (s.typing) {
                const int v = i == 9 ? 0 : i == 11 ? own / 10 : (s.fresh ? 0 : own * 10) + digit;
                s.fresh = false;
                if (v <= 100) s.percent = own = v;
                storage::saveSettings();
            } else if (i == 9) s.amount = 0;
            else if (i == 11) s.amount /= 10;
            else if (s.amount < 1000000) s.amount = s.amount * 10 + digit;
        });
}

int people = 1;
bool roundUp = false;

void drawTip()
{
    static Sum s{15};
    drawSum(s, "Bill", "Your own tip", {10, 15, 18, 20}, model::get().ownTip);
    char b[32];
    const int x = tall() ? 50 : 0;  // more room for the middle
    ui::button(12, 126, 46, 40, LV_SYMBOL_MINUS, TEXT, [] { --people; }, people > 1);
    snprintf(b, sizeof b, people == 1 ? "1 person" : "%d people", people);
    text(b, 111 + x / 2, 135, 20, TEXT, Align::Center);
    ui::button(164 + x, 126, 46, 40, LV_SYMBOL_PLUS, TEXT, [] { ++people; }, people < 30);
    ui::button(214 + x, 126, 44, 40, "UP", roundUp ? YELLOW : 0x5A6A9A, [] { roundUp = !roundUp; });

    if (tall()) {
        const core::Tip t = core::splitBill(s.amount, s.percent, people, roundUp);
        cutBox(12, 174, 296, 92, mix(DARK, YELLOW, .1f));
        frame(12, 174, 296, 92, YELLOW);
        text(people > 1 ? "Each pays" : "You pay", 26, 188, 20, DIM);
        money(b, sizeof b, t.each);
        glitch(b, 292, 188, 22, YELLOW, Align::Right);
        char tip[16], total[16];
        money(tip, sizeof tip, t.tip);
        money(total, sizeof total, t.total);
        text("Tip", 26, 232, 18, DIM);
        text(tip, 60, 231, 18, TEXT);
        text(total, 292, 231, 18, TEXT, Align::Right);
        text("Total", 286 - textWidth(total, 18), 232, 18, DIM, Align::Right);
        return;
    }
    const core::Tip t = core::splitBill(s.amount, s.percent, people, roundUp);
    cutBox(12, 176, 246, 134, mix(DARK, YELLOW, .1f));
    frame(12, 176, 246, 134, YELLOW);
    text(people > 1 ? "Each pays" : "You pay", 28, 188, 18, DIM);
    money(b, sizeof b, t.each);
    glitch(b, 242, 214, 22, YELLOW, Align::Right);
    text("Tip", 28, 246, 18, DIM);
    money(b, sizeof b, t.tip);
    text(b, 242, 246, 20, TEXT, Align::Right);
    text("Total", 28, 274, 18, DIM);
    money(b, sizeof b, t.total);
    text(b, 242, 274, 20, TEXT, Align::Right);
}

void drawDiscount()
{
    static Sum s{20};
    drawSum(s, "Price", "Your own % off", {10, 20, 25, 50}, model::get().ownOff);
    char b[32];
    const long off = core::percentOf(s.amount, s.percent);
    const bool up = tall();
    const int w = up ? 296 : 246, h = up ? 132 : 176;
    cutBox(12, 134, w, h, mix(DARK, GREEN, .1f));
    frame(12, 134, w, h, GREEN);
    text("You pay", 28, 150, 20, DIM);
    money(b, sizeof b, s.amount - off);
    glitch(b, w - 4, up ? 150 : 186, 22, GREEN, Align::Right);
    text("You save", 28, up ? 216 : 240, 20, DIM);
    money(b, sizeof b, off);
    text(b, w - 4, up ? 213 : 266, 24, TEXT, Align::Right);
}

// ---- Calculator ----
void drawCalc()
{
    static core::Calc calc;
    static const char WIDE[] = "789/C456*<123-%0.~+=", TALL[] = "C<%/789*456-123+~0.=";
    const bool up = tall();
    const int w = width(), cols = up ? 4 : 5, kw = (w - 20) / cols, kh = up ? 69 : 51, y0 = up ? 130 : 113;
    cutBox(12, 38, w - 24, up ? 84 : 68, 0x03050C, 190);
    frame(12, 38, w - 24, up ? 84 : 68, CYAN, 90);
    const char* sum = calc.line().c_str();
    if (const size_t n = calc.line().size(), fit = up ? 28 : 46; n > fit) for (sum += n - fit; (*sum & 0xC0) == 0x80;) ++sum;  // the end matters most
    text(sum, w - 24, up ? 46 : 42, 18, DIM, Align::Right);
    title(calc.shown().c_str(), w - 24, up ? 86 : 74, calc.shown().size() > 13 && up ? 14 : 22, TEXT, Align::Right);
    for (int i = 0; i < 20; ++i) {
        const char k = (up ? TALL : WIDE)[i];
        const char plain[] = {k, 0};
        const char* name = k == '/' ? "\xC3\xB7" : k == '*' ? "\xC3\x97" : k == '~' ? "\xC2\xB1" : k == '<' ? LV_SYMBOL_BACKSPACE : plain;
        const uint32_t c = k == 'C' || k == '<' ? MAGENTA : k == '=' ? GREEN : strchr("/*-+%~", k) ? YELLOW : CYAN;
        ui::button(12 + i % cols * kw, y0 + i / cols * kh, kw - 4, kh - 4, name, c, [k] { calc.key(k); });
    }
}

// ---- Who pays: everybody puts a finger down ----
void drawPays(float dt)
{
    static float held = 0, shown = 0;
    static int count = 0;
    static ui::Finger chosen{};
    static uint32_t color = CYAN;
    ui::Finger f[5], on[5];
    const int all = ui::fingers(f);
    int n = 0;
    for (int i = 0; i < all; ++i) if (f[i].y > 40) on[n++] = f[i];
    if (shown > 0) {
        shown -= dt;
        for (int i = 0; i < n; ++i) if (hypotf(on[i].x - chosen.x, on[i].y - chosen.y) < 60) chosen = on[i];  // follows the finger
        const int r = 70 + lroundf(8 * sinf(ui::seconds() * 8));
        box(0, 32, width(), height() - 32, mix(DARK, color, .22f));
        ball(chosen.x, chosen.y, r, color);
        ball(chosen.x, chosen.y, r - 8, DARK);
        ball(chosen.x, chosen.y, r - 16, color);
        glitch("YOU PAY!", width() / 2, chosen.y > height() / 2 ? 60 : height() - 50, 22, 0xFFFFFF, Align::Center);
        held = 0;
        if (shown <= 0 && n) shown = .1f;  // until everybody lets go
        return;
    }
    if (n != count) { count = n; held = 0; }
    if (n >= 2) held += dt;
    for (int i = 0; i < n; ++i) {
        const int r = 46 + lroundf(5 * sinf(ui::seconds() * (4 + held * 4) + i));
        ball(on[i].x, on[i].y, r, COLORS[i]);
        ball(on[i].x, on[i].y, r - 5, DARK);
        ball(on[i].x, on[i].y, r - 12, mix(DARK, COLORS[i], .3f + std::min(.7f, held / 4)));
    }
    if (n < 2) {
        const int x = width() / 2, y = height() / 2 - 40;
        glitch("WHO PAYS?", x, y, 22, TEXT, Align::Center);
        const int next = ui::paragraph(n ? "One more finger at least" : "Everybody puts a finger on the screen", x, y + 36, 20, DIM, width() - 30, Align::Center);
        ui::paragraph("Up to five. Hold still, and one gets picked.", x, next + 4, 18, DIM, width() - 30, Align::Center);
    }
    if (held > 2.5f) {
        const int i = esp_random() % n;
        chosen = on[i];
        color = COLORS[i];
        shown = 5;
        audio::tone(Tone::Win);
    }
}

// ---- Dice and coin ----
int dice = 2;
bool coin = false;
city::Toss toss;
city::Throw thrown[6];
float settled = 9;  // seconds since the last roll came to rest

// A flat ring of light on the ground. from, to: how much of it, in turns, for one that is made of pieces
void ring(int cx, int cy, float rx, int thick, uint32_t rgb, int alpha, int pieces = 0, float spin = 0)
{
    const float ry = rx * .17f, in = rx - thick, iy = ry - thick * .34f;
    if (!pieces) {
        for (int j = -static_cast<int>(ry); j <= static_cast<int>(ry); ++j) {
            const float outer = rx * sqrtf(1 - j * j / (ry * ry + .01f)), inner = fabsf(static_cast<float>(j)) < iy ? in * sqrtf(1 - j * j / (iy * iy)) : 0;
            const int a = lroundf(cx - outer), b = lroundf(cx - inner), d = lroundf(cx + inner), e = lroundf(cx + outer);
            box(a, cy + j, b - a, 1, rgb, alpha);
            box(d, cy + j, e - d, 1, rgb, alpha);
        }
        return;
    }
    const int n = rx * 2;
    for (int i = 0; i < n; ++i) {
        const float u = float(i) / n;
        if (fmodf(u * pieces, 1) > .55f) continue;
        const float a = (u + spin) * 6.2832f;
        box(lroundf(cx + cosf(a) * rx), lroundf(cy + sinf(a) * ry), thick, 2, rgb, alpha);
    }
}

// It hovers over a pad of light, and lands on it
void drawCoin(float dt, int cx, int bottom)
{
    static city::Coin* disc = nullptr;
    static float glint = 0, ripple = 9;
    if (!disc) {
        auto* p = static_cast<int8_t*>(heap_caps_calloc(1, city::Coin::BYTES, MALLOC_CAP_SPIRAM));
        if (!p) return;
        disc = new city::Coin(p);
    }
    disc->engrave(8);  // a few rows with each frame: you see it being made, once
    if (toss.step(dt)) { ripple = 0; audio::tone(toss.flying() ? Tone::Land : Tone::Chime); if (!toss.flying()) audio::say(toss.heads() ? core::Line::Heads : core::Line::Tails, .35f); }
    glint = toss.flying() ? 0 : fmodf(glint + dt * .3f, 1.6f);
    ripple += dt;
    const bool up = tall();
    const float h = toss.height(), r = (up ? 84 : 66) * (1 + .2f * h), floor = bottom - (up ? 66 : 46), y = floor - r / (1 + .2f * h) - 14 - h * (up ? 84 : 12);
    const uint32_t c = toss.flying() ? VIOLET : toss.heads() ? CYAN : MAGENTA;
    const float t = ui::seconds(), pad = up ? 104 : 88;
    static float trail[7];  // where it was
    for (int i = 6; i > 0; --i) trail[i] = trail[i - 1];
    trail[0] = y;
    // The projector: a cone of light, rings that turn against each other, and sparks that rise
    for (int k = 0; k < 54; k += 2) { const int half = pad * (.55f + .35f * k / 54); box(cx - half, floor - k, half * 2, 2, c, (54 - k) * (toss.flying() ? 70 : 46) / 54); }
    for (int j = -11; j <= 11; ++j) { const int half = 66 * sqrtf(1 - j * j / 121.f) * (1 - .5f * h); box(cx - half, floor + j, half * 2, 1, 0, 90 - 50 * h); }  // its shadow
    ring(cx, floor, pad, 3, c, 220);
    ring(cx, floor, pad + 14, 4, c, 200, 12, t * (toss.flying() ? .5f : .06f));
    ring(cx, floor, pad - 22, 3, 0xFFFFFF, 110, 5, -t * .12f);
    for (int i = 0; i < 14; ++i) { const float u = fmodf(t * (.35f + i % 5 * .06f) + i * .37f, 1); box(cx + lroundf(cosf(i * 2.4f) * pad * .85f), floor - lroundf(u * 80), 2, 3 + i % 3, c, 230 * (1 - u)); }
    if (toss.flying()) for (int i = 6; i > 0; --i) for (const int s : {-1, 1}) { const int top = std::min(trail[i], trail[i - 1]), tall = fabsf(trail[i] - trail[i - 1]) + 1; box(cx + s * lroundf(r * .8f) - 1, top, 3, tall, i % 2 ? CYAN : MAGENTA, 170 - i * 22); }
    if (ripple < .6f) for (const int late : {0, 16}) ring(cx, floor, pad + ripple * 120 - late, 5, c, 220 * (1 - ripple / .6f));
    // At rest it leans back a little and sways, so that you see it is thick
    const float ease = toss.flying() ? 0 : std::min(1.f, ripple * 2), sway = ease * (.3f + .1f * sinf(ui::seconds() * 1.1f));
    const float angle = toss.angle() + sway;
    disc->draw(target(), way(), cx, y, r, toss.flying() ? toss.showsHeads() : toss.heads(), angle, toss.twist() + ease * .05f * sinf(ui::seconds() * .8f), glint, toss.flying() ? fabsf(cosf(angle)) : .75f);
    if (toss.flying()) return;
    if (ripple > .15f && ripple < .55f) box(cx - r, y - r + (ripple - .15f) * 5 * r, r * 2, 3, 0xFFFFFF, 120);  // it is read
    char word[] = "HEADS";
    if (!toss.heads()) strcpy(word, "TAILS");
    for (int i = 0; i < 5; ++i) if (ripple < .12f + i * .07f) word[i] = 'A' + random(26);  // the word is decoded
    glitch(word, cx, floor + (up ? 26 : 16), 22, c, Align::Center);
}

void drawDice(float dt)
{
    const int mx = width() / 2, my = tall() ? 205 : 138, by = height() - 58;
    auto busy = [] { return std::any_of(thrown, thrown + dice, [](const city::Throw& t) { return t.moving(); }); };
    auto roll = [busy] {
        if (coin) { if (!toss.flying()) { toss.start(esp_random() & 1); audio::tone(Tone::Coin); } return; }
        if (busy()) return;
        for (int i = 0; i < dice; ++i) thrown[i].start(esp_random() % 6 + 1, esp_random(), i * .07f);
        audio::tone(Tone::Jump);
    };
    char b[24];
    if (coin) drawCoin(dt, mx, by);
    else {
        static city::Die* die = nullptr;
        if (!die) {
            auto* p = static_cast<uint8_t*>(heap_caps_calloc(1, city::Die::BYTES, MALLOC_CAP_SPIRAM));
            if (!p) return;
            die = new city::Die(p);
        }
        die->engrave(48);
        const bool was = busy();
        const int most = tall() ? 2 : 3, s = tall() ? (dice > 4 ? 104 : 118) : dice > 3 ? 98 : 134, per = std::min(dice, most), rows = (dice + most - 1) / most;
        const float half = s * .355f, t = ui::seconds();
        bool touched = false;
        int sum = 0;
        struct Place { float x, y, up; } at[6];
        for (int i = 0; i < dice; ++i) {
            city::Throw& k = thrown[i];
            touched |= k.step(dt);
            sum += k.value();
            const int row = i / per, inRow = std::min(per, dice - row * per);
            const float x = mx + (i % per - (inRow - 1) / 2.f) * s, y = my + (row - (rows - 1) / 2.f) * s * .96f;
            at[i] = {x + k.left() * k.side() * width() * .5f, y + k.left() * height() * .7f, k.height() * s * .55f};
        }
        const bool now = busy();
        if (touched) audio::tone(Tone::Land);
        if (was && !now) settled = 0;
        settled += dt;
        for (int i = 0; i < dice; ++i) {  // light and shadow on the table first
            const uint32_t c = i % 2 ? MAGENTA : CYAN;
            const int fx = lroundf(at[i].x), fy = lroundf(at[i].y + half * .95f);
            const float near = 1 - .6f * thrown[i].height();
            for (int j = -7; j <= 7; ++j) { const int w = half * 1.25f * near * sqrtf(1 - j * j / 56.f); box(fx - w, fy + j, w * 2, 1, 0, 120 * near); }
            ring(fx, fy, half * 1.42f, 3, c, 210 * near, now ? 0 : 9, t * .08f);
            if (settled < .5f) ring(fx, fy, half * 1.42f + settled * 70, 4, c, 230 * (1 - settled * 2));
        }
        for (int i = 0; i < dice; ++i)
            if (thrown[i].seen()) die->draw(target(), way(), at[i].x, at[i].y - at[i].up, half * (1 + .12f * thrown[i].height()), thrown[i].pose(now ? 0 : .05f * sinf(t * 1.2f + i)), i % 2 ? MAGENTA : CYAN, std::max(0.f, 1 - settled * 2.5f));
        if (dice > 1 && !now) {
            bool same = true;
            for (int i = 1; i < dice; ++i) same &= thrown[i].value() == thrown[0].value();
            snprintf(b, sizeof b, "%s%d", same ? dice == 2 ? "DOUBLE  " : "ALL THE SAME  " : "TOTAL ", static_cast<int>(lroundf(sum * std::min(1.f, settled * 3))));
            glitch(b, mx, by - 24, 14, YELLOW, Align::Center);
        }
    }
    ui::hit(0, 44, width(), by - 50, roll);
    ui::button(12, by, 56, 48, LV_SYMBOL_MINUS, TEXT, [] { --dice; }, !coin && dice > 1);
    ui::button(74, by, 56, 48, LV_SYMBOL_PLUS, TEXT, [] { thrown[dice] = {}; ++dice; }, !coin && dice < 6);
    const int rw = tall() ? 84 : 200;
    ui::button(136, by, rw, 48, coin ? "Flip" : "Roll", CYAN, roll);
    ui::button(142 + rw, by, width() - 154 - rw, 48, coin ? "Dice" : "Coin", YELLOW, [] { coin = !coin; });
}

// ---- Scores ----
int players = 2, points[6] = {};

void drawScores()
{
    char b[16];
    for (int i = 0; i < players; ++i) {
        const bool up = tall();
        const int w = width(), y = 40 + i * (up ? 62 : 37), h = up ? 58 : 33;
        glass(12, y, w - 178, h, COLORS[i]);
        snprintf(b, sizeof b, "Player %d", i + 1);
        text(b, 26, y + 6, 20, COLORS[i]);
        snprintf(b, sizeof b, "%d", points[i]);
        up ? title(b, 26, y + 31, 22, TEXT) : title(b, 250, y + 6, 22, TEXT, Align::Center);
        static constexpr int STEP[] = {-1, 1, 5};
        static const char* NAME[] = {"-1", "+1", "+5"};
        for (int k = 0; k < 3; ++k) ui::button(w - 158 + k * 49, y, 46, h, NAME[k], COLORS[i], [=] { points[i] = std::clamp(points[i] + STEP[k], -999, 9999); });
    }
    const int by = height() - 50;
    ui::button(12, by, 56, 42, LV_SYMBOL_MINUS, TEXT, [] { points[--players] = 0; }, players > 2);
    ui::button(74, by, 56, 42, LV_SYMBOL_PLUS, TEXT, [] { ++players; }, players < 6);
    if (!tall()) text("players", 140, by + 10, 18, DIM);
    static uint32_t asked = 0;
    const bool sure = asked && millis() - asked < 3000;
    ui::button(width() - 180, by, 168, 42, sure ? "Sure?" : "Start over", MAGENTA, [=] { if (sure) std::fill_n(points, 6, 0); asked = sure ? 0 : millis(); });
}

// ---- Light ----
int shade = 0;
void drawLight()
{
    static constexpr uint32_t SHADE[] = {0xFFFFFF, 0xFFB060, 0xFF0000};
    static const char* NAME[] = {"White", "Warm", "Red, for dark places"};
    power::activity();  // no dimming while it is a lamp
    ui::ambience() = {SHADE[shade], core::Glow::Look::Lamp};
    box(0, 32, width(), height() - 32, SHADE[shade]);
    text(NAME[shade], width() / 2, height() - 30, 18, shade == 2 ? 0xFFFFFF : DARK, Align::Center);
    ui::hit(0, 44, width(), height() - 44, [] { shade = (shade + 1) % 3; });
}

}  // namespace

void open(int id)
{
    using radar::Mode;
    current = id;
    ui::open(ui::Screen::Tool);
    if (id >= WIFI) signals::open(id == WIFI ? Mode::Wifi : id == ATTACKS ? Mode::Attacks : id == NETWORK ? Mode::Lan : id == CAPTURE ? Mode::Sniff : Mode::Bluetooth, id == TRACKERS);
    if (id == LIGHT) power::torch(true);
    if (id == COUNTDOWN) openCountdown();
    if (id == SUBNET) openSubnet();
    if (id == CRON) openCron();
    if (id == METER) openMeter();
    if (id == TUNER) openTuner();
}

ui::Tile tile(Id id, const char* section) { return {INFO[id].icon, INFO[id].name, INFO[id].about, INFO[id].color, [id] { open(id); }, section}; }

void menu()
{
    const ui::Tile all[] = {tile(TIP, "Money and numbers"), tile(OFF), tile(CALC), tile(CONVERT), tile(PAYS, "Around the table"), tile(DICE), tile(SCORES), tile(LIGHT, "Handy"), tile(PASSWORD), tile(METER), tile(TUNER), tile(SUBNET, "Network and servers"), tile(CRON)};
    ui::tiles(all, std::size(all));
    ui::bar("TOOLS", GREEN);
}

void signalMenu()
{
    const ui::Tile all[] = {tile(WIFI), tile(BLUETOOTH), tile(TRACKERS), tile(ATTACKS), tile(NETWORK), tile(CAPTURE)};
    ui::tiles(all, std::size(all));
    ui::bar("SIGNALS", CYAN);
}

void draw(float dt)
{
    ui::page();
    std::string name = INFO[current].name;
    for (char& c : name) c = toupper(c);
    ui::bar(name.c_str(), INFO[current].color);
    switch (current) {
        case TIMER: drawTimer(); break;
        case STOPWATCH: drawStopwatch(); break;
        case FOCUS: drawFocus(); break;
        case WORKOUT: drawWorkout(); break;
        case COUNTDOWN: drawCountdown(); break;
        case BREATHE: drawBreathe(dt); break;
        case TIP: drawTip(); break;
        case OFF: drawDiscount(); break;
        case CALC: drawCalc(); break;
        case PAYS: drawPays(dt); break;
        case DICE: drawDice(dt); break;
        case SCORES: drawScores(); break;
        case LIGHT: drawLight(); break;
        case SCAPE: drawScapes(); break;
        case METER: drawMeter(dt); break;
        case TUNER: drawTuner(dt); break;
        case PASSWORD: drawPassword(); break;
        case CONVERT: drawConvert(); break;
        case SUBNET: drawSubnet(); break;
        case CRON: drawCron(); break;
        default: signals::draw(); break;
    }
}

void openTimer() { open(TIMER); }
bool stays() { return current == TIMER || current == STOPWATCH || current == FOCUS || current == WORKOUT || current == COUNTDOWN; }

void leave()
{
    radar::want(radar::Mode::Off);
    audio::listen(false);
    forgetPassword();
    stopBreathing();
    if (current == LIGHT) power::torch(false);
}
}  // namespace tools
