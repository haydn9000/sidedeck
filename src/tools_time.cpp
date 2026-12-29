#include <esp_timer.h>
#include <timing.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <string>

#include "gfx.h"
#include "model.h"
#include "services.h"
#include "tools_kit.h"
#include "widgets.h"

using namespace gfx;
using core::Intervals;

// Timer, stopwatch, focus, workout, countdown and breathing. What runs lives in Model and goes on behind other pages: ui.cpp steps it
namespace tools {
namespace {
constexpr uint32_t GREEN = 0x39FF88, ORANGE = 0xFF9A3C, VIOLET = 0xB24DFF, MINT = 0x4CFFD8, QUIET = 0x5A6A9A;
Model& m = model::get();
uint64_t now() { return esp_timer_get_time() / 1000; }

void clockText(char* out, size_t n, long s)
{
    if (s >= 3600) snprintf(out, n, "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
    else snprintf(out, n, "%ld:%02ld", s / 60, s % 60);
}

void dial(int cx, int cy, int r, float part, uint32_t color)  // 60 lights around, as many lit as is left
{
    for (int i = 0; i < 60; ++i) {
        const float a = i * .10472f;
        const bool lit = i < part * 60;
        ball(cx + lroundf(r * sinf(a)), cy - lroundf(r * cosf(a)), i % 5 ? 2 : 4, lit ? color : 0x262D4A);
    }
}

// The big dial with the time in it. Returns where the keys go
struct Place { int x, y, w; };
Place bigTime(float left, float part, uint32_t color, const char* above, const char* below)
{
    const bool up = tall();
    const int cx = up ? width() / 2 : 146, cy = up ? 184 : 176, r = up ? 132 : 128;
    char b[16];
    clockText(b, sizeof b, ceilf(left));
    dial(cx, cy, r, part, color);
    const int cap = titleWidth(b, 44) < 2 * r - 36 ? 44 : 22;
    glitch(b, cx, cy - cap / 2, cap, TEXT, Align::Center);
    text(above, cx, cy - 64, 24, color, Align::Center, 170);
    text(below, cx, cy + 40, 18, DIM, Align::Center, 170);
    return up ? Place{20, 340, width() - 40} : Place{300, 60, 164};
}

void number(int x, int y, int w, const char* label, int value, std::function<void(int)> change)  // up, the number, down
{
    char b[8];
    snprintf(b, sizeof b, "%02d", value);
    text(label, x + w / 2, y, 16, DIM, Align::Center);
    ui::button(x, y + 22, w, 46, LV_SYMBOL_UP, CYAN, [=] { change(1); });
    ui::repeats();
    title(b, x + w / 2, y + 82, 22, TEXT, Align::Center);
    ui::button(x, y + 118, w, 46, LV_SYMBOL_DOWN, CYAN, [=] { change(-1); });
    ui::repeats();
}
}  // namespace

// ---- Timer ----
void drawTimer()
{
    static int part[3] = {0, 10, 0};  // hours, minutes, seconds
    const bool up = tall();
    if (m.timer > 0) {
        char b[32], full[16];
        clockText(full, sizeof full, m.timerFull);
        snprintf(b, sizeof b, "of %s", full);
        const Place p = bigTime(m.timer, m.timer / std::max(1., m.timerFull), m.timerHeld ? QUIET : YELLOW, m.timerHeld ? "Paused" : "Timer", b);
        const int half = (p.w - 8) / 2;
        ui::button(p.x, p.y, p.w, 56, m.timerHeld ? "Go on" : "Pause", YELLOW, [] { m.timerHeld = !m.timerHeld; });
        ui::button(p.x, p.y + 64, half, 56, "+1 min", CYAN, [] { m.timer = std::min(m.timer + 60, 86399.); m.timerFull = std::max(m.timerFull, m.timer); });
        ui::button(p.x + half + 8, p.y + 64, half, 56, "Stop", MAGENTA, [] { m.timer = 0; });
        return;
    }
    static const char* NAME[] = {"Hours", "Minutes", "Seconds"};
    const int w = up ? 94 : 84, y = 42;
    for (int i = 0; i < 3; ++i) number(12 + i * (w + 7), y, w, NAME[i], part[i], [i](int d) { const int n = i ? 60 : 24; part[i] = (part[i] + d + n) % n; });
    static constexpr int MINUTES[] = {1, 3, 5, 10, 30, 60};
    const int bw = up ? 94 : 84, x0 = up ? 12 : 292, y0 = up ? 224 : 64;
    for (int i = 0; i < 6; ++i) {
        char b[12];
        snprintf(b, sizeof b, "%d min", MINUTES[i]);
        const int cols = up ? 3 : 2;
        ui::button(x0 + i % cols * (bw + 7), y0 + i / cols * (up ? 56 : 50), bw, up ? 48 : 42, b, QUIET, [i] { part[0] = MINUTES[i] / 60; part[1] = MINUTES[i] % 60; part[2] = 0; });
    }
    const int all = part[0] * 3600 + part[1] * 60 + part[2];
    ui::button(12, height() - 76, width() - 24, 60, "Start", YELLOW, [all] { m.startTimer(all); }, all > 0);
}

// ---- Stopwatch ----
void drawStopwatch()
{
    auto& s = m.watch;
    const uint64_t at = s.elapsed(now());
    const bool up = tall();
    const int w = up ? width() : 284;
    char b[24], rest[8];
    clockText(b, sizeof b, at / 1000);
    snprintf(rest, sizeof rest, ".%02d", static_cast<int>(at / 10 % 100));
    const int cap = at < 3600000 ? 44 : 22, tw = titleWidth("00:00", cap) + (cap == 22 ? titleWidth("0:0", 22) : 0);
    const int x = (w - tw - 54) / 2;
    glitch(b, x + tw, 70, cap, s.running() ? TEXT : at ? YELLOW : DIM, Align::Right);
    title(rest, x + tw + 4, 70 + cap - 22, 22, CYAN);
    const int by = up ? 144 : 150, bw = (w - 32) / 2;
    ui::button(12, by, bw, 60, s.running() ? "Stop" : at ? "Go on" : "Start", s.running() ? MAGENTA : GREEN, [] { m.watch.running() ? m.watch.stop(now()) : m.watch.start(now()); });
    if (s.running() || !at) ui::button(20 + bw, by, bw, 60, "Lap", CYAN, [] { m.watch.lap(now()); }, s.running());
    else ui::button(20 + bw, by, bw, 60, "Reset", CYAN, [] { m.watch.reset(); });
    const int n = s.kept(), lx = up ? 12 : 296, ly = up ? 222 : 42;
    if (!n) {
        if (up) text("Laps appear here", width() / 2, 250, 18, DIM, Align::Center);
        else ui::paragraph("It runs on while you do something else.", 24, 240, 18, DIM, w - 40), text("Laps appear here", 380, 150, 18, DIM, Align::Center);
        return;
    }
    uint32_t best = UINT32_MAX, worst = 0;
    for (int i = 0; i < n; ++i) { best = std::min(best, s.took(i)); worst = std::max(worst, s.took(i)); }
    ui::list(ly, height() - 8, n, 34, [&](int i, int y) {
        const uint32_t ms = s.took(i), c = n < 3 ? TEXT : ms == best ? GREEN : ms == worst ? ORANGE : TEXT;
        char t[24], k[12];
        clockText(t, sizeof t, ms / 1000);
        snprintf(k, sizeof k, "%d", s.laps() - i);
        box(lx, y, width() - lx - 14, 30, PANEL);
        text(k, lx + 12, y + 6, 18, DIM);
        const std::string whole = std::string(t) + (ms % 1000 / 10 < 10 ? ".0" : ".") + std::to_string(ms % 1000 / 10);
        text(whole.c_str(), width() - 26, y + 6, 18, c, Align::Right);
    });
}

// ---- Focus and workout: rounds of work and rest ----
namespace {
void drawRounds(Intervals& k, int (&plan)[3], bool train)
{
    using Phase = Intervals::Phase;
    const uint64_t at = now();
    const uint32_t color = train ? ORANGE : MAGENTA;
    const bool up = tall();
    char b[48];
    if (k.phase() != Phase::Off) {
        const bool rest = k.phase() == Phase::Rest;
        if (train && k.running()) power::activity();  // no hands free to wake the screen
        snprintf(b, sizeof b, "Round %d of %d", k.round(), k.plan().rounds);
        const char* name = k.paused() ? "Paused" : k.phase() == Phase::Ready ? "Get ready" : rest ? train ? "Rest" : "Break" : train ? "Go!" : "Focus";
        const Place p = bigTime(k.left(at), 1 - k.part(at), k.paused() ? QUIET : k.phase() == Phase::Ready ? YELLOW : rest ? GREEN : color, name, b);
        ui::button(p.x, p.y, p.w, 56, k.paused() ? "Go on" : "Pause", YELLOW, [&k] { k.paused() ? k.resume(now()) : k.pause(now()); });
        ui::button(p.x, p.y + 64, p.w, 56, "Stop", MAGENTA, [&k] { k.stop(); });
        return;
    }
    static const char* NAME[2][3] = {{"Focus", "Break", "Rounds"}, {"Work", "Rest", "Rounds"}};
    const int w = up ? width() - 24 : 290;
    for (int i = 0; i < 3; ++i) {
        const int step = i == 2 ? 1 : train || i == 0 ? 5 : 1, least = i == 1 ? train ? 0 : 1 : step, most = i == 2 ? train ? 30 : 12 : train ? 600 : i ? 60 : 120;
        const int y = 44 + i * 64;
        auto change = [&plan, i, least, most](int d) { plan[i] = std::clamp(plan[i] + d, least, most); storage::saveSettings(); };
        cutBox(12, y, w - 182, 56, 0x03050C, 170);  // beside the keys, never over them
        text(NAME[train][i], 24, y + 17, 20, i == 1 ? GREEN : color);
        if (i == 2) snprintf(b, sizeof b, "%d", plan[i]);
        else if (train) snprintf(b, sizeof b, "%d:%02d", plan[i] / 60, plan[i] % 60);
        else snprintf(b, sizeof b, "%d", plan[i]);
        ui::button(w - 162, y + 4, 48, 48, LV_SYMBOL_MINUS, TEXT, [=] { change(-step); });
        ui::repeats();
        title(b, w - 78, y + 21, 14, TEXT, Align::Center);
        ui::button(w - 40, y + 4, 48, 48, LV_SYMBOL_PLUS, TEXT, [=] { change(step); });
        ui::repeats();
    }
    const int all = plan[0] * plan[2] + plan[1] * (plan[2] - 1), x = up ? 12 : 314, y = up ? 250 : 48, tw = width() - x - 12;
    if (train) clockText(b, sizeof b, all);
    else snprintf(b, sizeof b, all >= 60 ? "%d h %02d" : "%d min", all >= 60 ? all / 60 : all, all % 60);
    text("In all", x + tw / 2, y, 18, DIM, Align::Center);
    title(b, x + tw / 2, y + 28, 22, TEXT, Align::Center);
    ui::paragraph(train ? "Ten seconds to get ready. It beeps before each change." : "Times in minutes. A sound tells you when to stop and start.", x + tw / 2, y + 66, 16, DIM, tw, Align::Center);
    ui::button(12, height() - 76, width() - 24, 60, "Start", color, [&k, &plan, train] {
        const int unit = train ? 1 : 60;
        if (train) audio::say(core::Line::GetReady, .2f); else audio::say(core::Line::Focus, .2f);
        k.start({plan[0] * unit, plan[1] * unit, plan[2], train ? 10 : 0}, now());
    });
}
}  // namespace

void drawFocus() { drawRounds(m.focus, m.focusPlan, false); }
void drawWorkout() { drawRounds(m.workout, m.workoutPlan, true); }

// ---- Countdown: days until something ----
namespace {
constexpr size_t MOST = 12, NAME = 24;
int chosen = -1;  // the one whose date is being set
tm today()
{
    const time_t s = time(nullptr);
    tm p;
    localtime_r(&s, &p);
    return p;
}

void setDay(Occasion& o)
{
    static const char* MONTH[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    const bool up = tall();
    const int w = width(), bw = (w - 40) / 3;
    text(o.name.c_str(), 16, 46, 24, VIOLET, Align::Left, w - 130);
    ui::button(w - 104, 40, 92, 40, "Rename", QUIET, [] {
        ui::type("RENAME", VIOLET, m.occasions[chosen].name, NAME, [](const std::string& s) { m.occasions[chosen].name = s; storage::saveSettings(); });
    });
    for (int i = 0; i < 3; ++i) {
        const int x = 12 + i * (bw + 8), y = up ? 110 : 90, gap = up ? 60 : 38;
        auto change = [&o, i](int d) {
            if (i == 1) o.month = (o.month + d + 11) % 12 + 1;
            if (i == 2) o.year = std::clamp(o.year + d, 2025, 2099);
            const int days = core::daysIn(o.year, o.month);
            if (i == 0) o.day = (o.day - 1 + d + days) % days + 1;
            o.day = std::min(o.day, days);
        };
        char b[8];
        snprintf(b, sizeof b, "%d", i ? o.year : o.day);
        ui::button(x, y, bw, 46, LV_SYMBOL_UP, CYAN, [=] { change(1); });
        ui::repeats();
        title(i == 1 ? MONTH[o.month - 1] : b, x + bw / 2, y + 46 + (gap - 14) / 2, 14, TEXT, Align::Center);
        ui::button(x, y + 46 + gap, bw, 46, LV_SYMBOL_DOWN, CYAN, [=] { change(-1); });
        ui::repeats();
    }
    const int half = (w - 32) / 2, y = height() - 72;
    ui::button(12, y, half, 56, "Delete", MAGENTA, [] { m.occasions.erase(m.occasions.begin() + chosen); chosen = -1; storage::saveSettings(); });
    ui::button(20 + half, y, half, 56, "Done", VIOLET, [] { chosen = -1; storage::saveSettings(); });
}
}  // namespace

void openCountdown() { chosen = -1; }

void drawCountdown()
{
    const int w = width(), end = height() - 66;
    if (!m.timeValid) { ui::paragraph("Set the clock first: Apps, Clock.", 24, 90, 24, TEXT, w - 48); return; }
    if (chosen >= 0 && chosen < static_cast<int>(m.occasions.size())) { setDay(m.occasions[chosen]); return; }
    const tm t = today();
    const long day = core::dayNumber(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    auto left = [day](const Occasion& o) { return core::dayNumber(o.year, o.month, o.day) - day; };
    // The next one first, what is over last
    std::vector<int> order;
    for (int i = 0; i < static_cast<int>(m.occasions.size()); ++i) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) { const long x = left(m.occasions[a]), y = left(m.occasions[b]); return (x < 0) != (y < 0) ? y < 0 : x < 0 ? x > y : x < y; });
    if (order.empty()) {
        text("Nothing to wait for", 24, 84, 28, TEXT, Align::Left, w - 48);
        ui::paragraph("A birthday, a holiday, an exam: add it, and count the days.", 24, 128, 18, DIM, w - 48);
    }
    ui::list(42, end - 8, order.size(), 66, [&](int i, int y) {
        const int at = order[i];
        const Occasion& o = m.occasions[at];
        const long d = left(o);
        const uint32_t c = d < 0 ? DIM : d == 0 ? YELLOW : d <= 7 ? MAGENTA : VIOLET;
        char b[24];
        cutBox(14, y, w - 34, 58, mix(DARK, c, .16f));
        frame(14, y, w - 34, 58, c);
        tm p{};
        p.tm_year = o.year - 1900; p.tm_mon = o.month - 1; p.tm_mday = o.day; p.tm_hour = 12; p.tm_isdst = -1;
        mktime(&p);
        text(o.name.c_str(), 28, y + 8, 20, d < 0 ? DIM : TEXT, Align::Left, w - 170);
        strftime(b, sizeof b, "%a %d %b %Y", &p);
        text(b, 28, y + 33, 16, DIM);
        if (d == 0) title("TODAY", w - 34, y + 22, 14, c, Align::Right);
        else {
            snprintf(b, sizeof b, "%ld", labs(d));
            title(b, w - 34, y + 9, 22, c, Align::Right);
            text(d < 0 ? "days ago" : d == 1 ? "day" : "days", w - 34, y + 36, 16, DIM, Align::Right);
        }
        ui::hit(14, y, w - 34, 58, [at] { chosen = at; });
    });
    ui::button(14, end, w - 28, 54, "Add a day", VIOLET, [t] {
        ui::type("WHAT FOR?", VIOLET, "", NAME, [t](const std::string& s) {
            m.occasions.push_back({s, std::clamp(t.tm_year + 1900, 2025, 2099), t.tm_mon + 1, t.tm_mday});
            chosen = m.occasions.size() - 1;
            storage::saveSettings();
        });
    }, m.occasions.size() < MOST);
}

// ---- Breathe ----
namespace {
bool breathing = false, sounds = true;
int rhythm = 0, minutes = 2, lastPhase = -1;
float since = 0;
}  // namespace

void stopBreathing() { breathing = false; }

void drawBreathe(float dt)
{
    struct Rhythm { const char *name, *about; float s[4]; };
    static constexpr Rhythm ALL[] = {{"Even", "In 5, out 5. For any time", {5, 0, 5, 0}}, {"Box", "In 4, hold 4, out 4, hold 4. To concentrate", {4, 4, 4, 4}}, {"Slow", "In 4, hold 7, out 8. Before you sleep", {4, 7, 8, 0}}};
    static const char* SAY[] = {"Breathe in", "Hold", "Breathe out", "Hold"};
    const bool up = tall();
    const int w = width(), cx = up ? w / 2 : 160, cy = up ? 170 : 176;
    core::Breath b{0, 0, .25f + .12f * sinf(ui::seconds())};
    if (breathing) {
        power::activity();
        since += dt;
        b = core::breathe(ALL[rhythm].s, since);
        static constexpr core::Line LINE[] = {core::Line::BreatheIn, core::Line::Hold, core::Line::BreatheOut, core::Line::Hold};
        if (b.phase != lastPhase && sounds && !(since > minutes * 60 && b.phase == 0) && !audio::say(LINE[b.phase])) audio::tone(b.phase == 0 ? audio::Tone::Pad3 : b.phase == 2 ? audio::Tone::Pad0 : audio::Tone::Pad1);
        lastPhase = b.phase;
        if (since > minutes * 60 && b.phase == 0) { breathing = false; audio::tone(audio::Tone::Chime); if (sounds) audio::say(core::Line::WellDone, .5f); }
    }
    // A flower of light: its petals drift outward as the lungs fill
    const int most = up ? 122 : 126;
    const uint32_t c = b.phase == 2 ? CYAN : MINT;
    for (int ring = 3; ring >= 1; --ring) {
        const float r = 24 + (most - 30) * ring / 3.f * (.25f + .75f * b.size), turn = ui::seconds() * (ring % 2 ? .12f : -.12f);
        for (int i = 0; i < 12; ++i) {
            const float a = i * .5236f + turn;
            ball(cx + lroundf(r * cosf(a)), cy + lroundf(r * sinf(a)), 3 + lroundf(b.size * ring * 2), mix(ring == 2 ? VIOLET : c, DARK, .1f + ring * .14f));
        }
    }
    ball(cx, cy, 26 + lroundf(10 * b.size), c);
    if (breathing) {
        char s[16];
        snprintf(s, sizeof s, "%d", static_cast<int>(ceilf(b.left)));
        title(s, cx, cy - 11, 22, DARK, Align::Center);
        const int x = up ? w / 2 : 384, y = up ? 312 : 100, left = std::max(0.f, minutes * 60 - since);
        text(SAY[b.phase], x, y, 28, b.phase == 2 ? CYAN : MINT, Align::Center);
        snprintf(s, sizeof s, "%d:%02d", left / 60, left % 60);
        text(s, x, y + 40, 20, DIM, Align::Center);
        ui::button(up ? 20 : 304, height() - 84, up ? w - 40 : 160, 56, "Stop", MAGENTA, [] { breathing = false; });
        return;
    }
    const int x = up ? 12 : 304, bw = up ? 94 : 164, y = up ? 306 : 42;
    for (int i = 0; i < 3; ++i) ui::button(up ? x + i * (bw + 7) : x, up ? y : y + i * 46, bw, 40, ALL[i].name, i == rhythm ? MINT : QUIET, [i] { rhythm = i; });
    if (up) text(ALL[rhythm].about, w / 2, y + 50, 16, DIM, Align::Center, w - 16);
    else text(ALL[rhythm].about, cx, height() - 22, 16, DIM, Align::Center, 300);
    char s[16];
    snprintf(s, sizeof s, "%d min", minutes);
    const int y2 = up ? y + 76 : 184, half = up ? 144 : bw;
    ui::button(x, y2, half, 44, s, CYAN, [] { minutes = minutes == 1 ? 2 : minutes == 2 ? 5 : minutes == 5 ? 10 : 1; });
    ui::button(up ? x + half + 8 : x, up ? y2 : y2 + 50, half, up ? 44 : 40, sounds ? "Sound on" : "Sound off", sounds ? YELLOW : QUIET, [] { sounds = !sounds; });
    ui::button(x, up ? height() - 48 : height() - 40, up ? w - 24 : bw, up ? 42 : 36, "Start", MINT, [] { breathing = true; since = 0; lastPhase = -1; });
}
}  // namespace tools
