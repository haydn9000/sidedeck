#include "ui.h"

#include <Arduino.h>
#include <editor.h>
#include <alarm.h>
#include <extra/libs/qrcode/qrcodegen.h>
#include <lv_port.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include "game_art.h"
#include "games.h"
#include "gfx.h"
#include "model.h"
#include <buddy.h>
#include <stations.h>
#include <sun.h>

#include "scene.h"
#include "services.h"
#include "stats.h"
#include "tools.h"
#include "widgets.h"

using namespace gfx;

namespace ui {
namespace {
struct Hit { int x, y, w, h; std::function<void()> tap; std::function<void(int)> drag; bool again = false; };  // again: repeats while held

Model& m = model::get();
std::vector<Hit> hits;
Screen screen = Screen::City;
int pressed = -1;       // index into hits; -1 = none
uint32_t epoch = 0, pressEpoch = 0;  // changes with the screen, so a press never lands on a new one
float t = 0, cheerUntil = 0, fade = 1, dark = 0, robotX = 240, shownFps = 0;
int fadeDir = 0, confirmDelete = -1;
bool emptied = false;  // it goes off because the battery is empty
bool visible = true;
uint32_t last = 0;
uint64_t millis64() { return esp_timer_get_time() / 1000; }
core::Alarm alarmRule;
bool held = false, swallow = false;  // a finger is down; it only woke the screen
uint32_t heldSince = 0, repeated = 0;  // repeated: when a held key last worked again, 0 = not yet
Finger heldAt{};
struct {
    bool on, drawing, grabbed, moving;  // on: this frame has one
    int top, bottom, y;                 // y: of the finger
    float pos, speed, max;
    uint32_t at;
} area{};
float frameTime = 0;
Ambience mood;
Screen tab = Screen::City;  // where "back" goes
int startX = 0, startY = 0;  // of this touch
float viewer = 0;            // -8..8: where you look from. Sways a little, and leans to a finger
struct { int id = -1; uint32_t epoch = 0; float in = 0, speed = 0; } sunk;  // the key that goes down, or comes back up
float depthOf(int id) { return sunk.id == id && sunk.epoch == epoch ? sunk.in : 0; }
// Keys that stay as they are get drawn into the page's background once: page() does that, button() keeps the list
struct Face { int x, y, w, h; uint32_t color; bool enabled; char label[24]; bool is(const Face& o) const { return x == o.x && y == o.y && w == o.w && h == o.h && color == o.color && enabled == o.enabled; } };
constexpr int FACES = 72;
Face* faces = nullptr;
int faceCount = 0, facesBefore = 0, faceAge = 0;
bool facesLaid = false, facesOn = false;  // in the background already; this page called page()
struct { bool on = false, shift = true, signs = false, sure = false; std::string title; core::Editor edit; uint32_t color = 0; size_t most = 0; std::function<void(const std::string&)> done; std::function<void()> erase;
         int top = 0, tapX = -1, tapY = -1, downX = 0; bool slides = false, twice = false; uint32_t tapped = 0; } writing;  // top: the first line in sight. tapX: a finger wants the cursor there; tapY -1: on the same line. twice: tapped again, for the word
bool canTurn() { return screen != Screen::Game || games::turns(); }
#if SIDEDECK_DEV
Fake faked;
#endif

struct Now { bool valid; float hour; int minutes, day; tm parts; };
Now now()
{
    Now n{};
    const time_t s = time(nullptr);
    localtime_r(&s, &n.parts);
    n.valid = m.timeValid;
    n.minutes = n.parts.tm_hour * 60 + n.parts.tm_min;
    n.day = n.parts.tm_year * 400 + n.parts.tm_yday;
    n.hour = n.valid ? n.minutes / 60.f : 20.7f;
#if SIDEDECK_DEV
    if (faked.hour >= 0) { n.valid = true; n.hour = faked.hour; n.minutes = lroundf(faked.hour * 60) % 1440; }
#endif
    return n;
}

bool placed()  // is it known where you are?
{
#if SIDEDECK_DEV
    if (faked.nowhere) return false;
#endif
    return !std::isnan(m.lat) && !std::isnan(m.lon);
}
// Today's sun where you are. Without a city it rises at 7
core::Sun sun()
{
    static core::Sun s;
    static int day = -1;
    static float lat = NAN, lon = NAN;
    const Now n = now();
    if (!n.valid || !placed()) { day = -1; return {}; }
    if (day == n.parts.tm_yday && lat == m.lat && lon == m.lon) return s;
    day = n.parts.tm_yday; lat = m.lat; lon = m.lon;
    const time_t at = time(nullptr);
    tm far;
    gmtime_r(&at, &far);
    far.tm_isdst = n.parts.tm_isdst;
    return s = core::sunOf(lat, lon, day, (at - mktime(&far)) / 60);
}
float skyHour() { const Now n = now(); return n.valid ? core::skyHour(n.minutes, sun()) : n.hour; }

Sky skyNow()
{
#if SIDEDECK_DEV
    if (faked.sky >= 0) return static_cast<Sky>(faked.sky);
#endif
    return model::sky(m.weather);
}

int deg(float c) { return lroundf(m.metric ? c : c * 9 / 5 + 32); }

}  // namespace
void cells(int x, int y, int w, int h, float part, uint32_t color)
{
    const int n = w / 8;
    for (int i = 0; i < n; ++i) {
        const bool on = i * 8 + 4 <= part * w;
        const uint32_t c = on ? mix(mix(DARK, color, .4f), color, i * 8 / std::max(8.f, part * w)) : 0x1B2140;
        for (int j = 0; j < h; j += 2) box(x + i * 8 + (h - 2 - j) / 3, y + j, 5, 2, c);
    }
}
void panel(int x, int y, int w, int h, const char* name, uint32_t color)
{
    glass(x, y, w, h, color);
    title(name, x + 14, y + 10, 10, mix(color, 0xFFFFFF, .4f));
    for (int i = 0; i < 3; ++i) box(x + w - 36 + i * 6, y + 12, 3, 6, color, 100 + i * 60);
}
// Cells that grow brighter, and a tube of light to hold
static void lever(int x, int y, int w, int value, uint32_t color, std::function<void(int)> set)
{
    const int at = std::clamp(x + w * value / 100, x + 5, x + w - 5);
    cells(x, y - 6, w, 12, float(at - x) / w, color);
    for (int k = 3; k > 0; --k) box(at - 4 - k * 2, y - 11 - k, 8 + k * 4, 22 + k * 2, color, 40);
    box(at - 5, y - 12, 10, 24, color);
    box(at - 3, y - 10, 6, 20, 0xFFFFFF);
    hits.push_back({x - 8, y - 28, w + 16, 46, nullptr, [=](int tx) { set(std::clamp((tx - x) * 100 / w, 0, 100)); }});
}
void slider(int x, int y, int w, const char* label, int value, uint32_t color, std::function<void(int)> set)
{
    char v[8];
    snprintf(v, sizeof v, "%d%%", value);
    text(label, x, y, 18, color);
    text(v, x + w, y, 18, TEXT, Align::Right);
    lever(x, y + 34, w, value, color, std::move(set));
}
namespace {

void duration(char* out, size_t n, int s) { snprintf(out, n, s >= 3600 ? "%d:%02d:%02d" : "%d:%02d", s >= 3600 ? s / 3600 : s / 60, s >= 3600 ? s / 60 % 60 : s % 60, s % 60); }

// ---- City ----
// What it says, and what a tap on it opens
std::function<void()> billboard(std::string& top, std::string& bottom)
{
    auto tool = [](int id) { return [id] { tools::open(id); }; };
    auto page = [](Screen s) { return [s] { open(s); }; };
    char b[24];
    const int slot = static_cast<int>(t / 5);
    if (m.ringing) {
        const bool timer = m.timer < 0;
        top = timer ? "TIMER" : "WAKE UP";
        bottom = "tap me";
        return [timer] { m.hush(); audio::ring(false); if (timer) tools::open(tools::TIMER); else open(Screen::Clock); };
    }
    if (m.recording) { top = "REC"; bottom = "listening"; return page(Screen::Notes); }
    if (m.timer > 0) { duration(b, sizeof b, ceil(m.timer)); top = m.timerHeld ? "PAUSED" : "TIMER"; bottom = b; return tool(tools::TIMER); }
    for (const auto* k : {&m.workout, &m.focus}) {
        if (k->phase() == core::Intervals::Phase::Off) continue;
        duration(b, sizeof b, ceilf(k->left(millis64())));
        top = k->paused() ? "PAUSED" : k->phase() == core::Intervals::Phase::Rest ? "BREAK" : k == &m.focus ? "FOCUS" : "WORK";
        bottom = b;
        return tool(k == &m.focus ? tools::FOCUS : tools::WORKOUT);
    }
    struct Entry { std::string top, bottom; std::function<void()> go; };
    std::vector<Entry> all;
    int left = 0;
    for (const auto& d : m.board) left += !d.done;
    if (left) all.push_back({"TO DO", std::to_string(left) + (left == 1 ? " thing" : " things"), page(Screen::Board)});
    if (m.watch.running()) { duration(b, sizeof b, m.watch.elapsed(millis64()) / 1000); all.push_back({"STOPWATCH", b, tool(tools::STOPWATCH)}); }
    if (m.timeValid) {
        const tm p = now().parts;
        for (const auto& o : m.occasions) {
            const long left = core::dayNumber(o.year, o.month, o.day) - core::dayNumber(p.tm_year + 1900, p.tm_mon + 1, p.tm_mday);
            if (left >= 0 && left <= 30) all.push_back({left == 0 ? "TODAY" : left == 1 ? "TOMORROW" : std::to_string(left) + " DAYS", o.name, tool(tools::COUNTDOWN)});
        }
    }
    if (m.playing || m.scape) all.push_back({"ON AIR", m.scape ? "city sounds" : m.fromSd ? "SD card" : "radio", m.scape ? std::function<void()>(tool(tools::SCAPE)) : page(Screen::Radio)});
    if (m.alarmOn) { snprintf(b, sizeof b, "%02d:%02d", m.alarmMin / 60, m.alarmMin % 60); all.push_back({"ALARM", b, page(Screen::Clock)}); }
    if (!m.wifi && m.wifiName.empty()) all.push_back({"HELLO!", m.buddy ? "tap robot" : "tap crab", page(Screen::Settings)});
    if (all.empty()) all.push_back({"BOARD", "all clear", page(Screen::Board)});
    const Entry& e = all[slot % all.size()];
    top = e.top;
    bottom = e.bottom;
    return e.go;
}

// A small neon sign on a dark plate, so it can be read against any sky
void weatherSign(int x, int y, const Now& n)
{
    constexpr int PLATE = 146, TALL = 50;
    const Weather& w = m.weather;
    const Sky sky = skyNow();
    const bool night = n.valid && (n.minutes < sun().rise || n.minutes >= sun().set), few = w.code == 1 || w.code == 2, fog = w.code == 45 || w.code == 48;
    const uint32_t edge = sky == Sky::Rain ? CYAN : sky == Sky::Snow ? 0xFFFFFF : sky == Sky::Cloud || night ? 0x9FB4FF : YELLOW;
    cutBox(x, y, PLATE, TALL, 0x060814, 205);
    frame(x, y, PLATE, TALL, edge, 220);
    const int cx = x + 25, cy = y + 24;
    if (sky == Sky::Clear || few) {
        const int sx = few ? cx + 6 : cx, sy = few ? cy - 6 : cy, r = few ? 8 : 10;
        if (night) { ball(sx, sy, r, 0xE8EEFF); ball(sx + r / 2, sy - r / 3, r - 1, 0x060814); }
        else {
            for (int i = 0; i < 8; ++i) { const float a = i * .7854f + t * .3f; ball(sx + lroundf(cosf(a) * (r + 5)), sy + lroundf(sinf(a) * (r + 5)), 1, YELLOW); }
            ball(sx, sy, r, 0xFFC820);
        }
    }
    if (sky != Sky::Clear || few) {
        const int up = sky == Sky::Rain || sky == Sky::Snow ? 5 : few ? -3 : 0;
        const uint32_t c = sky == Sky::Rain ? 0xA8B8E0 : 0xDCE6FF;
        if (fog) for (int i = 0; i < 4; ++i) box(cx - 15 + lroundf(2 * sinf(t + i * 2)), cy - 10 + i * 6, 30, 3, c);
        else { ball(cx - 8, cy + 2 - up, 6, c); ball(cx + 1, cy - 3 - up, 9, c); ball(cx + 10, cy + 2 - up, 6, c); box(cx - 8, cy + 2 - up, 19, 7, c); }
        for (int i = 0; up == 5 && i < 3; ++i) {
            const int fall = static_cast<int>(t * (sky == Sky::Rain ? 22 : 9) + i * 4) % 10;
            if (sky == Sky::Rain) box(cx - 8 + i * 8, cy + 6 + fall, 2, 5, CYAN); else box(cx - 8 + i * 8, cy + 6 + fall, 3, 3, 0xFFFFFF);
        }
    }
    char b[16];
    snprintf(b, sizeof b, "%d", deg(w.temp));
    title(b, x + 50, y + 7, 22, 0xFFFFFF);
    const int dx = x + 54 + titleWidth(b, 22);
    box(dx + 1, y + 7, 4, 2, 0xFFFFFF); box(dx + 1, y + 12, 4, 2, 0xFFFFFF); box(dx - 1, y + 8, 2, 5, 0xFFFFFF); box(dx + 5, y + 8, 2, 5, 0xFFFFFF);
    text(model::describe(w.code), x + 50, y + 31, 16, mix(edge, 0xFFFFFF, .5f), Align::Left, PLATE - 54);
}

void city()
{
    const Now n = now();
    std::string top, bottom;
    const auto sign = billboard(top, bottom);
    city::Look k;
    k.clock = n.valid; k.minutes = n.minutes; k.weather = static_cast<city::Weather>(skyNow()); k.t = t; k.lights = fade;
    k.music = m.playing || m.scape; k.level = m.level; k.alert = m.ringing; k.cheer = t < cheerUntil;
    k.sleeping = (n.hour >= 23 || n.hour < 6) && !k.music && !k.alert && !k.cheer;
    k.top = top.c_str(); k.bottom = bottom.c_str();
    static float camera = 80;  // standing up, two thirds of the city fit: follow the robot
    camera += std::clamp((std::clamp(robotX - 160, 0.f, 160.f) - camera) * std::min(1.f, frameTime * 1.5f), -40 * frameTime, 40 * frameTime);
    int left = tall() ? lroundf(camera) : 0;
    const int y0 = tall() ? 0 : city::WIDE_ROWS - city::H;
    if (!scene::draw(k, left, std::clamp(viewer + (tall() ? (camera - 80) / 20 : 0), -8.f, 8.f), left, robotX)) {  // still unpacking
        box(0, 0, width(), height(), 0);
        glitch("SIDEDECK", width() / 2, height() / 2 - 50, 22, CYAN, Align::Center);
        static city::Buddy runner;
        runner.step(frameTime, city::Buddy::Act::Run, 1, 0, 300 * frameTime);
        for (int i = 0; i < 7; ++i) box((i * 73 + 4000 - static_cast<int>(t * 300)) % width(), height() / 2 + 92 + i % 3 * 3, 18, 1, i % 2 ? CYAN : MAGENTA, 160);
        runner.draw(target(), way(), width() / 2, height() / 2 + 90, 60, art::sprites());
        fade = 0;
        return;
    }
    if (fade < 1 || m.ringing) {  // no tabs then: nothing below the picture
        const int below = tall() ? city::H : city::WIDE_ROWS;
        box(0, below, width(), height() - below, 0);
    }
    if (fade < 1) return;

    for (int j = 0; j < 40; j += 2) box(0, j, width(), 2, 0x04050C, j < 26 ? 130 : 130 - (j - 26) * 9);  // calm behind the status
    char b[48] = "--:--";
    if (n.valid) snprintf(b, sizeof b, "%02d:%02d", n.minutes / 60, n.minutes % 60);
    const int cy = tall() ? 44 : 31;  // lying down it just clears the billboard
    for (const int d : {-3, 3}) title(b, (tall() ? 18 : 10) + d, cy + d / 2, 44, 0x04050C);  // a dark edge, for bright skies
    glitch(b, tall() ? 18 : 10, cy, 44, TEXT);
    hit(0, cy - 10, 240, 84, [] { open(Screen::Clock); });
    if (n.valid) { strftime(b, sizeof b, "%a %d %b", &n.parts); const int x = tall() ? 20 : 12; for (const int d : {-1, 1}) text(b, x + d, cy + 52 + d, 20, 0x04050C); text(b, x, cy + 52, 20, YELLOW); }
    if (m.weather.valid) {
        const int x = tall() ? 14 : 326, y = tall() ? cy + 82 : 36;
        weatherSign(x, y, n);
        hit(x - 6, y - 4, 160, 60, [] { open(Screen::Weather); });
    }

    if (m.ringing) { hit(0, 0, width(), height(), [] { m.hush(); audio::ring(false); cheer(); }); hit(200 - left, 220 + y0, 126, 64, sign); return; }
    auto place = [&](int x, int y, int w, int h, Screen s) { hit(x - left, y + y0, w, h, [s] { open(s); }); };
    place(22, 222, 80, 146, Screen::Clock);
    place(103, 294, 92, 74, Screen::Arcade);
    place(200, 220, 126, 148, Screen::Board);
    hit(200 - left, 220 + y0, 126, 64, sign);  // the billboard above it leads to what it shows
    place(332, 60, 56, 308, Screen::Radio);
    place(388, 270, 70, 98, Screen::Notes);
    hit(robotX - 30 - left, 340 + y0, 60, 74, [] { cheer(); open(Screen::Settings); });
}

// ---- Apps ----
void apps()
{
    static char alarm[24], notes[24], todo[24], sky[32];
    if (m.alarmOn) snprintf(alarm, sizeof alarm, "Alarm %02d:%02d", m.alarmMin / 60, m.alarmMin % 60);
    else strcpy(alarm, "And alarm");
    if (m.weather.valid) snprintf(sky, sizeof sky, "%d\xC2\xB0 now", deg(m.weather.temp));
    else strcpy(sky, "Next hours");
    snprintf(notes, sizeof notes, "%d saved", static_cast<int>(m.notes.size()));
    snprintf(todo, sizeof todo, "%d to do", static_cast<int>(std::count_if(m.board.begin(), m.board.end(), [](const Todo& d) { return !d.done; })));
    auto app = [](Screen s, int icon, const char* name, const char* about, uint32_t c, const char* section = nullptr) { return Tile{icon, name, about, c, [s] { open(s); }, section}; };
    const Tile all[] = {app(Screen::Clock, art::CLOCK, "Clock", alarm, YELLOW, "Every day"), app(Screen::Weather, art::WEATHER, "Weather", sky, 0xDDE6FF), app(Screen::Board, art::BOARD, "To-do list", todo, MAGENTA), app(Screen::Notes, art::NOTES, "Voice notes", notes, CORAL),
                        tools::tile(tools::TIMER, "Time"), tools::tile(tools::STOPWATCH), tools::tile(tools::COUNTDOWN), tools::tile(tools::FOCUS),
                        app(Screen::Radio, art::RADIO, "Radio", m.playing ? "Playing" : m.wifi ? "Web or SD" : "From SD card", CYAN, "Music and wellbeing"), tools::tile(tools::SCAPE), tools::tile(tools::BREATHE), tools::tile(tools::WORKOUT),
                        app(Screen::Settings, art::SETTINGS, "Settings", "Sound, Wi-Fi", 0xB9C4E6, "Device and home"), app(Screen::Battery, art::BATTERY, "Battery", m.charging ? "Charging" : "Time left", 0x39FF88), app(Screen::System, art::SYSTEM, "System", "Vital signs", CYAN), app(Screen::Lights, art::HOUSE, "Lights", m.home ? "At home" : "Home Assistant", YELLOW)};
    tiles(all, std::size(all));
    bar("APPS", YELLOW);
}

// ---- The tabs ----
void tabBar()
{
    static const char* NAME[] = {"Home", "Apps", "Games", "Tools", "Signals"};
    static constexpr uint32_t COLOR[] = {0xFF7A3C, YELLOW, MAGENTA, 0x39FF88, CYAN};
    constexpr int DOCK = 46, SLANT = 10;
    const int w = width() / TABS, y = height() - DOCK, all = width();
    shade(0, y, all, 30, 0x1A1038, 0x05060D);
    box(0, y + 30, all, DOCK - 30, 0x05060D);
    for (int x = 0; x < all; x += 8) box(x, y + DOCK - 3, 4, 1, 0x2A2F55);
    static float lit = 0;  // where the lit pane is: it glides to the new tab
    lit += (static_cast<int>(screen) - lit) * std::min(1.f, frameTime * 18);
    for (int i = 0; i < TABS; ++i) {
        const bool on = static_cast<int>(screen) == i;
        const uint32_t c = COLOR[i];
        const int x = on ? lroundf(lit * w) : i * w;
        if (on) {
            // A lit pane with slanted sides, brightest at its top edge
            for (int j = 3; j < DOCK; ++j) box(x + SLANT / 2 - j * SLANT / DOCK, y + j, w, 1, c, 105 - j * 2);
            const int glint = static_cast<int>(t * 60) % (w + 60) - 20;
            box(x + 4, y, w, 3, c);
            box(std::clamp(x + 4 + glint, x + 4, x + w), y, 12, 3, 0xFFFFFF, 200);
            box(x + 4, y + 3, w, 2, c, 120);
            box(x + 4, y + 5, w, 2, c, 60);
            for (const int side : {0, 1}) {  // brackets at the bottom
                if (tall()) break;  // no room beside the name
                const int bx = side ? x + w - 14 : x + 2;
                box(bx, y + DOCK - 3, 8, 2, c);
                box(side ? bx + 6 : bx, y + DOCK - 9, 2, 7, c);
            }
        } else {
            box(x + 4, y, w - 2, 1, mix(DARK, c, .55f));
            box(x + w / 2 - 6, y + DOCK - 3, 12, 1, mix(DARK, c, .6f));
        }
        if (i && !on && static_cast<int>(screen) != i - 1) for (int j = 6; j < DOCK - 5; ++j) box(x + SLANT / 2 - j * SLANT / DOCK, y + j, 1, 1, 0x3A3F72);
        const int cx = i * w + w / 2, iy = y + 6;
        if (on) { barIcon(i, cx - 1, iy, mix(DARK, MAGENTA, .8f)); barIcon(i, cx + 1, iy, mix(DARK, CYAN, .7f)); }
        barIcon(i, cx, iy, on ? 0xFFFFFF : mix(DARK, c, .88f));
        text(NAME[i], cx, y + 25, 16, on ? c : 0x8E98BC, Align::Center);
        hit(i * w, y - 4, w, DOCK + 4, [i] { open(static_cast<Screen>(i)); });
    }
}

// ---- Radio ----
bool picking = false;  // a station or song from the list
bool choosing = false;  // which tiles to hide, on all pages that have them

bool pinned(const std::string& what) { return std::find(m.pins.begin(), m.pins.end(), core::markOf(what)) != m.pins.end(); }
void pin(uint32_t mark)  // or not any more
{
    const auto p = std::find(m.pins.begin(), m.pins.end(), mark);
    if (p != m.pins.end()) m.pins.erase(p);
    else if (m.pins.size() < 60) m.pins.push_back(mark);
    storage::saveSettings();
}

std::vector<int> ordered(const std::vector<Track>& all)  // favorites first
{
    std::vector<int> o(all.size());
    for (size_t i = 0; i < o.size(); ++i) o[i] = i;
    std::stable_partition(o.begin(), o.end(), [&](int i) { return pinned(all[i].url); });
    return o;
}
int placeOf(const std::vector<int>& o, int track) { return std::find(o.begin(), o.end(), track) - o.begin(); }

void star(int cx, int cy, bool on)
{
    gfx::stamp(games::painted(900 + on, on ? YELLOW : DIM, 31, 31, [on](games::Ink& k, float x, float y) {
        // Fold the five points onto one, then measure to its straight side
        const float r = hypotf(x, y), fifth = 6.2831853f / 5;
        float a = fmodf(atan2f(x, -y) + fifth * 5.5f, fifth) - fifth / 2;
        const float px = r * sinf(fabsf(a)), py = r * cosf(a);
        constexpr float R = 11, IN = 5;  // its points, and the corners between them
        const float ex = IN * sinf(fifth / 2), ey = IN * cosf(fifth / 2) - R, n = hypotf(ex, ey);
        const float d = (px * -ey + (py - R) * ex) / n;
        if (on) k.lay(YELLOW, .45f * games::halo(d, 4)), k.lay(YELLOW, games::fill(d));
        else k.lay(DIM, games::line(d + 1, 1.6f));
    }), cx, cy);
}

void stations()
{
    page();
    bar(m.fromSd ? "SONGS" : "STATIONS", CYAN);
    const auto& all = m.fromSd ? m.songs : m.stations;
    const int w = width(), end = height() - 62;
    const std::vector<int> o = ordered(all);
    list(42, end - 8, o.size(), 56, [&](int at, int y) {
        const int i = o[at];
        const Track& k = all[i];
        const bool on = i == m.track;
        box(20, y, w - 94, 50, PANEL);
        box(20, y, 4, 50, on ? YELLOW : mix(PANEL, CYAN, .35f));
        text(k.title.c_str(), 34, y + 5, 18, on ? YELLOW : TEXT, Align::Left, w - 122);
        text(k.sub.c_str(), 34, y + 27, 16, DIM, Align::Left, w - 122);
        box(w - 68, y, 48, 50, PANEL);
        star(w - 44, y + 25, pinned(k.url));
        hit(w - 68, y, 48, 50, [mark = core::markOf(k.url)] { pin(mark); });
        hit(20, y, w - 94, 50, [i] { m.track = i; picking = false; area = {}; ++epoch; audio::playTrack(); storage::saveSettings(); });
    });
    button(24, end, w - 48, 50, "Close", 0x8E98BC, [] { picking = false; area = {}; ++epoch; });
}

void radio()
{
    if (picking) { stations(); return; }
    page();
    bar("RADIO", CYAN);
    const int w = width(), mid = tall() ? 230 : 174, by = tall() ? 296 : 214, play = tall() ? 128 : 150;
    const auto& list = m.fromSd ? m.songs : m.stations;
    auto step = [](int d) {
        const auto& l = m.fromSd ? m.songs : m.stations;
        if (l.empty()) return;
        const std::vector<int> o = ordered(l);
        m.track = o[(placeOf(o, m.track) + d + l.size()) % l.size()];
        if (m.playing) audio::playTrack();
        storage::saveSettings();
    };
    if (list.empty()) {
        text(m.fromSd ? "No music found" : "No stations", 24, 70, 28, TEXT);
        paragraph(m.fromSd ? (m.sd ? "Copy MP3 files into /music on the SD card." : "No SD card found.") : "Add some on the setup page.", 24, 110, 18, DIM, w - 48);
    } else {
        m.track = std::min<int>(m.track, list.size() - 1);
        const Track& k = list[m.track];
        text(k.title.c_str(), 24, 58, 28, TEXT, Align::Left, w - (tall() ? 134 : 200));
        const int sx = tall() ? 24 : w - 160, sy = tall() ? by + 58 : 50, sh = tall() ? 48 : 44;
        button(sx, sy, 58, sh, "", YELLOW, [mark = core::markOf(k.url)] { pin(mark); });
        star(sx + 29, sy + sh / 2, pinned(k.url));
        button(w - 94, 50, 70, 44, "List", CYAN, [] { picking = true; area = {}; area.pos = std::max(0, placeOf(ordered(m.fromSd ? m.songs : m.stations), m.track) * 56 - 72); ++epoch; });
        const std::string& sub = !m.soundError.empty() ? m.soundError : m.playing && !m.nowPlaying.empty() ? m.nowPlaying : k.sub;
        text(sub.c_str(), 24, 94, 18, m.soundError.empty() ? DIM : CORAL, Align::Left, w - 48);
        // Tuner: one mark per track
        const int n = list.size(), x0 = 40, x1 = w - 40;
        for (int i = 0; i <= 40; ++i) box(24 + i * (w - 48) / 40, mid + 12, 2, i % 5 ? 8 : 14, 0x3A4058);
        static float needle = x0;
        const float to = n > 1 ? x0 + (x1 - x0) * placeOf(ordered(list), m.track) / float(n - 1) : (x0 + x1) / 2;
        needle += (to - needle) * .3f;
        box(needle - 2, mid + 2, 4, 30, YELLOW);
    }
    for (int i = 0; i < (w - 44) / 10; ++i) {
        const float v = m.playing ? 3 + m.level * 52 * fabsf(sinf(t * 5 + i * .7f) * sinf(i * .31f + t * 2)) : 3;
        box(24 + i * 9.9f, mid - v, 6, v, i % 11 == 5 ? MAGENTA : CYAN);
    }
    button(24, by, 64, 48, LV_SYMBOL_PREV, TEXT, [=] { step(-1); }, list.size() > 1);
    button(96, by, play, 48, m.playing ? "Stop" : "Play", CYAN, [] { m.playing ? audio::stop() : audio::playTrack(); }, m.playing || !list.empty());
    button(104 + play, by, 64, 48, LV_SYMBOL_NEXT, TEXT, [=] { step(1); }, list.size() > 1);
    button(tall() ? 90 : 326, tall() ? by + 58 : by, tall() ? w - 114 : 130, 48, m.fromSd ? "Radio" : "SD card", MAGENTA, [] { audio::stop(); m.fromSd = !m.fromSd; m.track = 0; m.soundError.clear(); });
    lever(24, height() - 24, w - 48, m.volume, YELLOW, [](int v) { audio::setVolume(v); storage::saveSettings(); });
}

// ---- Clock ----
bool setting = false;  // the time, by hand
tm hand;

void setClock()
{
    page();
    bar("SET CLOCK", YELLOW);
    static const char* NAME[] = {"Hour", "Minute", "Day", "Month", "Year"};
    static const char* MONTH[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    char b[12];
    for (int i = 0; i < 5; ++i) {
        const bool up = tall();  // two rows then: the time, and the date
        const int w = up ? (i < 2 ? 142 : 92) : 86, x = up ? i < 2 ? 14 + i * 150 : 14 + (i - 2) * 100 : 12 + i * 92, y = !up ? 44 : i < 2 ? 42 : 228;
        text(NAME[i], x + w / 2, y, 18, DIM, Align::Center);
        auto turnBy = [i](int d) {
            if (i == 0) hand.tm_hour = (hand.tm_hour + d + 24) % 24;
            if (i == 1) hand.tm_min = (hand.tm_min + d + 60) % 60;
            if (i == 3) hand.tm_mon = (hand.tm_mon + d + 12) % 12;
            if (i == 4) hand.tm_year = std::clamp(hand.tm_year + d, 125, 199);
            const int days = core::daysIn(hand.tm_year + 1900, hand.tm_mon + 1);
            if (i == 2) hand.tm_mday = (hand.tm_mday - 1 + d + days) % days + 1;
            hand.tm_mday = std::min(hand.tm_mday, days);
        };
        button(x, y + 26, w, 46, LV_SYMBOL_UP, CYAN, [=] { turnBy(1); });
        repeats();
        if (i == 3) strcpy(b, MONTH[hand.tm_mon]);
        else snprintf(b, sizeof b, i == 4 ? "%d" : "%02d", i == 0 ? hand.tm_hour : i == 1 ? hand.tm_min : i == 2 ? hand.tm_mday : hand.tm_year + 1900);
        title(b, x + w / 2, y + 88, i < 2 ? 22 : 14, TEXT, Align::Center);
        button(x, y + 118, w, 46, LV_SYMBOL_DOWN, CYAN, [=] { turnBy(-1); });
        repeats();
    }
    const int y = height() - 62, w = (width() - 32) / 2;
    button(12, y, w, 50, "Cancel", 0x8E98BC, [] { setting = false; });
    button(20 + w, y, w, 50, "Set", YELLOW, [] {
        hand.tm_sec = 0;
        hand.tm_isdst = -1;
        const timeval tv{mktime(&hand), 0};
        settimeofday(&tv, nullptr);
        m.timeValid = true;
        setting = false;
    });
}

void setByHand()
{
    const time_t s = time(nullptr);
    localtime_r(&s, &hand);
    if (!m.timeValid) { hand = {}; hand.tm_year = 126; hand.tm_mday = 1; hand.tm_hour = 12; }
    setting = true;
}

void clockScreen()
{
    if (setting) { setClock(); return; }
    page();
    bar("CLOCK", YELLOW);
    const Now n = now();
    char b[40];
    if (m.timer > 0) duration(b, sizeof b, ceil(m.timer));
    else if (n.valid) snprintf(b, sizeof b, "%02d:%02d", n.minutes / 60, n.minutes % 60);
    else snprintf(b, sizeof b, "--:--");
    const int size = titleWidth(b, 44) > (tall() ? 212 : 300) ? 22 : 44;  // beside the keys
    glitch(b, 24, 66 + (44 - size) / 2, size, m.timer > 0 ? YELLOW : TEXT);
    const int w = width(), third = tall() ? 146 : 142;
    if (m.timer > 0) button(tall() ? 236 : 330, 66, tall() ? 72 : 126, 52, tall() ? "Stop" : "Cancel", MAGENTA, [] { m.timer = 0; });
    else {  // no internet needed: any phone knows the time, and so do you
        const int bx = tall() ? 240 : 250, bw = tall() ? 72 : 100;
        button(bx, tall() ? 38 : 62, bw, 48, tall() ? "Set" : "Set time", TEXT, [] { setByHand(); });
        button(tall() ? bx : bx + bw + 6, tall() ? 92 : 62, bw, 48, "Phone", CYAN, [] { open(Screen::Settings); net::startSetup(); });
    }
    const char* names[] = {"5 min", "15 min", "25 min", "Other"};
    const int minutes[] = {5, 15, 25};
    for (int i = 0; i < 4; ++i) {
        const int x = tall() ? 24 + i % 2 * 140 : 24 + i * 110, y = third + (tall() ? i / 2 * 56 : 0);
        button(x, y, tall() ? 132 : 102, 48, names[i], YELLOW, [=] { if (i == 3) tools::openTimer(); else m.startTimer(minutes[i] * 60); });
    }

    const int ay = tall() ? 276 : 214;
    text("Alarm", 24, ay, 18, DIM);
    if (m.alarmOn && n.valid) {
        const int left = core::Alarm::minutesUntil(m.alarmMin, n.minutes);
        snprintf(b, sizeof b, "in %d h %02d min", left / 60, left % 60);
        text(b, w - 24, ay, 18, DIM, Align::Right);
    }
    auto shift = [](int d) { m.alarmMin = (m.alarmMin + d + 1440) % 1440; storage::saveSettings(); };
    for (int i = 0; i < 2; ++i) {  // hours, minutes
        const int x = tall() ? 24 : 24 + i * 184, y = ay + 30 + (tall() ? i * 60 : 0), step = i ? 5 : 60, gap = tall() ? 134 : 126;
        button(x, y, 48, 52, LV_SYMBOL_MINUS, TEXT, [=] { shift(-step); });
        repeats();
        snprintf(b, sizeof b, "%02d", i ? m.alarmMin % 60 : m.alarmMin / 60);
        title(b, x + (gap + 48) / 2, y + 15, 22, m.alarmOn ? TEXT : DIM, Align::Center);
        button(x + gap, y, 48, 52, LV_SYMBOL_PLUS, TEXT, [=] { shift(step); });
        repeats();
    }
    button(tall() ? 220 : 392, ay + 30, tall() ? 76 : 64, tall() ? 112 : 52, m.alarmOn ? "On" : "Off", m.alarmOn ? YELLOW : DIM, [] { m.alarmOn = !m.alarmOn; storage::saveSettings(); });
}

// ---- Weather ----
void weather()
{
    backdrop();
    bar("WEATHER", 0xFFFFFF);
    uint32_t a, b;
    city::skyColors(skyHour(), static_cast<city::Weather>(skyNow()), a, b);
    const int sw = width(), sh = height();
    shade(0, 32, sw, sh - 32, a, b);
    const Weather& w = m.weather;
    if (!w.valid) {
        const bool ask = !m.wifi || m.city.empty() || !m.weatherError.empty();
        text(!m.wifi ? m.timeValid ? "Weather needs internet once a week" : "Set the clock first" : m.city.empty() ? "Where are you?" : m.weatherError.empty() ? "Fetching the weather..." : m.weatherError.c_str(), 24, 90, tall() ? 24 : 28, TEXT, Align::Left, sw - 48);
        if (ask) button(24, 150, 250, 52, m.wifi ? "Choose a city" : "Set up Wi-Fi", YELLOW, [] { open(Screen::Settings); net::startSetup(); });
        return;
    }
    char s[64];
    snprintf(s, sizeof s, "%d", deg(w.temp));
    title("DATA: OPEN-METEO.COM", sw - 12, 40, 10, mix(a, 0xFFFFFF, .5f), Align::Right);  // its licence asks for this credit
    glitch(s, 24, 64, 44, 0xFFFFFF);
    text("\xC2\xB0", 30 + titleWidth(s, 44), 56, 28, 0xFFFFFF);
    const int tx = tall() ? 24 : 216, ty = tall() ? 126 : 60, tw = sw - tx - 12;
    text(model::describe(w.code), tx, ty, 24, 0xFFFFFF, Align::Left, tw);
    snprintf(s, sizeof s, "High %d\xC2\xB0   Low %d\xC2\xB0   Wind %d %s", deg(w.high), deg(w.low), (int)lroundf(m.metric ? w.wind : w.wind * .621f), m.metric ? "km/h" : "mph");
    text(s, tx, ty + 32, 16, 0xFFFFFF, Align::Left, tw);
    snprintf(s, sizeof s, "Sun %02d:%02d to %02d:%02d", w.sunrise / 60, w.sunrise % 60, w.sunset / 60, w.sunset % 60);
    text(s, tx, ty + 54, 16, 0xFFFFFF);
    std::string from = m.city;
    if (time(nullptr) - w.at > 2 * 3600) {  // no internet since then
        tm p;
        localtime_r(&w.at, &p);
        strftime(s, sizeof s, ", as of %a %H:%M", &p);
        from += s;
    }
    text(from.c_str(), tx, ty + 76, 16, 0xFFFFFF, Align::Left, tw);
    const auto [mn, mx] = std::minmax_element(w.hourTemp, w.hourTemp + 8);
    for (int i = 0; i < 8; ++i) {
        const int step = tall() ? 37 : 56, bw = step - 8, hgt = 34 + (w.hourTemp[i] - *mn) * (tall() ? 110 : 56) / std::max(1, *mx - *mn), x = 16 + i * step, y = sh - 24 - hgt;
        box(x, y, bw, sh - y, 0x0B0E1E, 210);
        for (int r = y + 8, k = 0; r < sh - 30; r += 14, ++k) {
            box(x + bw / 5, r, 7, 7, (i * 5 + k * 3) % 4 ? 0xFFD98A : 0x2A3052);
            box(x + bw * 3 / 5, r, 7, 7, (i * 3 + k * 5) % 4 ? 0xFFD98A : 0x2A3052);
        }
        snprintf(s, sizeof s, "%d\xC2\xB0", deg(w.hourTemp[i]));
        text(s, x + bw / 2, y - 24, 18, 0xFFFFFF, Align::Center);
        snprintf(s, sizeof s, "%02d", (w.hour0 + i) % 24);
        text(s, x + bw / 2, sh - 20, 16, 0xFFFFFF, Align::Center);
    }
}

// ---- Voice notes ----
void notePlayer()
{
    static float want = -1;  // where the finger drags it to
    static int of = -1;
    const Note& n = m.notes[m.playingNote];
    if (of != m.playingNote) { of = m.playingNote; want = -1; }
    const bool up = tall();
    const int w = width(), total = std::max(1, n.seconds);
    if (want >= 0 && !held) { audio::seekNote(want); want = -1; }
    const float at = std::clamp(want >= 0 ? want : audio::noteAt(), 0.f, static_cast<float>(total));
    char b[24];
    text(n.name.c_str(), w / 2, up ? 52 : 40, 24, TEXT, Align::Center, w - 32);
    const int my = up ? 134 : 96, y1 = up ? 206 : 134, y2 = up ? 262 : 172, y3 = up ? 396 : 248;
    for (int i = 0; i < (w - 48) / 10; ++i) {
        const float v = m.noteHeld ? 3 : 4 + m.level * (up ? 90 : 50) * fabsf(sinf(t * 7 + i * .8f));
        box(24 + i * 10, my - v / 2, 6, v, i * 10 < (w - 48) * at / total ? CORAL : mix(DARK, CORAL, .45f));
    }
    box(24, y1, w - 48, 8, 0x1B2138);
    box(24, y1, (w - 48) * at / total, 8, CORAL);
    box(std::clamp<int>(24 + (w - 48) * at / total - 5, 24, w - 34), y1 - 8, 10, 24, TEXT);
    duration(b, sizeof b, at);
    text(b, 24, y1 + 16, 18, TEXT);
    duration(b, sizeof b, n.seconds);
    text(b, w - 24, y1 + 16, 18, DIM, Align::Right);
    hits.push_back({10, y1 - 22, w - 20, 44, nullptr, [=](int x) { want = std::clamp((x - 24.f) / (w - 48), 0.f, 1.f) * total; }});
    const int third = (w - 40) / 3, by = up ? y2 : y2 + 4, bh = up ? 54 : 48;
    button(12, by, up ? third : 100, bh, "-10 s", CYAN, [at] { audio::seekNote(at - 10); });
    button(up ? 20 + third : 120, by, up ? third : 134, bh, m.noteHeld ? "Play" : "Pause", CORAL, [] { audio::holdNote(!m.noteHeld); });
    button(up ? 28 + 2 * third : 262, by, up ? third : 100, bh, "+10 s", CYAN, [at] { audio::seekNote(at + 10); }, at + 10 < total);
    button(up ? 12 : 370, up ? by + 62 : by, up ? w - 24 : 98, bh, "Stop", TEXT, [] { audio::stop(); });
    slider(24, y3, w - 48, "Volume", m.volume, YELLOW, [](int v) { audio::setVolume(v); storage::saveSettings(); });
}

void notes()
{
    page();
    bar("VOICE NOTES", CORAL);
    if (!m.sd) {
        text("Voice notes need an SD card", 24, 90, 24, TEXT, Align::Left, width() - 48);
        paragraph("Turn the device off, put a card in, then turn it on.", 24, 126, 16, DIM, width() - 48);
        return;
    }
    if (m.playingNote >= 0 && m.playingNote < static_cast<int>(m.notes.size())) { notePlayer(); return; }
    char b[24];
    const int w = width(), end = height() - 62;
    if (m.notes.empty() && !m.recording) text("Nothing recorded yet", 24, 90, 24, DIM);
    if (m.recording) {
        duration(b, sizeof b, (millis() - m.recStart) / 1000);
        glitch(b, w / 2, 90, 44, RED, Align::Center);
        for (int i = 0; i < (w - 48) / 9.4f; ++i) {
            const float v = 4 + m.level * 60 * fabsf(sinf(t * 7 + i * .8f));
            box(24 + i * 9.4f, 212 - v / 2, 5, v, RED);
        }
    } else
        list(42, end - 8, m.notes.size(), 48, [&](int i, int y) {
            const Note& n = m.notes[i];
            glass(20, y, w - 94, 42, CORAL);
            text(LV_SYMBOL_PLAY, 32, y + 10, 20, CORAL);
            text(n.name.c_str(), 64, y + 11, 18, TEXT, Align::Left, w - 220);
            duration(b, sizeof b, n.seconds);
            text(b, w - 84, y + 11, 18, DIM, Align::Right);
            hit(20, y, w - 94, 42, [=] { confirmDelete = -1; audio::playNote(i); });
            const bool sure = confirmDelete == i;
            glass(w - 68, y, 48, 42);
            if (sure) cutBox(w - 68, y, 48, 42, RED);
            text(sure ? LV_SYMBOL_OK : LV_SYMBOL_TRASH, w - 44, y + 10, 20, sure ? DARK : DIM, Align::Center);
            hit(w - 68, y, 48, 42, [=] { if (sure) { confirmDelete = -1; audio::deleteNote(i); } else confirmDelete = i; });
        });
    button(24, end, w - 48, 50, m.recording ? "Stop and save" : "Record", CORAL, [] { area.pos = 0; confirmDelete = -1; m.recording ? audio::stopRecording() : audio::startRecording(); });
}

// ---- Lights ----
void lights()
{
    page();
    bar("LIGHTS", YELLOW);
    if (millis() - m.lightsSeen > 1000) m.lightsMoved = true;  // just opened. While it is open nothing jumps away from a finger
    m.lightsSeen = millis() | 1;
    if (m.lightsMoved) { core::arrange(m.lights, m.lightSort, [](const core::Light& k) { return pinned(k.id); }); m.lightsMoved = false; }
    const int w = width(), end = height() - 62;
    if (m.lights.empty()) {
        const bool ask = !m.home || !m.wifi || !m.homeError.empty();
        text(!m.home ? "Your lights, from here" : !m.wifi ? "No Wi-Fi" : !m.homeError.empty() ? "Not connected" : m.lightsRead ? "No lights found" : "Looking for lights...", 24, 64, tall() ? 24 : 28, TEXT, Align::Left, w - 48);
        paragraph(!m.home ? "Works with your own Home Assistant. Open Phone setup and fill in its address and an access token." : !m.wifi ? "The lights are reached over your home network." : m.homeError.c_str(), 24, 108, 18, DIM, w - 48);
        if (ask) button(24, end, w - 48, 50, "Phone setup", CYAN, [] { open(Screen::Settings); net::startSetup(); });
        return;
    }
    const int count = m.lights.size();
    constexpr int LEFT = 48;  // room for the star
    int cols = tall() ? 1 : 2, cw = 0, lines = 1;
    for (;; cols = 1) {  // every name is shown in full: over two lines, or with the whole width for itself
        cw = (w - 40 - (cols - 1) * 8) / cols;
        lines = 1;
        for (const core::Light& k : m.lights) lines = std::max(lines, linesOf(k.name.c_str(), 18, cw - LEFT - 62));
        if (cols == 1 || lines < 3) break;
    }
    const int h = 32 + lines * 22;
    int lit = 0;
    for (const core::Light& k : m.lights) lit += k.want >= 0 ? k.want : k.on;
    list(42, end - 8, (count + cols - 1) / cols, h + 6, [&](int row, int y) {
        for (int i = row * cols; i < std::min(count, (row + 1) * cols); ++i) {
            const core::Light& k = m.lights[i];
            const bool waits = k.want >= 0, on = waits ? k.want : k.on;
            const int x = 20 + i % cols * (cw + 8);
            const uint32_t c = !k.there ? 0x3A4058 : on ? YELLOW : 0x5A648C;
            box(x, y, cw, h, on ? mix(PANEL, YELLOW, .16f) : PANEL);
            box(x, y, 4, h, c);
            const int below = paragraph(k.name.c_str(), x + LEFT, y + 7 + (lines - linesOf(k.name.c_str(), 18, cw - LEFT - 62)) * 11, 18, k.there ? TEXT : DIM, cw - LEFT - 62);
            text(!k.there ? "Not reachable" : waits ? on ? "Turning on" : "Turning off" : on ? "On" : "Off", x + LEFT, below, 16, on ? YELLOW : DIM, Align::Left, cw - LEFT - 62);
            star(x + 25, y + h / 2, pinned(k.id));
            // A small switch: its knob stands on the side of what it is
            const int sx = x + cw - 54, sy = y + h / 2 - 10;
            box(sx, sy, 42, 20, mix(DARK, c, .45f));
            box(sx + 1, sy + 1, 40, 18, DARK);
            box(sx + (on ? 22 : 3), sy + 3, 17, 14, c, waits ? 120 + 100 * fabsf(sinf(t * 6)) : 255);
            hit(x, y, LEFT, h, [mark = core::markOf(k.id)] { pin(mark); m.lightsMoved = true; });
            if (k.there) hit(x + LEFT, y, cw - LEFT, h, [id = k.id, on] { for (core::Light& k : m.lights) if (k.id == id) k.want = !on; });  // the list may have changed since
        }
    });
    if (!m.homeError.empty()) { paragraph(m.homeError.c_str(), 24, end + 2, 16, CORAL, w - 48); return; }
    static const char* SORT[] = {"Sort A-Z", "Sort Z-A", "On first"};
    const int half = (w - 56) / 2;
    button(24, end, half, 50, SORT[static_cast<int>(m.lightSort)], CYAN, [] { m.lightSort = static_cast<core::LightSort>((static_cast<int>(m.lightSort) + 1) % core::LIGHT_SORTS); m.lightsMoved = true; area.pos = 0; storage::saveSettings(); });
    button(32 + half, end, half, 50, lit ? "All off" : "All are off", YELLOW, [] { for (core::Light& k : m.lights) if (k.there && (k.want >= 0 ? k.want : k.on)) k.want = 0; }, lit);
}

// ---- Board ----
void board()
{
    page();
    bar("TO-DO LIST", MAGENTA);
    if (m.board.empty()) {
        text("Nothing to do", 24, 84, 28, TEXT);
        paragraph("Tap Add to write something down, or Phone to type on your phone or computer.", 24, 128, 18, DIM, width() - 48);
    }
    const int w = width(), end = height() - 62, third = (w - 56) / 3, step = tall() ? 62 : 48;  // standing up, there is room for two lines
    list(42, end - 8, m.board.size(), step, [=](int i, int y) {
        const int h = step - 6;
        const Todo& d = m.board[i];
        const int mid = y + h / 2;
        box(20, y, w - 94, h, PANEL);
        box(32, mid - 11, 22, 22, d.done ? MAGENTA : DIM);
        if (!d.done) box(35, mid - 8, 16, 16, PANEL);
        else text(LV_SYMBOL_OK, 43, mid - 9, 16, DARK, Align::Center);
        const int room = w - 150;
        size_t cut = d.text.size();  // where the first line ends
        if (tall()) while (cut != std::string::npos && cut && textWidth(d.text.substr(0, cut).c_str(), 18) > room) cut = d.text.rfind(' ', cut - 1);
        const bool two = cut && cut < d.text.size();
        text(two ? d.text.substr(0, cut).c_str() : d.text.c_str(), 68, mid - (two ? 21 : 10), 18, d.done ? DIM : TEXT, Align::Left, room);
        if (two) text(d.text.c_str() + cut + 1, 68, mid + 1, 18, d.done ? DIM : TEXT, Align::Left, room);
        box(w - 68, y, 48, h, PANEL);
        text(LV_SYMBOL_EDIT, w - 44, mid - 10, 20, DIM, Align::Center);
        // The phone page can replace the list while this is open
        hit(w - 68, y, 48, h, [=] {
            type("CHANGE", MAGENTA, m.board[i].text, 80, [i](const std::string& s) { if (i < static_cast<int>(m.board.size())) m.board[i].text = s; storage::saveSettings(); },
                 [i] { if (i < static_cast<int>(m.board.size())) m.board.erase(m.board.begin() + i); storage::saveSettings(); });
        });
        hit(20, y, w - 94, h, [=] { m.board[i].done = !m.board[i].done; if (m.board[i].done) audio::tone(audio::Tone::Chime); storage::saveSettings(); });
    });
    const bool done = std::any_of(m.board.begin(), m.board.end(), [](const Todo& d) { return d.done; });
    button(20, end, third, 50, tall() ? "Clear" : "Clear done", TEXT, [] { m.board.erase(std::remove_if(m.board.begin(), m.board.end(), [](const Todo& d) { return d.done; }), m.board.end()); storage::saveSettings(); }, done);
    button(28 + third, end, third, 50, "Phone", CYAN, [] { open(Screen::Settings); net::startSetup(); });
    button(36 + 2 * third, end, third, 50, "Add", MAGENTA, [] {
        type("NEW TO-DO", MAGENTA, "", 80, [](const std::string& s) { m.board.push_back({s, false}); area.pos = 1e6f; storage::saveSettings(); });  // and shows the end of the list
    }, m.board.size() < 40);
}

// ---- Settings ----
}  // namespace
void qr(const char* s, int cx, int cy, int size)
{
    static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(6)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(6)];
    static std::string made;  // working it out takes longer than a frame
    if (made != s) {
        made.clear();
        if (!qrcodegen_encodeText(s, tmp, code, qrcodegen_Ecc_MEDIUM, 1, 6, qrcodegen_Mask_AUTO, true)) return;
        made = s;
    }
    const int n = qrcodegen_getSize(code), k = size / (n + 4), w = (n + 4) * k;
    box(cx - w / 2, cy - w / 2, w, w, 0xFFFFFF);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            if (qrcodegen_getModule(code, x, y)) box(cx - w / 2 + (x + 2) * k, cy - w / 2 + (y + 2) * k, k, k, 0);
}
namespace {

// A line you can tap anywhere, with a switch at its end
void lightSwitch(int x, int y, int w, const char* label, bool on, uint32_t color, std::function<void()> f, const char* lacks = nullptr)
{
    text(label, x, lacks ? y - 5 : y, 18, on ? color : TEXT);
    if (lacks) text(lacks, x, y + 12, 16, CORAL);  // why it does nothing yet
    const int sx = x + w - 42;
    box(sx, y, 42, 20, mix(DARK, color, on ? .9f : .45f));
    box(sx + 1, y + 1, 40, 18, on ? mix(DARK, color, .35f) : DARK);
    box(on ? sx + 23 : sx + 3, y + 3, 16, 14, on ? 0xFFFFFF : 0x5A6A9A);
    hit(x - 8, y - 9, w + 16, 38, std::move(f));
}

void settings()
{
    const int w = width();
    if (m.setup) {
        page();
        bar("SETTINGS", 0xE9EDF6);
        char b[128];
        const int qx = tall() ? 160 : 116, qy = tall() ? 146 : 172, tx = tall() ? 40 : 226, ty = tall() ? 262 : 62;
        if (m.wifi) {
            snprintf(b, sizeof b, "http://%s", m.ip.c_str());
            qr(b, qx, qy, 196);
            text("Scan, or open this", tx, ty, 20, TEXT);
            text(b, tx, ty + 28, 20, YELLOW, Align::Left, 240);
            text("then type this code", tx, ty + 64, 20, TEXT);
            title(m.setupPass.c_str(), tx, ty + 98, 22, YELLOW);
        } else {
            snprintf(b, sizeof b, "WIFI:T:WPA;S:Sidedeck;P:%s;;", m.setupPass.c_str());
            qr(b, qx, qy, 196);
            text(m.timeValid ? "1. Scan to join me" : "1. Scan: sets the clock", tx, ty, 20, TEXT);
            text("Wi-Fi: Sidedeck", tx, ty + 32, 18, DIM);
            snprintf(b, sizeof b, "Password: %s", m.setupPass.c_str());
            text(b, tx, ty + 56, 18, YELLOW);
            text("2. A page opens. If not,", tx, ty + 94, 18, TEXT);
            text("go to 192.168.4.1", tx, ty + 118, 18, TEXT);
        }
        button(tx, tall() ? 414 : 238, tall() ? 240 : 230, 50, "Done", TEXT, [] { net::stopSetup(); });
        return;
    }
    // Two panels with levers and a switch, the Wi-Fi with what lives here beside it, and the keys
    const bool up = tall();
    const int pw = up ? w - 20 : 225, ph = up ? 158 : 178, bx = up ? 10 : 245, by = up ? 202 : 38, sy = up ? 366 : 222, sh = up ? 54 : 46, first = up ? 25 : 30, gap = up ? 50 : 55, row = first + 2 * gap;
    const int cx = up ? 207 : 340;
    page(0x5E8, [=] {
        panel(10, 38, pw, ph, "SCREEN AND LIGHT", YELLOW);
        panel(bx, by, pw, ph, "SOUND", CYAN);
        glass(10, sy, w - 20, sh, 0x7A6CFF);
        const int floor = sy + sh - 7, wide = up ? 17 : 32;
        for (int j = -3; j <= 3; ++j) { const int half = wide * sqrtf(1 - j * j / 12.f); box(cx - half, floor + j, half * 2, 1, abs(j) > 1 ? YELLOW : 0x2A2450, 210); }
    });
    bar("SETTINGS", 0xE9EDF6);
    slider(24, 38 + first, pw - 28, "Brightness", m.brightness, YELLOW, [](int v) { m.brightness = std::max(5, v); power::setBrightness(m.brightness); storage::saveSettings(); });
    slider(24, 38 + first + gap, pw - 28, "Light on the back", m.glow, MAGENTA, [](int v) { m.glow = v < 4 ? 0 : v; storage::saveSettings(); });
    lightSwitch(24, 38 + row, pw - 28, "Dim after sunset", m.nightDim, YELLOW, [] { m.nightDim = !m.nightDim; storage::saveSettings(); }, placed() ? nullptr : m.city.empty() ? "Needs your city" : "Needs Wi-Fi once");
    slider(bx + 14, by + first, pw - 28, "Music and notes", m.volume, CYAN, [](int v) { audio::setVolume(v); storage::saveSettings(); });
    slider(bx + 14, by + first + gap, pw - 28, "Taps and alerts", m.effects, 0x39FF88, [](int v) {
        static float heard = 0;
        if (v == m.effects) return;
        audio::setEffects(v < 4 ? 0 : v);
        storage::saveSettings();
        if (t - heard > .3f) { heard = t; audio::tone(audio::Tone::Jump); }  // so you hear what you set
    });
    lightSwitch(bx + 14, by + row, pw - 28, "Voice", m.voice, 0x39FF88, [] { m.voice = !m.voice; audio::say(core::Line::VoiceOn); storage::saveSettings(); });
    const uint32_t wave = m.wifi ? 0x39FF88 : m.wifiName.empty() ? 0x5A6A9A : YELLOW;
    const int lit = m.wifi ? 4 : m.wifiName.empty() ? 0 : static_cast<int>(t * 4) % 5;  // it is looking
    for (int i = 0; i < 4; ++i) box(24 + i * 7, sy + sh / 2 + 12 - 7 * (i + 1), 5, 7 * (i + 1), i < lit ? wave : 0x2C3558);
    const int tx = up ? 58 : 66, tw = cx - tx - (up ? 18 : 36);
    text(m.wifi ? "Wi-Fi connected" : m.wifiName.empty() ? "Wi-Fi not set up" : "Looking for Wi-Fi", tx, sy + sh / 2 - 20, up ? 16 : 18, TEXT, Align::Left, tw);
    text(m.wifiName.empty() ? "Tap Phone to begin" : m.wifiName.c_str(), tx, sy + sh / 2 + 1, 16, DIM, Align::Left, tw);
    button(w - (up ? 96 : 106), sy + 5, up ? 80 : 90, sh - 10, "Phone", CYAN, [] { net::startSetup(); });
    const int ky = up ? 426 : 274, kh = up ? 48 : 41, kw = (w - 36) / 3;
    button(10, ky, kw, kh, m.buddy ? "Courier" : "Crab", YELLOW, [] { m.buddy = !m.buddy; storage::saveSettings(); cheer(); });
    button(18 + kw, ky, kw, kh, "Hide", 0xB58CFF, [] { choosing = true; open(Screen::Apps); });
    button(26 + 2 * kw, ky, kw, kh, "Turn off", MAGENTA, [] { power::requestOff(); });
    static city::Buddy buddy;
    buddy.step(frameTime, t < cheerUntil ? city::Buddy::Act::Cheer : city::Buddy::Act::Idle);
    buddy.draw(target(), way(), cx, sy + sh - 7, up ? 38 : 36, art::sprites());
}

}  // namespace

void resetTastes()
{
    static_cast<Tastes&>(m) = {};
    audio::setVolume(m.volume);
    audio::setEffects(m.effects);
    power::setBrightness(m.brightness);
    ++epoch;
    storage::saveSettings();
}

void hit(int x, int y, int w, int h, std::function<void()> f)
{
    if (area.drawing) { const int end = std::min(y + h, area.bottom); y = std::max(y, area.top); h = end - y; }  // only what is in sight
    hits.push_back({x, y, w, h, std::move(f), nullptr});
}

float scrolled() { return area.pos; }
int scroll(int top, int bottom, int height)
{
    area.on = area.drawing = true;
    area.top = top;
    area.bottom = bottom;
    area.max = std::max(0, height - (bottom - top));
    if (!area.moving) { area.pos += area.speed * frameTime; area.speed *= std::max(0.f, 1 - 4 * frameTime); }  // glides on
    if (area.pos < 0 || area.pos > area.max) { area.pos = std::clamp(area.pos, 0.f, area.max); area.speed = 0; }
    only(top, bottom);
    return top - lroundf(area.pos);
}

void scrollEnd()
{
    only();
    area.drawing = false;
    if (area.max <= 0) return;
    const int room = area.bottom - area.top, size = room * room / (room + area.max);
    const int x = width() - 6;
    box(x, area.top, 3, room, 0x1B2138);
    box(x, area.top + (room - size) * area.pos / area.max, 3, size, CYAN);
}

void list(int top, int bottom, int count, int step, const std::function<void(int, int)>& row)
{
    const int y = scroll(top, bottom, count * step);
    for (int i = 0; i < count; ++i) if (y + (i + 1) * step > top && y + i * step < bottom) row(i, y + i * step);
    scrollEnd();
}

void button(int x, int y, int w, int h, const char* label, uint32_t color, std::function<void()> f_, bool enabled)
{
    const float in = enabled ? depthOf(hits.size()) : 0;
    std::string s = label;
    if (!writing.on) for (char& c : s) if (c >= 'a' && c <= 'z') c -= 32;
    const bool letter = writing.on && s.size() == 1, tiny = w <= 50 && !letter;
    if (facesOn && !area.drawing && faceCount < FACES) {
        Face& f = faces[faceCount++];
        const Face now{x, y, w, h, color, enabled, {}};
        const bool old = f.is(now) && !strncmp(f.label, label, sizeof f.label - 1);
        if (!old) { f = now; strlcpy(f.label, label, sizeof f.label); faceAge = 0; }
        if (facesLaid) {
            if (old && in == 0) { if (enabled) hit(x, y, w, h, std::move(f_)); return; }  // already in the background
            gfx::clear(x, y, w, h);
        }
    }
    plate(x, y, w, h, enabled ? color : 0x5A648C, in, enabled);
    text(s.c_str(), x + w / 2, y + h / 2 - (letter ? 14 : tiny ? 9 : 11), letter ? 24 : tiny ? 16 : 20, enabled ? mix(color, 0xFFFFFF, .5f + .5f * in) : 0x7A84A6, Align::Center, letter ? 0 : w - 8);
    if (enabled) hit(x, y, w, h, std::move(f_));
}

void repeats() { if (!hits.empty()) hits.back().again = true; }

void page(uint32_t more, const std::function<void()>& paint)
{
    if (!faces) faces = static_cast<Face*>(heap_caps_calloc(FACES, sizeof(Face), MALLOC_CAP_SPIRAM));
    const int count = faceCount;
    facesOn = faces;
    if (count != facesBefore) faceAge = 0;
    facesBefore = count;
    faceCount = 0;
    facesLaid = faces && (count || paint) && ++faceAge > 3;
    if (!facesLaid) { backdrop(); if (paint) paint(); return; }
    uint32_t key = 5381;
    auto add = [&](uint32_t v) { key = (key ^ v) * 16777619u; };
    add(way());
    add(more);
    for (int i = 0; i < count; ++i) { const Face& f = faces[i]; for (const int v : {f.x, f.y, f.w, f.h, int(f.enabled)}) add(v); add(f.color); for (const char* p = f.label; *p; ++p) add(*p); }
    baked(key, [count, &paint] {
        if (paint) paint();
        const auto sunkWas = sunk;
        sunk.id = -1;
        const size_t n = hits.size();
        facesLaid = false;
        for (int i = 0; i < count; ++i) { const Face f = faces[i]; faceCount = FACES; button(f.x, f.y, f.w, f.h, f.label, f.color, nullptr, f.enabled); }
        faceCount = 0;
        facesLaid = true;
        hits.resize(n);
        sunk = sunkWas;
    });
}

static int statusLeft = 240;  // where the status begins
int barEnd() { return statusLeft; }
void bar(const char* name, uint32_t color)
{
    const bool back = static_cast<int>(screen) >= TABS;
    mood.color = color;
    const int w = width();
    box(0, 0, w, 31, 0x04050C, 130);
    for (int i = 0; i < 16; ++i) box(w * i / 16, 31, w / 16, 1, color, 210 - i * 12);
    box(static_cast<int>(t * 90) % (w * 2), 31, 36, 1, 0xFFFFFF, 150);  // a spark runs along the edge
    for (int j = 0; j < 31; ++j) box(0, j, (back ? 23 : 8) - j / 4, 1, color, back ? 60 : 170);  // a slanted tab
    for (int i = 0; back && i < 8; ++i) box(6 + i, 15 - i, 3, 1, TEXT), box(6 + i, 15 + i, 3, 1, TEXT);
#if SIDEDECK_DEV
    strlcpy(faked.where, name, sizeof faked.where);
#endif
    const int tx = back ? 30 : 15, room = statusLeft - tx - 6;
    const bool small = titleWidth(name, 14) > room;  // or it runs into the turn button
    if (const char* last = strrchr(name, ' '); small && last && titleWidth(name, 10) > room) name = last + 1;
    const int ty = small ? 10 : 8, cap = small ? 10 : 14;
    if (fmodf(t, 5.3f) < .12f) title(name, tx + 2, ty, cap, MAGENTA), title(name, tx - 2, ty, cap, CYAN);  // a glitch now and then
    title(name, tx, ty, cap, mix(color, 0xFFFFFF, .3f));
    if (back) hit(0, 0, tall() ? 180 : 200, 44, [] { if (writing.on) { writing.on = false; ++epoch; } else open(tab); });
}

// Cuts text into lines that fit, and calls use() with each
template <class Use> static void wrap(const char* s, int size, int maxW, Use use)
{
    std::string line;
    for (const char* p = s;;) {
        const size_t n = strcspn(p, " \n");
        const std::string more = line.empty() ? std::string(p, n) : line + " " + std::string(p, n);
        const bool full = !line.empty() && textWidth(more.c_str(), size) > maxW;
        if (full) { use(line.c_str()); line.assign(p, n); }
        else line = more;
        p += n;
        if (!*p || *p == '\n') { use(line.c_str()); line.clear(); }
        if (!*p) return;
        ++p;
    }
}

int paragraph(const char* s, int x, int y, int size, uint32_t color, int maxW, Align a)
{
    wrap(s, size, maxW, [&](const char* line) { text(line, x, y, size, color, a, maxW); y += size + 4; });
    return y;
}

int linesOf(const char* s, int size, int maxW)
{
    int n = 0;
    wrap(s, size, maxW, [&](const char*) { ++n; });
    return n;
}

static bool isHidden(const Tile& k) { return std::find(m.hidden.begin(), m.hidden.end(), core::markOf(k.name)) != m.hidden.end(); }

void tiles(const Tile* every, int count, int top, int cols)
{
    const bool choose = choosing;
    static std::vector<Tile> all;
    all.clear();
    const char* section = nullptr;  // of a hidden tile: the next one takes it over
    for (int i = 0; i < count; ++i) {
        if (every[i].section) section = every[i].section;
        if (!choose && isHidden(every[i])) continue;
        all.push_back(every[i]);
        all.back().section = section;
        section = nullptr;
        if (!choose) continue;
        Tile& k = all.back();
        const bool off = isHidden(k), stays = !strcmp(k.name, "Settings");  // the way back must not get lost
        k.about = stays ? "Always here" : off ? "Hidden" : "Shown";
        if (off) k.color = 0x3A4058;
        k.tap = [mark = core::markOf(k.name), stays] {
            if (stays) return;
            const auto p = std::find(m.hidden.begin(), m.hidden.end(), mark);
            if (p != m.hidden.end()) m.hidden.erase(p);
            else if (m.hidden.size() < 60) m.hidden.push_back(mark);
            storage::saveSettings();
        };
    }
    count = all.size();
    const bool sorted = count && all[0].section;  // under headings
    if (!cols) cols = sorted ? tall() ? 2 : 4 : tall() ? (count > 6 ? 3 : 2) : count > 6 ? 4 : 3;
    constexpr int HEAD = 26;
    struct Spot { int8_t row, col, heads; };  // heads: how many headings lie above
    static Spot spot[32];
    count = std::min<int>(count, std::size(spot));
    int rows = 0, heads = 0;
    for (int i = 0, col = 0; i < count; ++i) {
        if (all[i].section) ++heads;
        if (!i || all[i].section || col == cols) { ++rows; col = 0; }
        spot[i] = {static_cast<int8_t>(rows - 1), static_cast<int8_t>(col++), static_cast<int8_t>(heads)};
    }
    const int full = height() - 48, bottom = choose ? full - 54 : full;  // room for a key
    const int w = (width() - 22 - 8 * (cols - 1)) / cols, h = std::max(w > 120 ? 114 : 106, (full - top - 10) / std::clamp(rows, 1, tall() ? 3 : 2) - 8);
    const int y0 = scroll(top, bottom, rows * (h + 8) + heads * HEAD + 10) + 10;
    auto left = [&](int i) { return 10 + spot[i].col * (w + 8); };
    auto upper = [&](int i) { return y0 + spot[i].row * (h + 8) + spot[i].heads * HEAD; };
    // The pictures stand still, so they are part of the background. On a new page they build up one after the other,
    // like holograms, and a pressed one lights up.
    static uint32_t opened = 0;
    static float since = 0;
    if (opened != epoch) { opened = epoch; since = 0; }
    since += std::min(frameTime, .034f);
    const bool rising = since < .3f + .03f * std::min(count, 12);
    auto picture = [&](int i, float in, float form) {
        const int x = left(i), y = upper(i);
        const bool about = all[i].about && *all[i].about && w > 100 && h >= 112;
        icon(all[i].icon, x + w / 2, y + (h - (about ? 108 : 90)) / 2 + 34, 12 * in, form);
    };
    auto draw = [&](int i, float in, float form) {
        const Tile& k = all[i];
        const int x = left(i), y = upper(i);
        if (y >= bottom + 12 || y + h <= top) return;
        const bool about = k.about && *k.about && w > 100 && h >= 112;
        const int cx = x + w / 2, from = y + (h - (about ? 108 : 90)) / 2;
        plate(x, y, w, h, k.color, in);
        if (choose) {  // a small switch
            const bool on = !isHidden(k);
            box(x + w - 36, y + 7, 28, 14, k.color);
            box(x + w - 35, y + 8, 26, 12, DARK);
            box(x + w - (on ? 21 : 33), y + 10, 10, 8, k.color);
        } else for (int j = 0; j < 3; ++j) box(x + w - 24 + j * 5, y + 5, 3, 2, k.color, 150 - j * 45);
        // The picture floats in the light of a lamp below it
        for (int j = 0; j < 40; ++j) { const int half = 17 + j * 2 / 5; box(cx - half, from + 65 - j, half * 2, 1, k.color, (44 - j) * (1 + in)); }
        box(cx - 17, from + 66, 34, 1, k.color, 170);
        box(cx - 9, from + 66, 18, 1, mix(k.color, 0xFFFFFF, .7f));
        picture(i, in, form);
        text(k.name, cx, from + 69, w > 120 ? 20 : textWidth(k.name, 18) < w - 12 ? 18 : 16, 0xFFFFFF, Align::Center, w - 6);
        if (about) text(k.about, cx, from + 90, 16, 0xA9B3CE, Align::Center, w - 8);
    };
    uint32_t key = 2166136261u;  // of all that can be seen
    auto add = [&](uint32_t v) { key = (key ^ v) * 16777619u; };
    for (int i = 0; i < count; ++i) { for (const char* p : {all[i].name, all[i].about, all[i].section}) for (; p && *p; ++p) add(*p); add(all[i].color); }
    for (int i = 0; i < count; ++i) add(all[i].icon);
    for (const int v : {y0, count, way(), top, cols, static_cast<int>(rising), static_cast<int>(choose)}) add(v);
    baked(key, [&] { for (int i = 0; i < count; ++i) draw(i, 0, rising ? 0 : 1);
        for (int i = 0; i < count; ++i) if (all[i].section) {
            const int y = upper(i) - HEAD + 4, x = 14 + titleWidth(all[i].section, 10);
            title(all[i].section, 12, y, 10, mix(all[i].color, 0xFFFFFF, .35f));
            box(x + 6, y + 5, width() - x - 18, 1, all[i].color, 110);
        }
    });
    for (int i = 0; i < count; ++i) {
        const int x = left(i), y = upper(i);
        const float in = depthOf(hits.size());
        hit(x, y, w, h, all[i].tap);  // also when out of sight, so that a pressed one keeps its number
        const float form = std::clamp((since - .03f * std::min(i, 12)) / .3f, 0.f, 1.f);
        if (in > 0) { gfx::clear(x, y, w, h); draw(i, in, form); }
        else if (rising && y < bottom && y + h > top) picture(i, 0, form);
    }
    scrollEnd();
    if (choose) {
        text("Tap to hide or show", 14, bottom + 17, 18, TEXT);
        button(width() - 130, bottom + 5, 120, 44, "Done", 0x39FF88, [] { open(Screen::Settings); });
    } else if (!count) paragraph("All hidden. The Hide key in Settings brings them back.", 24, top + 40, 20, DIM, width() - 48);
}

float seconds() { return t; }
float frameSeconds() { return frameTime; }

int fingers(Finger (&out)[5])
{
    if (swallow && held) return 0;
#if SIDEDECK_DEV
    if (faked.fingers) { for (int i = 0; i < faked.fingers; ++i) { out[i] = {faked.at[i].x, faked.at[i].y}; toView(out[i].x, out[i].y); } return faked.fingers; }
#endif
    const int n = std::min<int>(5, lvgl_port_touches.count);
    for (int i = 0; i < n; ++i) { out[i] = {lvgl_port_touches.x[i], lvgl_port_touches.y[i]}; toView(out[i].x, out[i].y); }
    if (n) { power::activity(); return n; }
    if (held) out[0] = heldAt;
    return held;
}

namespace {
// A neon speaker with a glitched edge. Its bars show how loud the device's own sounds are set, and
// move only while something is heard. A red cross means off.
void speaker(int cx, int cy)
{
    auto horn = [&](int dx, uint32_t c) {
        box(cx - 14 + dx, cy - 3, 4, 6, c);
        for (int i = 0; i < 3; ++i) box(cx - 9 + i * 2 + dx, cy - 4 - i * 2, 2, 8 + i * 4, c);
    };
    horn(-2, MAGENTA);
    horn(0, m.effects ? CYAN : DIM);
    if (!m.effects) {
        for (int i = 0; i < 5; ++i) box(cx + 2 + i * 2, cy - 5 + i * 2, 2, 2, RED), box(cx + 10 - i * 2, cy - 5 + i * 2, 2, 2, RED);
        return;
    }
    for (int i = 0; i < 4; ++i) {
        const bool lit = m.effects > i * 25;
        const int h = !lit ? 4 : audio::heard() ? 2 * (5 + static_cast<int>(3.9f * sinf(t * 14 + i * 1.9f))) : 6 + i * 4;
        box(cx + 1 + i * 5, cy - h / 2, 3, h, lit ? mix(CYAN, MAGENTA, i / 3.f) : 0x4A5680);
    }
}

// A small fan of waves, the more the better the signal
void waves(int cx, int foot)
{
    const int lit = m.signal > -60 ? 3 : m.signal > -75 ? 2 : 1;
    for (int y = 0; y < 14; ++y)
        for (int x = -9; x <= 9; ++x) {
            if (abs(x) > y + 1) continue;
            const float d = sqrtf(x * x + y * y);
            for (int i = 0; i < 4; ++i)
                if (const float on = 1.6f - fabsf(d - i * 4.2f); on > 0) box(cx + x, foot - y, 1, 1, i <= lit ? mix(CYAN, MAGENTA, i / 4.f) : 0x4A5680, 255 * std::min(1.f, on));
        }
}

void frame3(int x, int y, int w, int h, uint32_t rgb)  // a small box with two corners missing
{
    box(x, y, w - 3, 2, rgb); box(x + 3, y + h - 2, w - 3, 2, rgb); box(x, y, 2, h - 3, rgb); box(x + w - 2, y + 3, 2, h - 3, rgb);
}

// Frame rate, battery and the button that turns the picture, top right on every screen
void status()
{
    char b[16];
    int x = width() - 8;
    if (m.battery >= 0) snprintf(b, sizeof b, "%d%%", m.battery);
    else snprintf(b, sizeof b, m.usb ? "USB" : "--%%");
    const uint32_t c = m.battery < 0 ? DIM : m.battery <= 15 ? RED : m.battery <= 35 ? YELLOW : 0x39FF88;
    auto slash = [](int px, uint32_t rgb) { for (int j = 0; j < 18; ++j) box(px - j / 3, 6 + j, 2, 1, rgb, 200); };
    title(b, x, 8, 14, 0xFFFFFF, Align::Right);
    x -= titleWidth(b, 14) + 44;
    // Five slanted cells. Charging: they fill up again and again
    const float level = std::max(0, m.battery) / 20.f, fill = m.charging && m.battery < 100 ? level + (5 - level) * std::min(1.f, fmodf(t, 1.6f)) : level;
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 15; ++j) {
            const float on = std::clamp(fill - i, 0.f, 1.f);
            const int px = x + 5 + i * 7 - j / 3;
            box(px, 8 + j, 5, 1, on > 0 ? mix(c, 0xFFFFFF, j < 3 ? .5f : 0) : 0x2C3352, on > 0 ? 90 + 165 * on : 255);
        }
    if (m.charging) for (int i = 0; i < 14; ++i) {
        static constexpr uint8_t BOLT[] = {0x0E, 0x0E, 0x1C, 0x1C, 0x38, 0x3F, 0x7E, 0x7E, 0x0C, 0x18, 0x18, 0x30, 0x20, 0x40};
        for (int k = 0; k < 7; ++k) if (BOLT[i] >> (6 - k) & 1) { box(x + 13 + k, 8 + i, 4, 1, DARK); box(x + 14 + k, 8 + i, 2, 1, YELLOW); }
    }
    if (screen != Screen::Game && !m.ringing) hit(x - 6, 0, width() - x + 6, 40, [] { open(Screen::Battery); });
    slash(x - 6, 0x4A5690);
    x -= 16;
    const bool wifi = m.wifi && screen != Screen::Game;
    const bool crowded = tall() && (screen == Screen::Game ? canTurn() : wifi && static_cast<int>(screen) >= TABS);
    if (!crowded) {
        snprintf(b, sizeof b, "%d", static_cast<int>(lroundf(shownFps)));
        if (!tall() && screen != Screen::Game) {  // a game needs the room for its score
            title("FPS", x, 12, 10, 0x6FA8C8, Align::Right);
            x -= titleWidth("FPS", 10) + 5;
        }
        title(b, x, 8, 14, CYAN, Align::Right);
        x -= std::max(titleWidth("60", 14), titleWidth(b, 14)) + 9;
    }
    if (wifi) { waves(x - 9, 22); x -= tall() ? 23 : 28; }
    if (screen == Screen::Game && !m.ringing) {  // pause
        const int kx = x - 29;
        cutBox(kx, 4, 28, 23, mix(DARK, YELLOW, .16f));
        frame(kx, 4, 28, 23, YELLOW);
        for (const int i : {9, 15}) box(kx + i, 9, 4, 13, 0xFFF9B0);
        hit(kx - 12, 0, 50, 46, [] { games::pause(); });
        x = kx - 8;
    }
    statusLeft = x;
    if (!canTurn() || m.ringing) return;
    if (tall()) x -= 7;  // every dot counts here
    else { slash(x, 0x4A5690); x -= 22; }
    statusLeft = x - 14;
    if (static_cast<int>(screen) < TABS && (!tall() || screen == Screen::City)) {  // sound and brightness, one tap away
        speaker(x - 51, 15);
        hit(x - 74, 0, 50, 40, [] { open(Screen::Settings); });
    }
    // A little screen, and the way it would turn
    if (tall()) frame3(x - 5, 6, 11, 18, YELLOW); else frame3(x - 9, 9, 19, 12, YELLOW);
    for (int i = 0; i < 4; ++i) { box(x + 9 + i - 3, 3 + i, 7 - i * 2, 1, MAGENTA); box(x - 13 + i, 26 - i, 7 - i * 2, 1, MAGENTA); }
    hit(x - 24, 0, 46, 40, [] { m.turn = (m.turn + 1) % 3; ++epoch; storage::saveSettings(); });
}

// ---- Writing ----
// Keys work as soon as they are touched, so that two quick thumbs lose no letters
void keyboard()
{
    static const char* LETTERS[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
    static const char* SIGNS[] = {"1234567890", "-/:()&@#+", ".?!'\"%*"};
    auto& k = writing;
    const bool up = tall();
    const int w = width(), h = height();
    page();
    bar(k.title.c_str(), k.color);
    const int pitch = up ? 31 : 47, gap = up ? 2 : 3, kh = up ? 54 : 50, row = kh + 5, top = h - 4 * row + 1, x0 = (w - 10 * pitch + gap) / 2, right = x0 + 10 * pitch - gap;
    auto put = [](char c) {
        auto& k = writing;
        if (!k.edit.put(c, k.most)) return;
        k.sure = false;
        const size_t n = k.edit.at();
        k.shift = c == ' ' && n > 1 && strchr(".?!", k.edit.text()[n - 2]);  // a new sentence
    };
    for (int r = 0; r < 3; ++r) {
        const char* s = (k.signs ? SIGNS : LETTERS)[r];
        const int n = strlen(s), x = (w - n * pitch + gap) / 2;
        for (int i = 0; i < n; ++i) {
            const char c = !k.signs && k.shift ? s[i] - 32 : s[i], label[] = {c, 0};
            button(x + i * pitch, top + r * row, pitch - gap, kh, label, k.signs ? CYAN : k.color, [=] { put(c); });
        }
    }
    const int side = pitch * 3 / 2 - gap, y3 = top + 2 * row, y4 = top + 3 * row, wide = up ? 60 : 88;
    button(x0, y3, side, kh, LV_SYMBOL_UP, k.shift ? YELLOW : 0x5A6A9A, [] { writing.shift = !writing.shift; }, !k.signs);
    button(right - side, y3, side, kh, LV_SYMBOL_BACKSPACE, TEXT, [] {
        writing.edit.erase();
        writing.sure = false;
        if (writing.edit.text().empty()) writing.shift = true;
    });
    repeats();
    const std::string& all = k.edit.text();
    const bool blank = all.find_first_not_of(' ') == std::string::npos;
    button(x0, y4, wide, kh, k.signs ? "ABC" : "123", CYAN, [] { writing.signs = !writing.signs; });
    button(x0 + wide + gap, y4, pitch - gap, kh, ",", CYAN, [=] { put(','); });
    button(x0 + wide + gap + pitch, y4, right - x0 - 2 * wide - 2 * pitch - gap, kh, up ? "Space" : "Space bar", TEXT, [=] { put(' '); });
    button(right - wide - pitch, y4, pitch - gap, kh, ".", CYAN, [=] { put('.'); });
    button(right - wide, y4, wide, kh, "Save", 0x39FF88, [] {
        const std::string& all = writing.edit.text();
        const size_t a = all.find_first_not_of(' '), b = all.find_last_not_of(' ');
        std::string s = all.substr(a, b - a + 1);
        s.erase(std::unique(s.begin(), s.end(), [](char x, char y) { return x == ' ' && y == ' '; }), s.end());  // where a word was taken out
        const auto done = std::move(writing.done);
        writing.on = false;
        ++epoch;
        done(s);
    }, !blank);
    const int fy = 38, fh = top - fy - 6, side2 = k.erase && !up ? 112 : 56, fw = w - 2 * x0 - side2;
    // Beside the text: everything at once, or back when that went wrong
    button(right - 50, fy, 50, std::min(fh, 50), k.edit.undoes() ? "Undo" : "All", k.edit.undoes() ? YELLOW : CYAN, [] {
        if (writing.edit.undoes()) { writing.edit.undo(); writing.shift = false; } else writing.edit.all();
        writing.sure = false;
    }, k.edit.undoes() || !all.empty());
    if (k.erase) button(up ? right - 50 : right - 106, up ? fy + 56 : fy, 50, std::min(fh, 50), k.sure ? LV_SYMBOL_OK : LV_SYMBOL_TRASH, k.sure ? RED : TEXT, [] {
        if (!writing.sure) { writing.sure = true; return; }
        const auto erase = std::move(writing.erase);
        writing.on = false;
        ++epoch;
        erase();
    });
    cutBox(x0, fy, fw, fh, 0x03050C, 200);
    frame(x0, fy, fw, fh, k.color, 200);
    // Wrapped at the blanks. The lines around the cursor are shown
    const int in = fw - 24, size = textWidth(all.c_str(), 24) < in ? 24 : up ? 20 : 18, lh = size + 4, room = (fh - 8) / lh;
    std::vector<std::string> lines(1);
    for (size_t at = 0; at < all.size();) {
        const size_t end = std::min(all.find(' ', at), all.size() - 1) + 1;
        const std::string word = all.substr(at, end - at);
        if (!lines.back().empty() && textWidth((lines.back() + word).c_str(), size) > in) lines.emplace_back();
        lines.back() += word;
        at = end;
    }
    const int count = lines.size(), most = std::max(0, count - room), shown = std::min(count, room), ty = fy + (up ? 8 : std::max(4, (fh - shown * lh) / 2));
    int mine = 0;  // the cursor's line, and where that begins
    size_t begin = 0;
    auto find = [&] { for (mine = 0, begin = 0; mine + 1 < count && begin + lines[mine].size() <= k.edit.at(); ++mine) begin += lines[mine].size(); };
    find();
    if (k.tapX >= 0) {
        if (k.tapY >= 0) {
            const int in = std::clamp((k.tapY - ty) / lh, 0, shown - 1);
            mine = std::min(k.top + in, count - 1);
            if (!in && k.top) --k.top;  // at the edge there is more to see
            else if (in == room - 1 && k.top < most) ++k.top;
        }
        begin = 0;
        for (int i = 0; i < mine; ++i) begin += lines[i].size();
        const std::string& line = lines[mine];
        int nearest = 9999;
        size_t at = 0;
        for (size_t i = 0; i < line.size() + (mine + 1 == count); ++i) {  // the blank at the end of a line belongs to the next one
            if ((line[i] & 0xC0) == 0x80) continue;  // inside a letter
            const int far = abs(x0 + 11 + textWidth(line.substr(0, i).c_str(), size) - k.tapX);
            if (far < nearest) { nearest = far; at = begin + i; }
        }
        k.edit.place(at, k.twice);
        k.tapX = k.tapY = -1;
        find();
    }
    k.top = std::clamp(std::clamp(k.top, mine - room + 1, mine), 0, most);
    for (int i = k.top; i < k.top + shown; ++i) {
        const std::string& line = lines[i];
        const int y = ty + (i - k.top) * lh;
        size_t start = 0;
        for (int j = 0; j < i; ++j) start += lines[j].size();
        const size_t a = std::max(k.edit.from(), start), b = std::min(k.edit.to(), start + line.size());
        if (a < b) {
            const int x = x0 + 10 + textWidth(line.substr(0, a - start).c_str(), size);
            box(x, y - 1, std::min(x0 + 10 + textWidth(line.substr(0, b - start).c_str(), size), x0 + fw - 4) - x, lh - 1, k.color, 120);
        }
        text(line.c_str(), x0 + 10, y, size, TEXT, Align::Left, in + 8);
    }
    if (!k.edit.selected() && (held || fmodf(t, 1) < .6f)) box(std::min(x0 + 11 + textWidth(all.substr(begin, k.edit.at() - begin).c_str(), size), x0 + fw - 6), ty + (mine - k.top) * lh, 2, size, k.color);
    hit(x0, fy, fw, fh, [] {
        auto& k = writing;
        const uint32_t ms = millis();
        k.twice = !k.twice && ms - k.tapped < 450 && abs(heldAt.x - k.downX) < 30;
        k.tapped = ms;
        k.downX = heldAt.x;
        k.slides = false;
        if (k.twice) k.edit.word();  // where the first tap put the cursor: the lines may have moved since
        else { k.tapX = heldAt.x; k.tapY = heldAt.y; }
    });
    hits.back().drag = [](int x) {  // sliding on moves the cursor, or the end of what is selected. It stays on that line
        auto& k = writing;
        if (!k.slides && abs(x - k.downX) < 10) return;
        if (!k.slides && k.twice && x < k.downX) k.edit.turn();
        k.slides = true;
        if (k.tapX < 0) k.tapX = std::max(x, 0);
    };
}

// ---- Loop ----
void think(float dt, float real)
{
    const Now n = now();
    if (m.timing() && (m.timer -= real) <= 0) { m.timer = -1; m.ringing = true; }
    else if (m.timeValid && alarmRule.due(m.alarmOn, m.alarmMin, n.day, n.minutes)) m.ringing = true;
    for (auto* k : {&m.focus, &m.workout}) {
        using E = core::Intervals::Event;
        const E e = k->step(millis64());
        if (e == E::None || (e == E::Count && k == &m.focus)) continue;
        using core::Line;
        if (e == E::Count) { if (!audio::say(static_cast<Line>(static_cast<int>(Line::One) + 1 - std::clamp<int>(ceilf(k->left(millis64())), 1, 3)))) audio::tone(audio::Tone::Tap); continue; }
        const auto tone = e == E::Work ? audio::Tone::Alert : e == E::Rest ? audio::Tone::Chime : audio::Tone::Win;
        const bool last = k->round() == k->plan().rounds && k->round() > 1;
        // Training goes too fast for a tone and a word
        if (k == &m.focus) { audio::tone(tone); audio::say(e == E::Work ? Line::Focus : e == E::Rest ? Line::Break : Line::FocusDone, 1); }
        else if (audio::say(e == E::Work ? last ? Line::LastRound : Line::Go : e == E::Rest ? Line::Rest : Line::WorkoutDone)) power::spark(tone);
        else audio::tone(tone);
        if (!power::screenOn()) power::wakeScreen();
    }
    static bool was = false;
    static float since = 0;
    if (m.ringing && !was) {
        since = t;
        if (m.recording) audio::stopRecording();
        power::wakeScreen();
        audio::say(m.timer < 0 ? core::Line::TimesUp : core::Line::WakeUp);
        audio::ring(true);
        open(Screen::City);
    }
    if (m.ringing && t - since > 300) { m.hush(); audio::ring(false); }  // nobody is home
    was = m.ringing;
}

void goodbye()
{
    const int W = 280, H = emptied ? 96 : 60;
    const int x = (width() - W) / 2, y = (height() - H) / 2;
    cutBox(x, y, W, H, 0x04050C, 220);
    frame(x, y, W, H, emptied ? RED : CYAN);
    if (emptied) {
        title("BATTERY EMPTY", width() / 2, y + 20, 14, RED, Align::Center);
        text("Charge me, then press BOOT", width() / 2, y + 50, 20, TEXT, Align::Center, W - 16);
    } else text("Press BOOT to wake", width() / 2, y + 18, 24, TEXT, Align::Center, W - 16);
}

void tick(lv_timer_t* timer)
{
    lv_timer_set_period(timer, net::busy() ? 65 : 20);  // half of the time for the connection
#if SIDEDECK_DEV
    ++faked.frames;
#endif
    const uint32_t ms = millis();
    // Frames take one, two or three beats of the panel. Movement follows their average, so it doesn't stutter
    static float steady = .025f, owed = 0;
    const float took = (ms - last) / 1000.f;
    last = ms;
    if (took > .1f) { steady = .025f; owed = 0; }
    steady += (std::min(.1f, took) - steady) * .12f;
    owed += took > .1f ? 0 : took - steady;
    const float dt = std::clamp(took > .1f ? .1f : steady + owed * .1f, .001f, .1f);
    owed -= dt - steady;
    t += dt;
    shownFps = shownFps * .95f + 1 / dt * .05f;
    if (m.scape && m.scapeLeft > 0 && (m.scapeLeft -= dt) <= 0) audio::scape(0);
    think(dt, took);
    city::Buddy::kind = m.buddy ? city::Buddy::Kind::Courier : city::Buddy::Kind::Crab;
    const float hour = skyHour();
    const float day = hour < 12 ? (hour - 5.5f) / 1.5f : (20 - hour) / 1.3f;  // it goes with the daylight, over half an hour
    power::setNight(m.nightDim && now().valid && placed() ? .4f + .6f * std::clamp(day, 0.f, 1.f) : 1);
    scene::refresh(hour, static_cast<city::Weather>(skyNow()));
    if (fadeDir) fade = std::clamp(fade + fadeDir * dt / 1.4f, 0.f, 1.f);
    if (fadeDir < 0 && fade <= 0) dark += dt;
    if (!visible) return;
    hits.clear();
    facesOn = facesLaid = false;
    area.on = false;
    frameTime = dt;
    turn(screen == Screen::Game ? games::way() : m.turn);
    const float want = held ? (heldAt.x - width() / 2) * 12.f / width() : 5.5f * sinf(t * .25f);
    viewer += std::clamp((want - viewer) * std::min(1.f, dt * 3), -3 * dt, 3 * dt);  // never a jump, only a glide
    if (pressed >= 0 && pressEpoch == epoch) { if (sunk.id != pressed || sunk.epoch != epoch) sunk = {pressed, epoch, .3f}; sunk.in += (1 - sunk.in) * std::min(1.f, dt * 28); sunk.speed = 0; }
    else if (sunk.id >= 0) {  // springs back, a little too far, and settles
        for (int i = 0; i < 4; ++i) { sunk.speed -= (420 * sunk.in + 26 * sunk.speed) * dt / 4; sunk.in += sunk.speed * dt / 4; }
        if (fabsf(sunk.in) < .02f && fabsf(sunk.speed) < .5f) sunk.id = -1;
    }
    mood = {};
    if (writing.on) keyboard();
    else switch (screen) {
        case Screen::City: city(); break;
        case Screen::Apps: apps(); break;
        case Screen::Signals: tools::signalMenu(); break;
        case Screen::Radio: radio(); break;
        case Screen::Clock: clockScreen(); break;
        case Screen::Weather: weather(); break;
        case Screen::Notes: notes(); break;
        case Screen::Board: board(); break;
        case Screen::Lights: lights(); break;
        case Screen::Settings: settings(); break;
        case Screen::Battery: stats::battery(); break;
        case Screen::System: stats::system(); break;
        case Screen::Arcade: games::menu(); break;
        case Screen::Tools: tools::menu(); break;
        case Screen::Tool: tools::draw(dt); break;
        case Screen::Game: games::play(std::min(dt, .05f)); break;
    }
    if (static_cast<int>(screen) < TABS && !m.ringing) { if (fade >= 1) tabBar(); }
    if (fade >= 1) status();
    if (fadeDir < 0) goodbye();
    present();
    if (held && pressed >= 0 && pressEpoch == epoch && pressed < static_cast<int>(hits.size()) && hits[pressed].again && ms - heldSince > 450 && ms - repeated > 90) {
        repeated = ms;
        const auto again = hits[pressed].tap;
        again();
    }
}

int find(int x, int y)
{
    for (int i = hits.size() - 1; i >= 0; --i) {
        const Hit& h = hits[i];
        if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) return i;
    }
    return -1;
}

void onTouch(lv_event_t* e)
{
    const lv_event_code_t code = lv_event_get_code(e);
    static lv_point_t p;
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) lv_indev_get_point(lv_indev_get_act(), &p);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) touch(p.x, p.y, true);
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) touch(p.x, p.y, false);
}
}  // namespace

