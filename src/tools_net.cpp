#include <cron.h>
#include <subnet.h>
#include <timing.h>

#include <algorithm>
#include <cstring>
#include <ctime>
#include <string>

#include "gfx.h"
#include "model.h"
#include "tools_kit.h"
#include "widgets.h"

using namespace gfx;
using core::Cron;

// For people who look after networks and servers: subnets and cron lines
namespace tools {
namespace {
constexpr uint32_t GREEN = 0x39FF88, QUIET = 0x5A6A9A;

// ---- Subnets ----
core::Subnet net{0xC0A8010A, 24};
bool badAddress = false;

// ---- Cron ----
Cron cron;
int part = -1;   // the one being picked
int wrong = -1;  // what was wrong with the line that was typed
bool asCode = false;
const char* const PART[] = {"Minute", "Hour", "Day", "Month", "Weekday"};
const char* const MONTH[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
const char* const WEEKDAY[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

void pickPart()
{
    const bool up = tall();
    const int w = width();
    const auto p = static_cast<Cron::Part>(part);
    static constexpr int STEPS[Cron::PARTS][4] = {{5, 10, 15, 30}, {2, 3, 6, 12}, {}, {2, 3, 6}, {}};
    struct Quick { std::string name; uint64_t values; } quick[5] = {{"*", Cron::all(p)}};
    int n = 1;
    for (const int s : STEPS[p]) if (s) quick[n++] = {"*/" + std::to_string(s), Cron::every(p, s)};
    if (p == Cron::Weekday) { quick[n++] = {"1-5", 0x3E}; quick[n++] = {"0,6", 0x41}; }
    const int kw = (w - 24 + 4) / (n + 1);
    for (int i = 0; i < n; ++i) ui::button(12 + i * kw, 36, kw - 4, 36, quick[i].name.c_str(), cron.values(p) == quick[i].values ? YELLOW : CYAN, [p, v = quick[i].values] { cron.set(p, v); });
    ui::button(12 + n * kw, 36, kw - 4, 36, up ? LV_SYMBOL_OK : "Done", GREEN, [] { part = -1; });
    text((std::string(PART[p]) + ":  " + cron.text(p)).c_str(), 14, 76, 18, YELLOW, Align::Left, w - 28);
    static constexpr int COLS[] = {10, 8, 8, 4, 4}, TALL_COLS[] = {6, 4, 5, 3, 2};
    const int cols = (up ? TALL_COLS : COLS)[p], first = Cron::least(p), count = Cron::most(p) - first + 1, rows = (count + cols - 1) / cols;
    const int cw = (w - 24 + 3) / cols, ch = std::min(64, (height() - 100 - 4) / rows);
    const bool all = cron.values(p) == Cron::all(p);
    for (int i = 0; i < count; ++i) {
        const int v = p == Cron::Weekday ? (i + 1) % 7 : first + i;  // the week starts on Monday
        const std::string name = p == Cron::Month ? MONTH[i] : p == Cron::Weekday ? WEEKDAY[v] : std::to_string(v);
        const uint64_t bit = uint64_t{1} << v;
        ui::button(12 + i % cols * cw, 100 + i / cols * ch, cw - 3, ch - 3, name.c_str(), !all && cron.values(p) & bit ? YELLOW : QUIET, [=] { cron.set(p, all ? bit : cron.values(p) ^ bit); });
    }
}
}  // namespace

void openSubnet() { badAddress = false; }

void drawSubnet()
{
    const Model& m = model::get();
    const bool up = tall();
    const int w = width();
    char a[16], b[40];
    core::addressText(a, net.ip);
    snprintf(b, sizeof b, "%s/%d", a, net.prefix);
    // The address
    const int aw = up ? w - 24 : w - 150;
    cutBox(12, 38, aw, 44, 0x03050C, 190);
    frame(12, 38, aw, 44, badAddress ? RED : CYAN);
    const int size = badAddress ? 20 : textWidth(b, 28) > aw - 24 ? 24 : 28;
    text(badAddress ? "Like 192.168.1.10/24" : b, 24, 58 - size / 2, size, badAddress ? RED : TEXT, Align::Left, aw - 24);
    ui::hit(12, 38, aw, 44, [typed = std::string(b)] {
        badAddress = false;
        ui::type("ADDRESS", CYAN, typed, 18, [](const std::string& s) { badAddress = !core::readSubnet(s.c_str(), net); }, nullptr, true);
    });
    const int by = up ? 88 : 38;
    ui::button(up ? 12 : w - 132, by, up ? w - 24 : 120, up ? 40 : 44, "My Wi-Fi", GREEN, [&m] { badAddress = !core::readSubnet((m.ip + '/' + std::to_string(m.prefix)).c_str(), net); }, m.wifi && !m.ip.empty());
    // Its 32 bits: the network's in one color, those of the devices in the other. A tap puts the border there
    const int y = up ? 138 : 92, each = up ? 9 : 14, x0 = (w - 32 * each - 3 * 2) / 2;
    for (int i = 0; i < 32; ++i) {
        const int x = x0 + i * each + i / 8 * 2;
        const uint32_t c = i < net.prefix ? CYAN : MAGENTA;
        box(x, y, each - 2, 26, mix(DARK, c, net.ip >> (31 - i) & 1 ? 1 : .25f));
        ui::hit(x, y - 4, each, 36, [i] { net.prefix = i + 1; });
    }
    const int ky = y + 36;
    snprintf(b, sizeof b, "/%d", net.prefix);
    ui::button(12, ky, 80, 44, LV_SYMBOL_MINUS, TEXT, [] { if (net.prefix > 0) --net.prefix; }, net.prefix > 0);
    ui::repeats();
    title(b, w / 2, ky + 11, 22, YELLOW, Align::Center);
    ui::button(w - 92, ky, 80, 44, LV_SYMBOL_PLUS, TEXT, [] { if (net.prefix < 32) ++net.prefix; }, net.prefix < 32);
    ui::repeats();
    // What follows from it
    int row = 0;
    const int ry = ky + 56, cw = up ? w - 28 : (w - 48) / 2, step = up ? 30 : 32;
    auto line = [&](const char* name, const char* value, uint32_t c) {
        const int x = up ? 14 : 14 + row % 2 * (cw + 20), at = ry + (up ? row : row / 2) * step;
        text(name, x, at + 2, 18, DIM);
        text(value, x + cw, at, 20, c, Align::Right);
        ++row;
    };
    auto address = [&](const char* name, uint32_t v, uint32_t c) { core::addressText(a, v); line(name, a, c); };
    address("Network", net.network(), CYAN);
    address("Mask", net.mask(), TEXT);
    address("First", net.from(), GREEN);
    address("Wildcard", ~net.mask(), TEXT);
    address("Last", net.to(), GREEN);
    if (net.broadcasts()) address("Broadcast", net.last(), MAGENTA);
    else line("Broadcast", "none", DIM);
    snprintf(b, sizeof b, "%lu", static_cast<unsigned long>(net.hosts()));
    line("Devices", b, YELLOW);
}

void openCron() { part = wrong = -1; asCode = false; }

void drawCron()
{
    const bool up = tall();
    const int w = width(), h = height();
    if (part >= 0) { pickPart(); return; }
    const std::string line = cron.line();
    if (asCode) {
        ui::qr(line.c_str(), w / 2, up ? 190 : 146, up ? 260 : 220);
        text("Scan with your phone", w / 2, up ? 340 : 251, 16, DIM, Align::Center);
        ui::button(w / 2 - 80, h - 46, 160, 40, "Back", TEXT, [] { asCode = false; });
        return;
    }
    // The line itself, as large as fits
    int size = 28;
    for (const int s : {24, 20, 18, 16}) if (textWidth(line.c_str(), size) > w - 48) size = s;
    cutBox(12, 38, w - 24, 44, 0x03050C, 190);
    frame(12, 38, w - 24, 44, GREEN);
    auto type = [line] { ui::type("CRON LINE", GREEN, line, 60, [](const std::string& s) { wrong = cron.read(s); }, nullptr, true); };
    ui::hit(12, 38, w - 24, 44, type);
    text(line.c_str(), w / 2, 58 - size / 2, size, GREEN, Align::Center, w - 40);
    // Its five parts
    const int each = (w - 24 + 4) / Cron::PARTS;
    for (int i = 0; i < Cron::PARTS; ++i) {
        text(PART[i], 12 + i * each + (each - 4) / 2, 88, 16, DIM, Align::Center);
        ui::button(12 + i * each, 108, each - 4, 44, cron.text(static_cast<Cron::Part>(i)).c_str(), CYAN, [i] { part = i; wrong = -1; });
    }
    const int end = h - 52;
    if (wrong >= 0) {
        static const char* RANGE[] = {"Minute: 0 to 59", "Hour: 0 to 23", "Day: 1 to 31", "Month: 1 to 12, or jan to dec", "Weekday: 0 to 7, or sun to sat", "A line has five parts, with a space between them"};
        const int y = ui::paragraph("That line can't be read. This is still the old one.", 16, 162, 20, RED, w - 32);
        ui::paragraph(RANGE[wrong], 16, y + 6, 20, TEXT, w - 32);
    } else {
        // In words, and when it runs. A long list of times can be dragged
        const Model& m = model::get();
        const std::string words = cron.words();
        const int lines = ui::linesOf(words.c_str(), 20, w - 32), cols = up ? 1 : 2, step = up ? 26 : 22;
        int y = ui::scroll(156, end - 4, 8 + lines * 26 + 6 + (up ? 5 : 3) * step);
        y = ui::paragraph(words.c_str(), 16, y + 4, 20, YELLOW, w - 32) + 6;
        const time_t now = time(nullptr);
        tm t;
        localtime_r(&now, &t);
        Cron::Moment at{t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min};
        static Cron::Moment runs[5], asked{};
        static std::string askedLine;
        static int count = 0;
        if (askedLine != line || memcmp(&asked, &at, sizeof at)) {  // once a minute: a rare day takes a while to find
            askedLine = line;
            asked = at;
            for (count = 0; count < 5 && cron.next(at); ++count) runs[count] = at;
        }
        if (!m.timeValid) text("Set the clock to see when it runs", 16, y, 18, DIM, Align::Left, w - 32);
        else if (!count) text("Never: there is no such day", 16, y, 20, RED, Align::Left, w - 32);
        else for (int i = 0; i < count; ++i) {
            const auto& r = runs[i];
            char b[40];
            snprintf(b, sizeof b, "%s %d %s %d  %02d:%02d", WEEKDAY[(core::dayNumber(r.year, r.month, r.day) + 4) % 7], r.day, MONTH[r.month - 1], r.year, r.hour, r.minute);
            text(b, 16 + i % cols * (w / 2), y + i / cols * step, 18, i ? DIM : TEXT);
        }
        ui::scrollEnd();
    }
    const int bw = (w - 32) / 3;
    ui::button(12, end + 4, bw, 42, "Type", CYAN, type);
    ui::button(16 + bw, end + 4, bw, 42, up ? "Phone" : "To phone", YELLOW, [] { asCode = true; });
    ui::button(20 + 2 * bw, end + 4, bw, 42, "Clear", MAGENTA, [] { cron = {}; wrong = -1; });
}
}  // namespace tools
