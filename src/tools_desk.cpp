#include <Arduino.h>
#include <convert.h>
#include <password.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>

#include "gfx.h"
#include "tools_kit.h"
#include "widgets.h"

using namespace gfx;

// Passwords and units
namespace tools {
namespace {
constexpr uint32_t GREEN = 0x39FF88, ORANGE = 0xFF9A3C;

// ---- Passwords: made by the chip's noise, shown, and forgotten when you leave ----
std::string secret;
core::Secret kind = core::Secret::Strong;
int length[] = {16, 14, 6};
bool asCode = false;
void renew() { secret = core::makeSecret(kind, length[static_cast<int>(kind)], [] { return esp_random(); }); }
}  // namespace

void forgetPassword() { std::fill(secret.begin(), secret.end(), 0); secret.clear(); asCode = false; }

void drawPassword()
{
    if (secret.empty()) renew();
    const bool up = tall();
    const int w = width(), k = static_cast<int>(kind), third = (w - 32) / 3;
    static const char* KIND[] = {"Strong", "Easy", "PIN"};
    static constexpr int LEAST[] = {8, 8, 4}, MOST[] = {32, 32, 12};
    if (asCode) {
        ui::qr(secret.c_str(), w / 2, up ? 190 : 146, up ? 260 : 220);
        text("Scan with your phone", w / 2, up ? 340 : 251, 16, DIM, Align::Center);
        ui::button(w / 2 - 80, height() - 46, 160, 40, "Back", TEXT, [] { asCode = false; });
        return;
    }
    for (int i = 0; i < 3; ++i) ui::button(12 + i * (third + 4), 44, third, 44, KIND[i], i == k ? YELLOW : 0x5A6A9A, [i] { kind = static_cast<core::Secret>(i); renew(); });
    // In pieces that a screen this wide can show, each kind of letter in its own color
    const int by = 100, bh = up ? 150 : 92, per = up ? 11 : 16, n = secret.size(), rows = (n + per - 1) / per, step = 27, lh = 36;
    cutBox(12, by, w - 24, bh, 0x03050C, 190);
    frame(12, by, w - 24, bh, YELLOW);
    for (int i = 0; i < n; ++i) {
        const char c[] = {secret[i], 0};
        const int row = i / per, in = std::min(per, n - row * per);
        text(c, w / 2 - in * step / 2 + i % per * step + step / 2, by + bh / 2 - rows * lh / 2 + row * lh + 1, 28, isdigit(c[0]) ? CYAN : isalpha(c[0]) ? TEXT : MAGENTA, Align::Center);
    }
    const int bits = core::secretBits(kind, n), y = by + bh + 12;
    const char* how = kind == core::Secret::Pin ? "Only for things that lock after a few tries" : bits < 60 ? "Good enough for a website" : bits < 90 ? "Strong: nobody guesses this" : "Very strong, for what matters most";
    const uint32_t c = kind == core::Secret::Pin ? ORANGE : bits < 60 ? YELLOW : GREEN;
    for (int i = 0; i < 20; ++i) box(16 + i * (w - 32) / 20, y, (w - 32) / 20 - 3, 7, i * 6 < bits ? c : 0x1B2138);
    text(how, w / 2, y + 12, 18, c, Align::Center);
    char b[24];
    snprintf(b, sizeof b, "%d", length[k]);
    const int ly = up ? y + 48 : height() - 56;
    ui::button(12, ly, 52, 46, LV_SYMBOL_MINUS, TEXT, [k] { --length[k]; renew(); }, length[k] > LEAST[k]);
    title(b, up ? w / 2 : 93, ly + 14, 22, TEXT, Align::Center);
    ui::button(up ? w - 64 : 122, ly, 52, 46, LV_SYMBOL_PLUS, TEXT, [k] { ++length[k]; renew(); }, length[k] < MOST[k]);
    const int y2 = up ? ly + 56 : ly, x2 = up ? 12 : 184, bw = (w - x2 - 18) / 2;
    ui::button(x2, y2, bw, up ? 54 : 46, "To phone", CYAN, [] { asCode = true; });
    ui::button(x2 + bw + 6, y2, bw, up ? 54 : 46, "New one", YELLOW, [] { renew(); });
}

// ---- Units ----
void drawConvert()
{
    using core::QUANTITY;
    static int what = 0, unit[core::QUANTITIES][2], picking = 0;  // 1: choosing what from, 2: what to
    static std::string typed = "1";
    static bool fresh = true, first = true;
    if (first) { first = false; for (int i = 0; i < core::QUANTITIES; ++i) { unit[i][0] = QUANTITY[i].from; unit[i][1] = QUANTITY[i].to; } }
    const bool up = tall();
    const int w = width();
    const auto& q = QUANTITY[what];
    if (picking) {
        const int cols = up ? 2 : 3, bw = (w - 24 - (cols - 1) * 8) / cols, bh = up ? 62 : 56;
        text(picking == 1 ? "From" : "To", 16, 42, 20, DIM);
        for (int i = 0; i < q.count; ++i)
            ui::button(12 + i % cols * (bw + 8), 70 + i / cols * (bh + 8), bw, bh, *q.unit[i].full ? q.unit[i].full : q.unit[i].name, unit[what][picking - 1] == i ? YELLOW : CYAN, [i] {
                int& mine = unit[what][picking - 1];
                int& other = unit[what][2 - picking];
                if (other == i) other = mine;  // both the same makes no sense: they trade places
                mine = i;
                picking = 0;
            });
        return;
    }
    const int left = up ? w - 24 : 252, cw = (left - 8) / 3;
    for (int i = 0; i < core::QUANTITIES; ++i) ui::button(12 + i % 3 * (cw + 4), 42 + i / 3 * 40, cw, 36, QUANTITY[i].name, i == what ? YELLOW : 0x5A6A9A, [i] { what = i; });
    int& a = unit[what][0];
    int& b = unit[what][1];
    char out[24];
    core::neat(out, sizeof out, core::convert(q, a, b, atof(typed.c_str())));
    auto line = [&](int y, const char* value, int which, uint32_t c) {
        cutBox(12, y, left - 84, 52, 0x03050C, 180);  // beside the key, not under it
        frame(12, y, left - 84, 52, c, 130);
        title(value, 12 + left - 94, y + (strlen(value) > 8 ? 19 : 15), strlen(value) > 8 ? 14 : 22, c, Align::Right);
        ui::button(12 + left - 80, y + 5, 74, 42, q.unit[unit[what][which - 1]].name, c, [which] { picking = which; });
    };
    line(126, typed.c_str(), 1, TEXT);
    line(182, out, 2, GREEN);
    const int sy = up ? 240 : 242, sw = (left - 6) / 2;
    ui::button(12, sy, sw, up ? 40 : 46, "Swap", MAGENTA, [&a, &b] { std::swap(a, b); });
    if (what == 2) ui::button(18 + sw, sy, sw, up ? 40 : 46, "+ / -", CYAN, [] { if (typed[0] == '-') typed.erase(0, 1); else typed.insert(0, 1, '-'); });
    else {
        if (typed[0] == '-') typed.erase(0, 1);
        ui::button(18 + sw, sy, sw, up ? 40 : 46, "Clear", CYAN, [] { typed = "0"; fresh = true; });
    }
    static const char* KEYS[] = {"7", "8", "9", "4", "5", "6", "1", "2", "3", ".", "0", LV_SYMBOL_BACKSPACE};
    for (int i = 0; i < 12; ++i)
        ui::button(up ? 12 + i % 3 * 100 : 272 + i % 3 * 67, up ? 286 + i / 3 * 48 : 42 + i / 3 * 68, up ? 96 : 62, up ? 44 : 62, KEYS[i], CYAN, [i] {
            if (i == 11) { typed.pop_back(); fresh = false; if (typed.empty() || typed == "-") typed = "0"; return; }
            if (fresh) typed = "0";
            fresh = false;
            if (i == 9) { if (typed.find('.') == std::string::npos) typed += '.'; return; }
            if (typed.size() >= 9) return;
            if (typed == "0") typed.clear();
            else if (typed == "-0") typed = "-";
            typed += KEYS[i];
        });
}
}  // namespace tools