bool create()
{
    lv_obj_t* scr = lv_scr_act();
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    if (!begin(scr)) return false;
    lv_obj_add_flag(canvas(), LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(canvas(), onTouch, LV_EVENT_ALL, nullptr);
    last = millis();
    lv_timer_create(tick, 20, nullptr);
    return true;
}

void open(Screen s)
{
    if (screen == Screen::Tool && s != Screen::Tool) tools::leave();
    if (screen == Screen::Game && s != Screen::Game) games::away();
    if (m.recording && screen == Screen::Notes && s != Screen::Notes) audio::stopRecording();
    static float kept[TABS];  // how far each was scrolled, for when you come back
    if (static_cast<int>(screen) < TABS) kept[static_cast<int>(screen)] = area.pos;
    area = {};
    if (static_cast<int>(s) < TABS) { if (s == tab && s != screen) area.pos = kept[static_cast<int>(s)]; tab = s; }
    screen = s;
#if SIDEDECK_DEV
    strlcpy(faked.where, "CITY", sizeof faked.where);
#endif
    confirmDelete = -1;
    setting = picking = writing.on = false;
    if (s == Screen::City || static_cast<int>(s) >= TABS) choosing = false;
    ++epoch;
}

void type(const char* title, uint32_t color, const std::string& text, size_t most, std::function<void(const std::string&)> done, std::function<void()> erase, bool signs)
{
    writing = {true, text.empty(), signs, false, title, text, color, std::max(most, text.size()), std::move(done), std::move(erase)};
    ++epoch;
}

void show(bool on) { if (!on && screen == Screen::Game) games::away(); if (!on && screen == Screen::Tool && !tools::stays()) open(tab); visible = on; last = millis(); pressed = -1; }
void powerFade(bool on, bool empty) { emptied = empty; if (on) fade = 0; else open(Screen::City); fadeDir = on ? 1 : -1; dark = 0; }
bool fadeDone() { return fadeDir > 0 ? fade >= 1 : dark > (emptied ? 4 : 1.2f); }  // time to read the message
void cheer() { cheerUntil = t + 2.2f; }
float fps() { return shownFps; }
bool gaming() { return visible && screen == Screen::Game; }
Ambience& ambience() { return mood; }
#if SIDEDECK_DEV
Fake& fake() { return faked; }
#endif

void touch(int x, int y, bool down)
{
    if (!power::ready()) return;
    toView(x, y);
    if (down && held && writing.on && !(pressed >= 0 && pressed < static_cast<int>(hits.size()) && hits[pressed].drag) && abs(x - heldAt.x) + abs(y - heldAt.y) > 30) held = false;  // too far for one finger: the next one is down already
    if (down) heldAt = {x, y};
    if (down && !held) {
        held = true;
        heldSince = millis();
        repeated = 0;
        swallow = !power::screenOn();  // the touch that wakes the screen does nothing else
        power::activity();
        audio::touched();
        if (swallow || fade < 1) { pressed = -1; return; }
        pressed = find(x, y);
        pressEpoch = epoch;
        area.grabbed = area.on && y >= area.top && y < area.bottom;
        area.moving = false;
        area.y = startY = y;
        startX = x;
        if (area.grabbed && fabsf(area.speed) > 40) pressed = -1;  // this touch only stops it
        area.speed = 0;
        if (writing.on && pressed >= 0) {
            const auto f = hits[pressed].tap;
            audio::tone(audio::Tone::Tap);
            f();
            return;
        }
    }
    // Sweeping sideways goes to the next tab
    if (const int i = static_cast<int>(screen), dx = x - startX; down && i < TABS && pressEpoch == epoch && fade >= 1 && !swallow && abs(dx) > 50 && abs(dx) > 2 * abs(y - startY)) {
        if (const int to = i + (dx < 0 ? 1 : -1); to >= 0 && to < TABS) open(static_cast<Screen>(to));
        startX = x;
        pressed = -1;
        return;
    }
    if (down && area.grabbed && area.max > 0 && (area.moving || abs(y - area.y) > 10)) {
        const uint32_t ms = millis();
        if (area.moving && ms > area.at) area.speed = area.speed * .5f + (area.y - y) * 500.f / (ms - area.at);
        if (area.moving) area.pos = std::clamp(area.pos + area.y - y, 0.f, area.max);
        area.moving = true;
        area.y = y;
        area.at = ms;
        pressed = -1;
    }
    if (!down) {
        if (area.moving && millis() - area.at > 100) area.speed = 0;  // it was held still before letting go
        area.grabbed = area.moving = false;
    }
    const bool same = pressed >= 0 && pressEpoch == epoch && pressed < static_cast<int>(hits.size());
    if (down) { if (same && hits[pressed].drag) hits[pressed].drag(x); return; }
    held = false;
    if (same && !writing.on && !repeated && !hits[pressed].drag && find(x, y) == pressed) {
        const auto f = hits[pressed].tap;  // copied: the action may rebuild the list
        audio::tone(audio::Tone::Tap);
        pressed = -1;
        f();
    }
    pressed = -1;
}
}  // namespace ui
