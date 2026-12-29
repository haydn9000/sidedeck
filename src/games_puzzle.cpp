#include <puzzles.h>

#include "game_kit.h"

using namespace gfx;
using audio::Tone;

// Sudoku, Pixel Code, Power Grid and Blackout. A puzzle you leave is still there when you come back.
namespace games {
namespace {
Model& m = model::get();
Big<core::Sudoku> sudoku;
Big<core::Pixels> pixels;
Big<core::Circuit> circuit;
Big<core::Blackout> blackout;
bool made[4];
int level = 0, chosen = 40;
bool noting = false, crossing = false;
float played = 0, drawing = 0, wiring = 0;  // seconds each took: Sudoku, Pixel Code, Power Grid
bool helped = false;  // by a hint: solved, but its time doesn't count

void fresh(int id)
{
    const uint32_t seed = esp_random();
    over = 0;
    switch (id) {
        case SUDOKU: sudoku->make(seed, static_cast<core::Sudoku::Level>(level)); played = 0; helped = false; break;
        case PIXELS: pixels->make(seed); drawing = 0; break;
        case CIRCUIT: circuit->make(seed); wiring = 0; break;
        case BLACKOUT: blackout->make(seed, m.bestLights + 1); break;
    }
    made[id - SUDOKU] = true;
}
}  // namespace

void renewPuzzle(int id) { made[id - SUDOKU] = false; }

void startPuzzle(int id)
{
    const bool done = id == SUDOKU ? sudoku->solved() : id == PIXELS ? pixels->solved() : id == CIRCUIT ? circuit->solved() : blackout->dark();
    if (!made[id - SUDOKU] || done) fresh(id);
}

// ---- Sudoku ----
void playSudoku(float dt)
{
    const bool up = tall(), done = sudoku->solved();
    const int C = up ? 34 : 31, X0 = up ? 7 : 6, Y0 = 37;
    if (done) { if (over == 0) { faster(helped ? 0 : static_cast<int>(played), m.sudoku[level]); tally(true); } over += dt; if (again()) { begin(SUDOKU); return; } } else played += dt;
    if (!done && one.pressed && one.x >= X0 && one.x < X0 + 9 * C && one.y >= Y0 && one.y < Y0 + 9 * C) chosen = (one.y - Y0) / C * 9 + (one.x - X0) / C;

    ui::page();
    char b[24];
    snprintf(b, sizeof b, "%d:%02d", static_cast<int>(played) / 60, static_cast<int>(played) % 60);
    header(up ? nullptr : b);
    slab(X0 - 3, Y0 - 3, C * 9 + 6, C * 9 + 9, 0x2C3C86, 4);
    const int same = sudoku->at(chosen);
    for (int i = 0; i < 81; ++i) {
        const int c = i % 9, r = i / 9, x = X0 + c * C, y = Y0 + r * C, v = sudoku->at(i);
        const bool here = i == chosen, near = c == chosen % 9 || r == chosen / 9 || (c / 3 == chosen % 9 / 3 && r / 3 == chosen / 27);
        const uint32_t base = (c / 3 + r / 3) % 2 ? 0x0B1028 : 0x111838;
        box(x + (c % 3 == 0), y + (r % 3 == 0), C - 1 - (c % 3 == 0), C - 1 - (r % 3 == 0), here ? 0x7A6A00 : same && v == same ? 0x1C5A78 : near ? mix(base, 0x4A60C0, .28f) : base);
        if (here) cell(x, y, C - 1, C - 1, 2, YELLOW), box(x + C - 1, y + C / 3, 4, C / 3, near && c < 8 ? mix(base, 0x4A60C0, .28f) : 0x2C3C86);
        if (v) {
            snprintf(b, sizeof b, "%d", v);
            title(b, x + C / 2 + 1, y + C / 2 - 7, 14, sudoku->clash(i) ? RED : sudoku->given(i) ? 0xFFFFFF : CYAN, Align::Center);
        } else for (int d = 1; d <= 9; ++d) if (sudoku->note(i, d)) { snprintf(b, sizeof b, "%d", d); text(b, x + C / 2 + ((d - 1) % 3 - 1) * 10, y + (d - 1) / 3 * (C / 3) - 3, 16, same == d ? YELLOW : 0x9FB0E0, Align::Center); }
    }
    // Digits, with how many of each are still to come
    int left[10];
    std::fill_n(left, 10, 9);
    for (int i = 0; i < 81; ++i) --left[sudoku->at(i)];
    const int kw = up ? 34 : 58;
    for (int d = 1; d <= 9; ++d) {
        const int x = up ? 7 + (d - 1) * kw : 298 + (d - 1) % 3 * kw, y = up ? 352 : 38 + (d - 1) / 3 * 54;
        snprintf(b, sizeof b, "%d", d);
        ui::button(x, y, kw - (up ? 3 : 5), up ? 54 : 49, b, noting ? YELLOW : CYAN, [d] {
            const bool ok = noting ? sudoku->mark(chosen, d) : sudoku->put(chosen, d);
            if (sudoku->solved()) audio::tone(Tone::Win);
            else if (!ok || sudoku->clash(chosen)) audio::tone(Tone::Land);
        }, left[d] > 0 && !done);
    }
    const int by = up ? 414 : 204, bw = up ? 74 : 84, bs = up ? 78 : 88;
    ui::button(up ? 5 : 298, by, bw, 50, "Note", noting ? YELLOW : 0x5A6A9A, [] { noting = !noting; });
    ui::button((up ? 5 : 298) + bs, by, bw, 50, LV_SYMBOL_BACKSPACE, MAGENTA, [] { sudoku->erase(chosen); }, !done);
    static const char* LEVEL[] = {"Easy", "Medium", "Hard"};
    static uint32_t asked = 0;  // a new one only after a second tap: it throws this one away
    const bool sure = asked && millis() - asked < 2500;
    ui::button(up ? 161 : 298, up ? by : 260, bw, 50, "Hint", GREEN, [] { helped = true; if (const int i = sudoku->hint(chosen); i >= 0) chosen = i; if (sudoku->solved()) audio::tone(Tone::Win); }, !done);
    ui::button(up ? 239 : 386, up ? by : 260, bw, 50, sure ? "New?" : up && level == 1 ? "Mid" : LEVEL[level], VIOLET, [sure] { if (sure) level = (level + 1) % 3, fresh(SUDOKU); asked = sure ? 0 : millis(); });
    if (done && over > .5f) { char line[48]; snprintf(line, sizeof line, helped ? "%s %s, with hints" : "%s %s   Best %s", LEVEL[level], clock(played), clock(m.sudoku[level])); soloOver("SOLVED", line); }
}

// ---- Pixel Code ----
void playPixels(float dt)
{
    using P = core::Pixels;
    const bool up = tall(), done = pixels->solved();
    const int C = up ? 31 : 28, X0 = up ? 62 : 66, Y0 = up ? 112 : 92;
    static P::Mark paint;
    static bool painting = false;
    if (done) { if (over == 0) { faster(std::max(1, static_cast<int>(drawing)), m.fast[PIXELS]); tally(true); } over += dt; if (again()) { begin(PIXELS); return; } } else drawing += dt;
    const int c0 = one.x >= X0 ? (one.x - X0) / C : -1, r0 = one.y >= Y0 ? (one.y - Y0) / C : -1;
    const bool inside = c0 >= 0 && c0 < P::N && r0 >= 0 && r0 < P::N;
    if (!done && one.pressed && inside) { const auto want = crossing ? P::Cross : P::Lit; paint = pixels->at(c0, r0) == want ? P::Empty : want; painting = true; }
    if (!one.down) painting = false;
    if (painting && inside && !done && pixels->at(c0, r0) != paint) {  // drag to fill several
        pixels->set(c0, r0, paint);
        audio::tone(pixels->solved() ? Tone::Win : Tone::Tap);
    }

    uint32_t key = 0x9177;
    for (int i = 0; i < P::N * P::N; ++i) key = keyOf({key, uint32_t(pixels->at(i % P::N, i / P::N))});
    for (int i = 0; i < P::N; ++i) key = keyOf({key, uint32_t(pixels->row(i).run[0] * 8 + pixels->column(i).run[0])});
    auto board = [&] {
        char b[8];
        slab(X0 - 4, Y0 - 4, C * P::N + 8, C * P::N + 8, 0x4A2C86, 4);
        for (int i = 0; i < P::N; ++i) {
            const auto row = pixels->row(i), column = pixels->column(i);
            const bool rd = pixels->rowDone(i), cd = pixels->columnDone(i);
            for (int k = 0; k < row.count; ++k) { snprintf(b, sizeof b, "%d", row.run[k]); text(b, X0 - 14 - (row.count - 1 - k) * (row.count > 3 ? 13 : 15), Y0 + i * C + C / 2 - 11, 20, rd ? 0x5A6A9A : TEXT, Align::Center); }
            for (int k = 0; k < column.count; ++k) { snprintf(b, sizeof b, "%d", column.run[k]); text(b, X0 + i * C + C / 2, Y0 - 22 - (column.count - 1 - k) * (column.count > 3 ? 12 : 16), column.count > 3 ? 16 : 18, cd ? 0x5A6A9A : TEXT, Align::Center); }
            for (int c = 0; c < P::N; ++c) {
                const int x = X0 + c * C, y = Y0 + i * C;
                const auto v = pixels->at(c, i);
                if (v == P::Lit) { const float g = done ? .5f + .5f * sinf(ui::seconds() * 6 - (c + i) * .6f) : 0; slab(x + 1, y + 1, C - 2, C - 2, mix(MAGENTA, CYAN, g), 4); continue; }
                box(x + 1, y + 1, C - 2, C - 2, (c / 4 + i / 4) % 2 ? 0x0B0A22 : 0x130F30);
                if (v == P::Cross) for (int k = -5; k <= 5; ++k) { box(x + C / 2 + k, y + C / 2 + k, 2, 1, 0x8A96C8); box(x + C / 2 + k, y + C / 2 - k, 2, 1, 0x8A96C8); }
            }
        }
    };
    ui::page(key, board);
    if (done) board();  // it shimmers
    header();
    const int bx = up ? 10 : 316, by = up ? 376 : 176, w = up ? 146 : 154;
    if (up) text("Drag to fill a row of cells", 160, 442, 18, DIM, Align::Center);
    else paragraph("The numbers tell how many cells in a row are lit.", 316, 46, 18, DIM, 156);
    ui::button(bx, by, w, 54, "Light", crossing ? 0x5A6A9A : MAGENTA, [] { crossing = false; });
    ui::button(up ? bx + 154 : bx, up ? by : by + 64, w, 54, "Cross out", crossing ? CYAN : 0x5A6A9A, [] { crossing = true; });
    if (done && over > 1.2f) { char line[40]; snprintf(line, sizeof line, "%s   Best %s", clock(drawing), clock(m.fast[PIXELS])); soloOver("DECODED", line); }
}

// ---- Power Grid ----
void playCircuit(float dt)
{
    using K = core::Circuit;
    constexpr int C = 55, X0 = 20, Y0 = 42;
    static float spin[K::CELLS];
    const bool done = circuit->solved();
    if (done) { if (over == 0) { faster(std::max(1, static_cast<int>(wiring)), m.fast[CIRCUIT]); tally(true); } over += dt; if (again()) { begin(CIRCUIT); return; } } else wiring += dt;
    if (!done && one.pressed && one.x >= X0 && one.x < X0 + C * K::COLS && one.y >= Y0 && one.y < Y0 + C * K::ROWS) {
        const int i = (one.y - Y0) / C * K::COLS + (one.x - X0) / C, was = circuit->lit();
        circuit->turn(i);
        spin[i] = 1;
        audio::tone(circuit->solved() ? Tone::Win : circuit->lit() > was ? Tone::Jump : Tone::Tap);
    }
    uint32_t board = 0x9041;
    for (int i = 0; i < K::CELLS; ++i) board = keyOf({board, circuit->live(i)});
    baked(board, [] {
        circuitry(0, TOP - 2, W, H - TOP + 2, GREEN, 3);
        for (int i = 0; i < K::CELLS; ++i) {
            const bool live = circuit->live(i);
            stamp(painted(live, GREEN, C, C, [live](Ink& k, float x, float y) {
                const uint32_t c = live ? GREEN : 0x6A80E0;
                const float cut = (fabsf(x - y) * .7071f) - 32, d = std::max(block(x, y, 26, 26, 2), cut), bolt = hypotf(x + y > 0 ? x - 20 : x + 20, x + y > 0 ? y - 20 : y + 20) - 1.7f;
                k.lay(mix(0x070A1A, c, (live ? .2f : .13f) - y * .003f), fill(d));
                k.lay(mix(c, 0xFFFFFF, std::clamp(-(x + y) * .012f, 0.f, .4f)), (live ? .9f : .5f) * line(d + 1, 1.5f));
                k.lay(c, .6f * fill(bolt));
            }), X0 + i % K::COLS * C + C / 2, Y0 + i / K::COLS * C + C / 2);
        }
    });
    char b[24];
    snprintf(b, sizeof b, "%d/%d", circuit->lit(), K::CELLS);
    header(b);
    const float t = ui::seconds();
    for (int i = 0; i < K::CELLS; ++i) {
        const int x = X0 + i % K::COLS * C, y = Y0 + i / K::COLS * C, cx = x + C / 2, cy = y + C / 2;
        const bool live = circuit->live(i);
        spin[i] = std::max(0.f, spin[i] - dt * 7);
        const float a = -spin[i] * 1.5708f;
        const uint32_t c = live ? mix(GREEN, 0xFFFFFF, .25f + .25f * sinf(t * 5 - (i % K::COLS + i / K::COLS))) : 0x6A78B0;
        for (int side = 0; side < 4; ++side) {
            if (!(circuit->wire(i) >> side & 1)) continue;
            if (spin[i] <= 0) {  // straight ones as boxes
                const bool flat = side & 1;
                const int far = C / 2 - 1, px = side == 3 ? cx - far : side == 1 ? cx : cx - 5, py = side == 0 ? cy - far : side == 2 ? cy : cy - 5;
                box(px, py + 2, flat ? far : 11, flat ? 11 : far - 2, 0x05060E);
                box(px, py, flat ? far : 11, flat ? 11 : far, mix(DARK, c, .55f));
                box(px + (flat ? 0 : 3), py + (flat ? 3 : 0), flat ? far : 5, flat ? 5 : far, c);
                continue;
            }
            const float angle = a + (side - 1) * 1.5708f;
            for (int k = 0; k < C / 2 - 3; k += 3) ball(cx + cosf(angle) * k, cy + sinf(angle) * k, 4, c);
        }
        if (i == circuit->source()) { orb(cx, cy, 13 + lroundf(sinf(t * 6)), YELLOW); continue; }
        if (__builtin_popcount(circuit->wire(i)) == 1) orb(cx, cy, 11, live ? CYAN : 0x3A4478);  // a lamp at each end
        else ball(cx, cy, 6, c);
    }
    if (done && over > .8f) { char line[40]; snprintf(line, sizeof line, "%s   Best %s", clock(wiring), clock(m.fast[CIRCUIT])); soloOver("POWER ON", line); }
}

// ---- Blackout ----
void playBlackout(float dt)
{
    constexpr int N = core::Blackout::N;
    const bool up = tall(), done = blackout->dark();
    const int C = up ? 60 : 54, X0 = up ? 10 : 12, Y0 = up ? 62 : 42;
    static float glow[N * N];
    if (done) {
        if (over == 0) { m.bestLights = std::max(m.bestLights, blackout->level()); storage::saveSettings(); audio::tone(Tone::Win); }
        over += dt;
        if (again()) { fresh(BLACKOUT); return; }
    } else if (one.pressed && one.x >= X0 && one.x < X0 + C * N && one.y >= Y0 && one.y < Y0 + C * N) { blackout->touch((one.y - Y0) / C * N + (one.x - X0) / C); if (!blackout->dark()) audio::tone(Tone::Tap); }
    ui::page();
    header();
    for (int i = 0; i < N * N; ++i) {
        const int x = X0 + i % N * C, y = Y0 + i / N * C;
        glow[i] += ((blackout->lit(i) ? 1 : 0) - glow[i]) * std::min(1.f, dt * 12);
        plate(x + 3, y + 3, C - 6, C - 6, mix(0x6A78C0, YELLOW, glow[i]), 1.6f * glow[i]);
        orb(x + C / 2, y + C / 2, C / 5, mix(0x2A3260, 0xFFF6C0, glow[i]));
    }
    char b[24];
    const int tx = up ? 160 : 382;
    snprintf(b, sizeof b, "Level %d", blackout->level());
    text(b, tx, up ? 376 : 60, 24, YELLOW, Align::Center);
    snprintf(b, sizeof b, "%d moves", blackout->moves());
    text(b, tx, up ? 404 : 90, 20, TEXT, Align::Center);
    if (up) text("Turn every light off", tx, 38, 18, DIM, Align::Center);
    else paragraph("Turn every light off. A touch also changes its neighbours.", tx, 126, 18, DIM, 170, Align::Center);
    ui::button(up ? 85 : 307, up ? 430 : 256, 150, 44, "Skip", VIOLET, [] { fresh(BLACKOUT); }, !done);
    if (done && over > .5f) { snprintf(b, sizeof b, "Level %d in %d moves", blackout->level(), blackout->moves()); soloOver("ALL DARK", b); }
}
}  // namespace games
