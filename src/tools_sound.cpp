#include <Arduino.h>
#include <city.h>
#include <esp_heap_caps.h>
#include <listen.h>
#include <scape.h>

#include <algorithm>
#include <cmath>

#include "gfx.h"
#include "model.h"
#include "services.h"
#include "tools_kit.h"
#include "widgets.h"

using namespace gfx;

// What the microphone hears, as a number and as a note, and sounds that never repeat
namespace tools {
namespace {
constexpr uint32_t GREEN = 0x39FF88, ORANGE = 0xFF9A3C;
Model& m = model::get();

// ---- Sound meter ----
// From dB below full scale to roughly dB of sound. Worked out from the chip's settings, not measured against a real
// meter, so the page says "about".
constexpr float OFFSET = 96;
constexpr int HISTORY = 120, LONGEST = 2048;
float level = 0, loudest = 0;
struct Memory { int16_t heard[LONGEST]; float work[LONGEST / 2], history[HISTORY]; };
Memory* memory = nullptr;  // in the big memory: the fast one is scarce
bool begin()
{
    if (!memory) memory = static_cast<Memory*>(heap_caps_calloc(1, sizeof(Memory), MALLOC_CAP_SPIRAM));
    if (memory) audio::listen(true);
    return memory;
}
int written = 0;
float until = 0;

uint32_t danger(float db) { return db < 60 ? mix(CYAN, GREEN, std::max(0.f, db - 30) / 30) : db < 80 ? mix(GREEN, YELLOW, (db - 60) / 20) : mix(YELLOW, 0xFF2040, std::min(1.f, (db - 80) / 15)); }
}  // namespace

void openMeter() { begin(); level = loudest = 0; written = 0; until = 0; }

void drawMeter(float dt)
{
    if (!memory) return;
    float* history = memory->history;
    if (audio::latest(memory->heard, 1024)) {
        const float now = std::max(20.f, core::loudness(memory->heard, 1024) + OFFSET);
        level += (now - level) * std::min(1.f, dt * (now > level ? 14 : 5));
        loudest = std::max(loudest, level);
        if ((until -= dt) <= 0) { until = .25f; history[written++ % HISTORY] = level; }
    }
    power::activity();
    const bool up = tall();
    const int w = width(), cx = up ? w / 2 : 126;
    const uint32_t c = danger(level);
    char b[24];
    snprintf(b, sizeof b, "%d", static_cast<int>(lroundf(level)));
    glitch(b, cx, 62, 44, c, Align::Center);
    text("about, in dB", cx, 114, 18, DIM, Align::Center);
    static constexpr struct { int to; const char* what; } LIKE[] = {{35, "A quiet night"}, {48, "A calm room"}, {62, "People talking"}, {74, "A busy street"}, {85, "Loud: raise your voice"}, {96, "Too loud for long"}, {999, "Protect your ears!"}};
    int k = 0;
    while (level > LIKE[k].to) ++k;
    text(LIKE[k].what, cx, 138, 20, c, Align::Center);
    // Glass tubes that fill up
    const int bx = up ? 16 : 250, by = up ? 180 : 60, bw = up ? w - 32 : 214, n = up ? 24 : 18;
    for (int i = 0; i < n; ++i) {
        const float at = 20 + 85.f * i / n;
        const uint32_t on = danger(at);
        slab(bx + i * bw / n, by, bw / n - 3, 40, level > at ? on : mix(DARK, on, .16f), 3);
    }
    const int peak = bx + std::clamp<int>((loudest - 20) / 85 * bw, 0, bw - 3);
    box(peak, by - 6, 3, 52, 0xFFFFFF);
    snprintf(b, sizeof b, "Loudest %d", static_cast<int>(lroundf(loudest)));
    text(b, bx, by + 54, 18, TEXT);
    ui::button(bx + bw - 90, by + 50, 90, 40, "Reset", CYAN, [] { loudest = level; });
    // The last half minute
    const int gx = 16, gy = up ? 290 : 176, gw = w - 32, gh = up ? 150 : 118;
    cutBox(gx, gy, gw, gh, 0x03050C, 170);
    frame(gx, gy, gw, gh, c, 120);
    constexpr int EDGE = 14;  // clear of the cut corners
    for (int db = 40; db <= 100; db += 20) { const int y = gy + gh - 4 - (db - 20) * (gh - 8) / 90; for (int x = gx + EDGE + (db == 100 ? textWidth("last 30 seconds", 16) + 8 : 0); x < gx + gw - EDGE; x += 8) box(x, y, 3, 1, 0x3A4470); }
    int before = 0;
    for (int i = 0; i < gw - 2 * EDGE; ++i) {
        const float at = i * (HISTORY - 1.f) / (gw - 2 * EDGE - 1);
        const int j = static_cast<int>(at), oldest = std::max(0, written - HISTORY);
        if (oldest + j + 1 >= written) break;
        const float v = history[(oldest + j) % HISTORY] + (history[(oldest + j + 1) % HISTORY] - history[(oldest + j) % HISTORY]) * (at - j);
        const int h = std::clamp<int>((v - 20) * (gh - 8) / 90, 1, gh - 8), y = gy + gh - 4 - h;
        box(gx + EDGE + i, y, 1, h, danger(v), 60);
        box(gx + EDGE + i, i ? std::min(y, before) : y, 1, i ? std::max(2, abs(y - before) + 1) : 2, danger(v));
        before = y;
    }
    text("last 30 seconds", gx + EDGE, gy + 5, 16, 0x8E98BC);
}

// ---- Tuner ----
namespace {
float shownCents = 0, lastHz = 0, quietFor = 9, wait = 0, recent[3];
int note = -1, count = 0;
}
void openTuner() { begin(); note = -1; quietFor = 9; count = 0; }

void drawTuner(float dt)
{
    if (!memory) return;
    quietFor += dt;
    if ((wait -= dt) <= 0 && audio::latest(memory->heard, LONGEST)) {
        wait = .07f;
        if (const float hz = core::pitch(memory->heard, LONGEST, audio::HEARD_RATE, memory->work); hz > 0) {
            recent[count++ % 3] = hz;
            const float a = recent[0], b = recent[1], c = recent[2], mid = count < 3 ? hz : std::max(std::min(a, b), std::min(std::max(a, b), c));  // one slip doesn't count
            const core::Heard h = core::nearest(mid);
            if (h.note != note) { note = h.note; shownCents = h.cents; }
            lastHz = mid;
            shownCents += (h.cents - shownCents) * .35f;
            quietFor = 0;
        } else if (quietFor > .4f) count = 0;
    }
    power::activity();
    const bool up = tall(), live = quietFor < 1.5f && note >= 0;
    const int w = width(), cx = w / 2, y = up ? 210 : 178;
    const bool good = live && fabsf(shownCents) < 5;
    const uint32_t c = !live ? 0x5A6694 : good ? GREEN : fabsf(shownCents) < 15 ? YELLOW : ORANGE;
    char b[32];
    if (live) {
        const char name[] = {core::noteName(note)[0], 0};
        const bool sharp = core::noteName(note)[1];
        for (const int d : {-1, 1, 0}) city::neonWord(target(), way(), name, cx - (sharp ? 10 : 0) + d, (up ? 74 : 54) + d, up ? 15 : 13, c);
        if (sharp) title("#", cx + (up ? 34 : 30), up ? 76 : 56, 22, c);
        snprintf(b, sizeof b, "%d", note / 12 - 1);
        title(b, cx + (up ? 44 : 38), up ? 142 : 112, 14, c);
        snprintf(b, sizeof b, "%.1f Hz", lastHz);
        text(b, up ? cx : w - 24, up ? 176 : 60, 20, TEXT, up ? Align::Center : Align::Right);
        snprintf(b, sizeof b, good ? "In tune" : shownCents < 0 ? "Too low: tighten" : "Too high: loosen");
        text(b, up ? cx : 24, up ? 290 : 60, 20, c, up ? Align::Center : Align::Left);
        if (good) ui::ambience() = {GREEN, core::Glow::Look::Neon};
    } else ui::paragraph("Play one note, close to the device", cx, up ? 110 : 84, 24, DIM, w - 40, Align::Center);
    // The scale, and a bead of light on it
    const int half = w / 2 - 28;
    cutBox(cx - half - 12, y, half * 2 + 24, 58, 0x03050C, 170);
    frame(cx - half - 12, y, half * 2 + 24, 58, c, 130);
    box(cx - half / 10, y + 4, half / 5, 50, GREEN, good ? 90 : 34);
    for (int i = -10; i <= 10; ++i) { const int h = i % 5 ? 10 : 20; box(cx + i * half / 10 - 1, y + 29 - h / 2, 2, h, i ? 0x6A78AC : 0xFFFFFF); }
    if (live) { const int x = cx + lroundf(std::clamp(shownCents, -50.f, 50.f) / 50 * half); orb(x, y + 29, 14, c); }
    text("-50", cx - half, y + 62, 16, 0x8E98BC, Align::Center);
    text("+50", cx + half, y + 62, 16, 0x8E98BC, Align::Center);
    // The strings of a guitar
    static constexpr int STRING[] = {40, 45, 50, 55, 59, 64};
    const int sw = (w - 32) / 6, sy = up ? 370 : 262;
    text("Guitar", cx, sy - (up ? 30 : 22), 18, DIM, Align::Center);
    for (int i = 0; i < 6; ++i) {
        const bool on = live && note == STRING[i];
        const int x = 16 + i * sw;
        slab(x, sy, sw - 6, up ? 60 : 46, on ? c : 0x252C52, 5);
        title(core::noteName(STRING[i]), x + (sw - 6) / 2, sy + (up ? 20 : 12), 14, on ? DARK : TEXT, Align::Center);
    }
}

// ---- Soundscapes ----
void drawScapes()
{
    using core::Scape;
    static constexpr uint32_t COLOR[] = {0, CYAN, 0x4A8CFF, 0xB9C6E8, ORANGE, 0xB24DFF, 0xFF7AB0};
    const bool up = tall();
    const int w = width(), cols = up ? 2 : 3, bw = (w - 24 - (cols - 1) * 8) / cols, bh = up ? 66 : 50, top = 44;
    for (int k = 1; k < Scape::COUNT; ++k) {
        const int i = k - 1, x = 12 + i % cols * (bw + 8), y = top + i / cols * (bh + 8);
        const bool on = m.scape == k;
        ui::button(x, y, bw, bh, Scape::name(k), on ? COLOR[k] : mix(0x4A5480, COLOR[k], .35f), [=] { audio::scape(on ? 0 : k); if (!m.scape) m.scapeLeft = 0; });
    }
    const int y = top + (up ? 3 : 2) * (bh + 8) + (up ? 6 : 2), mid = y + (up ? 34 : 18);
    // What you hear, as light
    for (int i = 0, n = (w - 32) / 9; i < n; ++i) {
        const float v = 3 + (m.scape ? m.level * 90 * (.35f + .65f * fabsf(sinf(ui::seconds() * (1.3f + i % 5 * .37f) + i * 1.7f))) : 0);
        const int h = std::min<int>(up ? 30 : 16, v);
        box(16 + i * 9, mid - h, 6, h * 2, m.scape ? mix(COLOR[m.scape], 0xFFFFFF, i % 7 == 3 ? .4f : 0) : 0x2A3158);
    }
    ui::slider(24, y + (up ? 72 : 42), w - 48, "Volume", m.volume, CYAN, [](int v) { audio::setVolume(v); storage::saveSettings(); });
    char b[32];
    if (m.scapeLeft > 0) snprintf(b, sizeof b, "Stops in %d min", static_cast<int>(m.scapeLeft / 60) + 1);
    else snprintf(b, sizeof b, m.scape ? "Plays until you stop it" : "Pick one");
    const int by = up ? y + 140 : height() - 48;
    text(b, up ? w / 2 : 24, up ? by : by + 10, 18, DIM, up ? Align::Center : Align::Left);
    static constexpr int MINUTES[] = {15, 30, 60};
    static const char* NAME[] = {"15 min", "30 min", "1 hour"};
    const int x0 = up ? 12 : 226, tw = up ? (w - 40) / 3 : 78;
    for (int i = 0; i < 3; ++i) ui::button(x0 + i * (tw + 4), up ? by + 26 : by, tw, 42, NAME[i], 0x8E98BC, [i] { m.scapeLeft = MINUTES[i] * 60; }, m.scape > 0);
}
}  // namespace tools
