#include "stats.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <nvs.h>

#include <algorithm>
#include <cmath>

#include "game_art.h"
#include "gfx.h"
#include "model.h"
#include "scene.h"
#include "services.h"
#include "widgets.h"

using namespace gfx;

namespace stats {
namespace {
Model& m = model::get();
constexpr uint32_t LIME = 0x39FF88;

void span(char* out, size_t n, int minutes)
{
    if (minutes < 60) snprintf(out, n, "%d min", minutes);
    else if (minutes < 60 * 48) snprintf(out, n, "%d h %02d min", minutes / 60, minutes % 60);
    else snprintf(out, n, "%d days %d h", minutes / 1440, minutes / 60 % 24);
}

// "About", 12 dots wide around the height cy. The ~ of the font is two dots high at this size, and looks like a dash
void wave(int x, int cy, uint32_t color)
{
    for (int i = 0; i < 12; ++i) {
        const float top = cy - 1 - 2.4f * sinf((i + .5f) * 2 * PI / 12);
        for (int y = cy - 4; y < cy + 4; ++y) {  // two dots thick, with soft edges
            const float part = std::min(y + 1.f, top + 2) - std::max<float>(y, top);
            if (part > 0) box(x + i, y, 1, 1, color, static_cast<int>(part * 255));
        }
    }
}

void fact(int x, int y, int w, const char* name, const char* value, uint32_t color = TEXT)
{
    text(name, x, y, 18, DIM);
    if (*value == '~') wave(x + w - textWidth(++value, 18) - 16, y + 10, color);
    text(value, x + w, y, 18, color, Align::Right);
    box(x, y + 23, w, 1, 0x8A9AD8, 40);
}

// A row of segments that fills up
void gauge(int x, int y, int w, const char* name, const char* value, float part, uint32_t color)
{
    text(name, x, y, 18, DIM);
    text(value, x + w, y, 18, TEXT, Align::Right);
    ui::cells(x, y + 23, w, 10, part, color);
}
}  // namespace

void battery()
{
    const bool up = tall();
    if (m.battery < 0) {
        ui::page();
        ui::bar("BATTERY", LIME);
        ui::paragraph("No battery found. It plugs into the small white socket on the board.", width() / 2, height() / 2 - 30, 20, DIM, width() - 60, Align::Center);
        return;
    }
    char b[48];
    const uint32_t c = m.battery <= 15 ? RED : m.battery <= 35 ? YELLOW : LIME;
    const core::BatteryMemory& k = m.cell;
    constexpr int STEP = 26, GAP = 6, NOW = 134, WEEK = 146;
    const int pw = up ? width() - 26 : 222, x = 24, w = pw - 28, right = up ? 10 : 10 + pw + GAP, x2 = right + 14, all = width() - 26, wide = all - 28;
    const int sleep = m.sleepSkipped ? 138 : 112, keys = up ? 208 : 140;
    // The panels are part of the background while the page stands still
    const char* state = m.charging ? m.battery >= 100 ? "FULL" : "CHARGING" : "ON BATTERY";
    auto panels = [&](int y) {
        ui::panel(10, y, pw, NOW, state, c);
        if (up) y += NOW + GAP;
        ui::panel(right, y, pw, NOW, "RIGHT NOW", CYAN);
        ui::panel(10, y += NOW + GAP, pw, sleep, "LAST SLEEP", 0x8A6CFF);
        if (up) y += sleep + GAP;
        ui::panel(right, y, pw, up ? 112 : sleep, "TIME LEFT", YELLOW);
        ui::panel(10, y += (up ? 112 : sleep) + GAP, all, WEEK, "LAST 7 DAYS", LIME);
        ui::panel(10, y + WEEK + GAP, all, keys, "BATTERY SIZE AND SLEEP", MAGENTA);
    };
    static float before = -1;
    static int still = 0;
    const float pos = ui::scrolled();
    still = pos == before ? still + 1 : 0;
    before = pos;
    const bool rests = still > 3;
    if (rests) ui::page(games::keyOf({0xBA7, uint32_t(lroundf(pos)), uint32_t(sleep), c, uint32_t(state[0])}), [&] { only(32, height()); panels(32 + GAP - lroundf(pos)); only(); });
    else ui::page();
    ui::bar("BATTERY", LIME);
    const int y0 = ui::scroll(32, height(), GAP * 2 + (up ? 2 * NOW + sleep + 112 + 5 * GAP : NOW + sleep + 3 * GAP) + WEEK + keys) + GAP;
    if (!rests) panels(y0);

    // The cell, in ten blocks. Light runs through it while it charges
    int y = y0;
    const float t = ui::seconds();
    const int cy = y + 32, h = 52, bw = (w - 20) / 10, cw = bw * 10 + 11, full = std::min(10, (m.battery + 5) / 10);
    for (int k = 4; k > 0; --k) box(x - k, cy - k, cw + 2 * k, h + 2 * k, c, 14);
    box(x, cy, cw, h, 0x04060E);
    cell(x, cy, cw, h, 3, c);
    const float run = fmodf(t * 9, 16);
    for (int i = 0; i < 10; ++i) {
        const bool lit = i < full, next = m.charging && m.battery < 100 && i == std::min(full, 9);
        const float wave = m.charging ? std::max(0.f, 1 - fabsf(run - i) * .5f) * .5f : 0;
        const uint32_t top = next ? mix(DARK, c, .3f + .4f * (.5f + .5f * sinf(t * 4))) : lit ? mix(c, 0xFFFFFF, .15f + wave) : 0x1B2140;
        shade(x + 7 + i * bw, cy + 7, bw - 3, h - 14, top, lit || next ? mix(DARK, top, .5f) : 0x12162C);
    }
    snprintf(b, sizeof b, "%d%%", m.battery);
    title(b, x, cy + h + 14, 22, c);
    snprintf(b, sizeof b, "%d mAh", m.battery * m.capacity / 100);
    text(b, x + w, cy + h + 16, 18, TEXT, Align::Right);

    // Now
    if (up) y += NOW + GAP;
    int f = y + 28;
    snprintf(b, sizeof b, "%.2f V", m.volts);
    fact(x2, f, w, "Voltage", b);
    span(b, sizeof b, millis() / 60000);
    fact(x2, f += STEP, w, "Awake for", b);
    float speed;
    const bool known = m.log.speed(speed);
    if (known) snprintf(b, sizeof b, "%+.0f%% an hour", speed);
    else snprintf(b, sizeof b, "in %d min", std::max(1, core::BatteryLog::LEARN - m.log.run()));
    fact(x2, f += STEP, w, "Speed", b, known ? TEXT : DIM);
    if (known) snprintf(b, sizeof b, "%.0f mA", fabsf(speed) * m.capacity / 100);
    fact(x2, f += STEP, w, "Current", known ? b : "-", known ? TEXT : DIM);
    y += NOW + GAP;

    // The last sleep
    f = y + 28;
    if (k.last.seconds) {
        span(b, sizeof b, k.last.seconds / 60);
        fact(x, f, w, "Slept", b);
        snprintf(b, sizeof b, "%.1f%%", k.last.used);
        fact(x, f += STEP, w, "Used", b);
        f += STEP;
        if (k.last.sure()) { snprintf(b, sizeof b, "~%.1f mA", k.last.perHour() * m.capacity / 100); fact(x, f, w, "Drain", b); }
        else text("Sleep longer for a reading", x, f + 2, 16, YELLOW, Align::Left, w);
    } else text("None measured yet", x, f, 18, DIM);
    if (m.sleepSkipped) text("Newest skipped: it charged", x, y + 108, 16, DIM, Align::Left, w);

    // Estimates
    if (up) y += sleep + GAP;
    f = y + 28;
    auto left = [&](const char* name, float perHour) {
        if (perHour > 0) { b[0] = '~'; span(b + 1, sizeof b - 1, static_cast<int>(std::min(m.battery / perHour * 60, 5e6f))); }
        else strcpy(b, "unknown");
        fact(x2, f, w, name, b, perHour > 0 ? TEXT : DIM);
        f += STEP;
    };
    left("Screen", k.lit);
    left("Asleep", k.asleep);
    if (k.lit <= 0) text("Needs 20 min on battery", x2, f + 2, 16, DIM, Align::Left, w);
    else if (k.asleep <= 0) text("Needs 6 hours asleep", x2, f + 2, 16, DIM, Align::Left, w);
    y += (up ? 112 : sleep) + GAP;

    // Seven days
    static float sure = 0;  // until when a second tap clears it
    const int gy = y + 30, gh = 84;
    box(x, gy, wide, gh, 0x04060E, 200);
    for (int i = 0; i <= 4; ++i) box(x, gy + i * (gh - 1) / 4, wide, 1, 0x2A3560);
    constexpr int KEEP = core::WeekLog::KEEP;
    for (int i = 1; i < 7; ++i) box(x + i * wide / 7, gy, 1, gh, 0x2A3560);
    for (int i = 0; i < KEEP; ++i) {
        const int v = k.week.at(i);
        if (v < 0) continue;
        const int a = x + i * wide / KEEP, z = x + (i + 1) * wide / KEEP, bar = 2 + v * (gh - 4) / 100;
        const uint32_t color = k.week.chargingAt(i) ? CYAN : LIME;
        box(a, gy + gh - bar, std::max(1, z - a), bar, color, 70);
        box(a, gy + gh - bar, std::max(1, z - a), 2, color);
    }
    text("7 days ago", x, gy + gh + 6, 16, DIM);
    text("charging", x + wide / 2, gy + gh + 6, 16, CYAN, Align::Center);
    text("now", x + wide, gy + gh + 6, 16, DIM, Align::Right);
    y += WEEK + GAP;

    // Size of the battery, and the button that clears the chart
    y += 30;
    auto size = [](int by) { m.capacity = std::clamp(m.capacity + by, 500, 10000); storage::saveSettings(); };
    ui::button(x, y, 48, 46, LV_SYMBOL_MINUS, TEXT, [=] { size(-100); });
    snprintf(b, sizeof b, "%d mAh", m.capacity);
    text(b, x + 108, y + 12, 20, TEXT, Align::Center);
    ui::button(x + 168, y, 48, 46, LV_SYMBOL_PLUS, TEXT, [=] { size(100); });
    const bool ask = ui::seconds() < sure;
    if (up) y += 52;
    ui::button(up ? x : x2, y, w, 46, ask ? "Tap again to clear" : "Reset chart", ask ? RED : MAGENTA, [] {
        if (ui::seconds() >= sure) { sure = ui::seconds() + 4; return; }
        sure = 0;
        m.cell.week.clear();
        m.saveCell = true;
    });

    y += 52;
    static constexpr int WAITS[] = {0, 10, 30, 60, 120};
    if (m.sleepAfter) snprintf(b, sizeof b, "Sleep after %d min", m.sleepAfter);
    else strcpy(b, "Sleep: never");
    ui::button(x, y, up ? w : 216, 46, b, YELLOW, [] {
        const int* next = std::upper_bound(std::begin(WAITS), std::end(WAITS), m.sleepAfter);
        m.sleepAfter = next == std::end(WAITS) ? 0 : *next;
        storage::saveSettings();
    });
    if (up) text("On battery, with the screen off", x, y + 50, 16, DIM);
    else ui::paragraph("On battery, with the screen off", x2, y + 3, 16, DIM, w);
    ui::scrollEnd();
}

// The chip that keeps programs and settings without power. Bytes
struct Flash { uint32_t program = 0, room = 0, spare = 0; };
static Flash measureFlash()
{
    Flash f;
    const esp_partition_t* running = esp_ota_get_running_partition();
    f.program = ESP.getSketchSize();
    f.room = running->size;
    // Spare: what the layout keeps for a second program and for files. Sidedeck uses neither
    for (auto it = esp_partition_find(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, nullptr); it; it = esp_partition_next(it)) {
        const esp_partition_t* p = esp_partition_get(it);
        const bool files = p->type == ESP_PARTITION_TYPE_DATA && p->subtype == ESP_PARTITION_SUBTYPE_DATA_FAT;
        if (files || (p->type == ESP_PARTITION_TYPE_APP && p->address != running->address)) f.spare += p->size;
    }
    return f;
}

void system()
{
    static const Flash flash = measureFlash();  // can't change while it runs
    static float saved = 0;
    const bool up = tall();
    const int pw = up ? width() - 20 : 227, side = up ? 10 : 243, low = up ? 230 : 38, rows = up ? 164 : 186, gp = up ? 400 : 230, gh0 = up ? 74 : 84, rw = up ? 140 : 150, all = width() - 28 - rw;
    ui::page(0x5F5, [=] {
        ui::panel(10, 38, pw, 186, "MEMORY", CYAN);
        ui::panel(side, low, pw, rows, "VITAL SIGNS", LIME);
        ui::panel(10, gp, all, gh0, up ? "FPS" : "FRAMES A SECOND", MAGENTA);
        ui::panel(18 + all, gp, rw, gh0, "SETTINGS", YELLOW);
    });
    ui::bar("SYSTEM", CYAN);
    static float heat = 0, rate[120] = {};
    static int at = 0, signal = 0;
    static uint32_t slow = 0, quick = 0;
    const uint32_t ms = millis();
    if (!slow || ms - slow > 1000) {
        slow = ms;
        heat = temperatureRead();
        signal = m.wifi ? WiFi.RSSI() : 0;
        storage::measureCard();
        nvs_stats_t n;
        if (nvs_get_stats(nullptr, &n) == ESP_OK && n.total_entries) saved = n.used_entries / float(n.total_entries);
    }
    if (ms - quick > 250) { quick = ms; rate[at] = ui::fps(); at = (at + 1) % 120; }

    char b[48];
    const int x = 24, w = pw - 28, x2 = side + 14, step = up ? 27 : 31;
    int y = 65;
    const float used = 1 - heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / float(heap_caps_get_total_size(MALLOC_CAP_INTERNAL));
    snprintf(b, sizeof b, "%.0f%%", used * 100);
    gauge(x, y, w, "Fast memory", b, used, used > .95f ? RED : CYAN);
    const float big = 1 - heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / float(heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
    snprintf(b, sizeof b, "%.0f%%", big * 100);
    gauge(x, y += 39, w, "Big memory", b, big, MAGENTA);
    const float card = m.cardTotal ? m.cardUsed / float(m.cardTotal) : 0;
    if (!m.sd) strcpy(b, "none");
    else if (!m.cardTotal) strcpy(b, "measuring");
    else snprintf(b, sizeof b, "%.1f of %.0f GB", m.cardUsed / 1024.f, m.cardTotal / 1024.f);
    gauge(x, y += 39, w, "SD card", b, card, YELLOW);
    const float full = flash.program / float(flash.room);
    snprintf(b, sizeof b, "%.2f of %.0f MB", flash.program / 1048576.f, flash.room / 1048576.f);
    gauge(x, y += 39, w, "Program", b, full, full > .97f ? RED : LIME);

    y = low + 27;
    snprintf(b, sizeof b, "%d MHz, %.0f\xC2\xB0%c", static_cast<int>(getCpuFrequencyMhz()), m.metric ? heat : heat * 9 / 5 + 32, m.metric ? 'C' : 'F');
    fact(x2, y, w, "Chip", b, heat > 75 ? RED : heat > 60 ? YELLOW : LIME);
    span(b, sizeof b, ms / 60000);
    fact(x2, y += step, w, "Running for", b);
    if (m.wifi) snprintf(b, sizeof b, "%s, %d dBm", signal > -60 ? "strong" : signal > -75 ? "fair" : "weak", signal);
    else strcpy(b, "not connected");
    fact(x2, y += step, w, "Wi-Fi", b, m.wifi ? TEXT : DIM);
    snprintf(b, sizeof b, "%.1f MB", flash.spare / 1048576.f);
    fact(x2, y += step, w, "Spare storage", b);
    snprintf(b, sizeof b, "%.0f%% full", saved * 100);
    fact(x2, y += step, w, "Saved data", b, saved > .85f ? RED : TEXT);

    // The frame rate, like a heart monitor
    const int gx = 24, gw = all - 28, gy = gp + 26, gh = gh0 - 34;
    for (int i = 0; i <= 2; ++i) box(gx, gy + i * (gh - 1) / 2, gw, 1, 0x8A9AD8, 40);
    for (int i = 0; i < 120; ++i) {
        const int h = std::min(1.f, rate[(at + i) % 120] / 60) * gh, bx = gx + i * gw / 120, bw = std::max(2, gw / 120 - 1);
        const uint32_t c = mix(MAGENTA, CYAN, i / 119.f);
        if (h) box(bx, gy + gh - h, bw, h, c, 30 + i / 2), box(bx, gy + gh - h, bw, 2, mix(c, 0xFFFFFF, .3f));
    }
    snprintf(b, sizeof b, "%.0f", ui::fps());
    title(b, gx + gw - 30, gp + 7, 14, 0xFFFFFF, Align::Right);

    // Back to how it came, but nobody's scores or Wi-Fi are lost. It takes a second tap
    static float sure = 0, done = 0;
    const bool ask = ui::seconds() < sure;
    ui::button(26 + all, gp + 27, rw - 16, gh0 - 34, ask ? "Sure?" : ui::seconds() < done ? "Done" : "Reset", ask ? RED : YELLOW, [] {
        if (ui::seconds() >= sure) { sure = ui::seconds() + 4; return; }
        sure = 0;
        done = ui::seconds() + 2;
        ui::resetTastes();
    });
}
}  // namespace stats
