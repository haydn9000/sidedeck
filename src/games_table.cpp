#include <cards.h>
#include <checkers.h>
#include <dots.h>
#include <klondike.h>
#include <merge.h>
#include <mines.h>
#include <patience.h>
#include <rivals.h>

#include "game_kit.h"

using namespace gfx;
using audio::Tone;

// Cards and board games
namespace games {
namespace {
Model& m = model::get();
core::Klondike cards;
core::Mines mines;
core::Merge merge;
core::Checkers checkers;
core::Dots dots;
Big<core::Patience> patience;
core::Rng dice;
bool dealt = false, flags = false;
int chosen = -1;         // checkers: the piece picked up
float thinking = 0, played = 0;

// ---- Solitaire ----
constexpr int CW = city::CARD_W, CH = city::CARD_H, STEP = 67, X0 = 9, ROW1 = 38, ROW2 = 102;
using K = core::Klondike;

// The deck: painted once, one card at a time, when it is first seen
constexpr int BACK = 52;
const uint16_t* face(int c)
{
    static uint16_t* all = nullptr;
    static bool done[53] = {};
    constexpr int SIZE = CW * CH;
    if (!all) all = static_cast<uint16_t*>(heap_caps_malloc(53 * SIZE * 2, MALLOC_CAP_SPIRAM));
    if (!all) return nullptr;
    if (!done[c]) { city::paintCard(all + c * SIZE, c / 13 % 4, c == BACK ? -1 : c % 13); done[c] = true; }
    return all + c * SIZE;
}

// wide: 0..1, less than 1 while it turns over. high: how far it is off the table
void card(int c, int x, int y, float wide = 1, int high = 0)
{
    static constexpr int IN[] = {4, 2, 1, 1};  // round corners
    static const char* RANK[] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
    const uint16_t* s = face(c);
    if (!s) return;
    const int w = std::max(2, static_cast<int>(CW * wide)), x0 = x + (CW - w) / 2;
    cutBox(x0 + 1 + high, y + 2 + high * 2, w, CH, 0, high ? 90 : 110);
    for (int j = 0; j < CH; ++j) {
        const int e = std::min(j, CH - 1 - j), in = e < 4 ? IN[e] : 0, yy = y + j, a = std::max(0, x0 + in), b = std::min(W, x0 + w - in);
        if (yy < 32 || yy >= H || a >= b) continue;
        uint16_t* to = target() + yy * W;
        const uint16_t* from = s + j * CW;
        if (w == CW) memcpy(to + a, from + a - x0, (b - a) * 2);
        else for (int i = a; i < b; ++i) to[i] = from[(i - x0) * CW / w];
    }
    if (c != BACK && w == CW) text(RANK[K::rank(c)], x + 6, y, 20, city::cardInk(K::suit(c)));
}

void empty(int x, int y) { cutBox(x, y, CW, CH, 0, 70); frame(x, y, CW, CH, 0x6A7CC0, 120); }

// Where each card is right now, on its way to where it belongs
struct Spot { float x, y, turn; bool there; };  // turn: 0 face down, 1 face up
struct Table { Spot at[52]; float vx[52], vy[52]; };
Table* table = nullptr;

int pileX(int p) { return X0 + STEP * (p < K::HOME ? p : p < K::TABLE ? p + 1 : p - K::TABLE); }
int cardY(int p, int i)
{
    if (p < K::TABLE) return ROW1;
    const auto& q = cards.pile(p);
    const int open = q.count - q.down, room = H - 2 - CH - ROW2 - q.down * 7;
    const int gap = open > 1 ? std::min(20, room / (open - 1)) : 0;  // long columns get squeezed
    return ROW2 + std::min<int>(i, q.down) * 7 + std::max(0, i - q.down) * gap;
}

// Which card is under a finger. index -1: an empty place
bool cardAt(int x, int y, int& pile, int& index)
{
    const int col = (x - X0 + 3) / STEP;
    if (x < X0 - 3 || col > 6) return false;
    if (y < ROW2 - 4) {
        if (col == 2) return false;
        pile = col < 2 ? col : col - 1;
        index = cards.pile(pile).count - 1;
        return true;
    }
    pile = K::TABLE + col;
    const auto& q = cards.pile(pile);
    index = -1;
    for (int i = 0; i < q.count; ++i) if (y >= cardY(pile, i)) index = i;
    return true;
}

// Cards glide to their places and turn over on the way. The ones that move are above the rest
void drawTable(float dt, int heldPile, int heldFrom, int hx, int hy)
{
    if (!table) table = static_cast<Table*>(heap_caps_calloc(1, sizeof(Table), MALLOC_CAP_SPIRAM));
    if (!table) return;
    for (int p = 0; p < K::PILES; ++p) {
        const auto& q = cards.pile(p);
        const int x = pileX(p), y = cardY(p, 0);
        if (!q.count) empty(x, y);
        if (!q.count && p >= K::HOME && p < K::TABLE) title("A", x + CW / 2, y + 20, 14, 0x7084C8, Align::Center);
        if (!q.count && p == K::STOCK) text(LV_SYMBOL_REFRESH, x + CW / 2, y + 16, 20, 0x8EA0E0, Align::Center);
    }
    struct Late { uint8_t card, high; };
    static Late late[52];
    int moving = 0;
    const float k = std::min(1.f, dt * 15);
    for (int p = 0; p < K::PILES; ++p) {
        const auto& q = cards.pile(p);
        int seen = p < K::TABLE ? q.count - 1 : 0;  // of a neat pile only the top shows
        for (bool more = true; more && p < K::TABLE && seen > 0; --seen) {  // and what lies under a card that is still coming
            const Spot& s = table->at[q.card[seen]];
            more = !s.there || fabsf(s.x - pileX(p)) + fabsf(s.y - ROW1) > 1 || (p == heldPile && seen >= heldFrom);
            if (!more) break;
        }
        for (int i = 0; i < q.count; ++i) {
            const int c = q.card[i];
            Spot& s = table->at[c];
            const bool held = p == heldPile && i >= heldFrom, up = i >= q.down && p != K::STOCK;
            const float tx = held ? hx : pileX(p), ty = held ? hy + (i - heldFrom) * 20 : cardY(p, i);
            if (!s.there) s = {float(pileX(K::STOCK)), float(ROW1), 0, true};  // dealt from the stock
            const float quick = held ? std::min(1.f, dt * 40) : k;
            s.x += (tx - s.x) * quick;
            s.y += (ty - s.y) * quick;
            const bool far = fabsf(tx - s.x) + fabsf(ty - s.y) > 1;
            if (!far) { s.x = tx; s.y = ty; }
            s.turn = up ? std::min(1.f, s.turn + dt * 5) : std::max(0.f, s.turn - dt * 5);
            if (far || held) { late[moving++] = {static_cast<uint8_t>(c), static_cast<uint8_t>(held ? 5 : 2)}; continue; }
            if (i >= seen) card(s.turn > .5f ? c : BACK, tx, ty, std::max(.04f, fabsf(s.turn * 2 - 1)));
        }
    }
    for (int i = 0; i < moving; ++i) {
        const Spot& s = table->at[late[i].card];
        card(s.turn > .5f ? late[i].card : BACK, lroundf(s.x), lroundf(s.y) - late[i].high, std::max(.04f, fabsf(s.turn * 2 - 1)), late[i].high);
    }
}

// All home: the deck leaps off the table, one card after the other
void finale(float dt, float since)
{
    if (!table) return;
    for (int n = 0; n < 52; ++n) {
        const int suitOf = n % 4, c = suitOf * 13 + 12 - n / 4;  // kings first
        Spot& s = table->at[c];
        if (since < n * .09f) continue;
        if (since - dt < n * .09f) { table->vx[c] = (random(2) ? 1 : -1) * (60 + random(150)); table->vy[c] = -60 - random(160); }
        table->vy[c] += 620 * dt;
        s.x += table->vx[c] * dt;
        s.y += table->vy[c] * dt;
        if (s.y > H - CH && table->vy[c] > 0) { s.y = H - CH; table->vy[c] *= -.78f; }
        if (s.x > -CW && s.x < W) card(c, lroundf(s.x), lroundf(s.y), 1, 3);
    }
}

struct Tip { core::Patience::Step step; float left; } tip;
float since = 0;       // the time this game took
bool helped = false;  // a game with hints is a win, but its time doesn't count
void deal()
{
    // Only games that can be won
    if (!core::Patience::deal(cards, esp_random())) toast("This one may be a hard nut");
    if (table) for (Spot& s : table->at) s.there = false;
    tip.left = since = 0;
    helped = false;
}

void hint()
{
    helped = true;
    using A = core::Patience::Answer;
    const bool room = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) > 1000000;
    const A a = patience->hint(cards, room ? 500 : 150, tip.step);
    tip.left = a == A::Yes ? 3 : 0;
    if (a == A::No) toast("This game can't be won any more. Undo some moves?");
    else if (a == A::Unsure) toast("I see no way from here. Undo some moves?");
    else if (tip.step.from == tip.step.to) tip.left = 0;  // it finishes by itself
}
}  // namespace

void playSolitaire(float dt)
{
    static int pile, index, gx, gy, sx, sy;
    static bool holding = false;
    static float tidy = 0;
    if (!cards.won()) since += dt;
#if SIDEDECK_DEV
    static float pace = 0;
    if (ui::fake().autopilot && !cards.won() && (pace += dt) > .15f) {
        pace = 0;
        helped = true;  // this is nobody's best time
        core::Patience::Step s;
        if (patience->hint(cards, 400, s) == core::Patience::Answer::Yes && s.from != s.to) s.from == K::STOCK ? cards.draw() : void(cards.move(s.from, s.index, s.to));
    }
#endif
    if (cards.won()) { if (over == 0) { faster(helped ? 0 : static_cast<int>(since), m.fast[SOLITAIRE]); tally(true); } over += dt; if (again()) { renewTable(); begin(SOLITAIRE); holding = false; return; } }
    else if (one.pressed && cardAt(one.x, one.y, pile, index)) {
        sx = one.x; sy = one.y;
        tip.left = 0;
        if (pile == K::STOCK) { cards.draw(); audio::tone(Tone::Tap); }
        else if (index >= cards.pile(pile).down) { holding = true; gx = one.x - pileX(pile); gy = one.y - cardY(pile, index); }
    }
    if (holding && !one.down) {
        holding = false;
        bool ok = false;
        if (std::max(abs(one.x - sx), abs(one.y - sy)) < 12) ok = cards.send(pile, index);  // a tap: wherever it fits
        else {
            // The place under the middle of the card counts, not the one under the finger
            const int col = std::clamp((one.x - gx + CW / 2 - X0 + 3) / STEP, 0, 6);
            const bool up = one.y - gy + CH / 2 < ROW2 - 4;
            const int to = !up ? K::TABLE + col : col > 2 ? col - 1 : -1;
            ok = to >= 0 && cards.move(pile, index, to);
        }
        audio::tone(ok ? Tone::Land : Tone::Tap);
        if (cards.won()) audio::tone(Tone::Win);
    }
    if (!holding && (tidy += dt) > .12f) { tidy = 0; if (cards.collect()) audio::tone(cards.won() ? Tone::Win : Tone::Tap); }

    backdrop();
    int home = 0;
    for (int p = K::HOME; p < K::TABLE; ++p) home += cards.pile(p).count;
    char b[16];
    snprintf(b, sizeof b, "%d/52", home);
    header(b);
    drawTable(dt, holding ? pile : -1, index, one.x - gx, one.y - gy);
    ui::button(pileX(1) + STEP - 1, ROW1, 62, 26, LV_SYMBOL_LEFT, YELLOW, [] { cards.undo(); tip.left = 0; });
    ui::button(pileX(1) + STEP - 1, ROW1 + 28, 62, 26, "Hint", GREEN, hint, !cards.won());
    if (tip.left > 0) {  // the card, and where it goes
        tip.left -= dt;
        const auto& s = tip.step;
        const uint8_t beat = 150 + 105 * sinf(ui::seconds() * 9);
        auto mark = [&](int p, int i, uint32_t c) {
            const int y = cardY(p, std::max(0, i)), h = p < K::TABLE ? CH : cardY(p, std::max(0, cards.pile(p).count - 1)) + CH - y;
            for (int k = 0; k < 3; ++k) frame(pileX(p) - k, y - k, CW + 2 * k, h + 2 * k, c, beat);
        };
        mark(s.from, s.from == K::STOCK ? 0 : s.index, YELLOW);
        if (s.from != K::STOCK) mark(s.to, cards.pile(s.to).count - 1, GREEN);
    }
    if (cards.won()) finale(dt, over);
    if (cards.won()) {
        char line[40];
        snprintf(line, sizeof line, helped ? "%s, with hints" : "%s   Best %s", clock(since), clock(m.fast[SOLITAIRE]));
        soloOver("YOU DID IT", line);
    }
}

// ---- Minefield ----
void playMines(float dt)
{
    using S = core::Mines::State;
    constexpr int C = 34, MX = 8, MY = 42;
    static float held = -1;
    static int cx, cy;
    const bool done = mines.state() == S::Won || mines.state() == S::Lost;
    if (done) { if (over == 0) { if (mines.state() == S::Won) faster(std::max(1, static_cast<int>(played)), m.fast[MINES]); tally(mines.state() == S::Won); } over += dt; if (again()) { begin(MINES); return; } }
    if (mines.state() == S::Running) played += dt;
    if (one.pressed && !done && one.x >= MX && one.x < MX + C * mines.COLS && one.y >= MY && one.y < MY + C * mines.ROWS) {
        cx = (one.x - MX) / C; cy = (one.y - MY) / C;
        held = 0;
    }
    auto act = [&](bool flag) {
        held = -1;
        if (mines.shown(cx, cy) ? !mines.around(cx, cy) : flag ? !mines.flag(cx, cy) : !mines.open(cx, cy)) return;
        audio::tone(mines.state() == S::Lost ? Tone::Lose : mines.state() == S::Won ? Tone::Win : flag ? Tone::Jump : Tone::Tap);
    };
    if (held >= 0) {
        if (!one.down) act(flags);
        else if ((held += dt) > .4f) act(!flags);  // holding does the other thing
    }

    static constexpr uint32_t NUMBER[] = {0, CYAN, GREEN, YELLOW, 0xFF9A3C, MAGENTA, RED, 0xB24DFF, 0xFFFFFF};
    auto tile = [](bool odd) -> const Sprite& {
        return painted(500 + odd, CYAN, C, C, [=](Ink& k, float x, float y) {
            const float cut = (x - y) * .7071f - 18.5f, d = std::max(block(x, y + .5f, 15.5f, 15, 2), cut), low = std::max(block(x, y - 1, 15.5f, 15.5f, 2), cut);
            const uint32_t c = odd ? 0x4A7CFF : 0x5A6CF0;
            k.lay(0x060A20, fill(low));
            k.lay(mix(0x0C1436, c, .42f - y * .016f), fill(d));
            k.lay(mix(c, 0xFFFFFF, std::clamp(.25f - (x + y) * .025f, 0.f, .75f)), line(d + .8f, 1.5f) * (x + y < 6 ? 1.f : .55f));
            k.lay(0x9FB8FF, .4f * line(block(x, y, 8, 8, 1), 1) * (fabsf(x) > 4 && fabsf(y) > 4 ? 1.f : 0.f));  // four little brackets
        });
    };
    auto bomb = [](bool hot) -> const Sprite& {
        return painted(510 + hot, RED, 39, 39, [=](Ink& k, float x, float y) {
            const uint32_t c = hot ? RED : MAGENTA;
            const float far = sqrtf(x * x + y * y), spin = fabsf(fmodf(atan2f(y, x) + 6.2832f, .7854f) - .3927f), spike = std::max(far - 13, far * sinf(spin) - (13 - far) * .22f - .6f), d = std::min(far - 8, spike);
            k.lay(c, (hot ? .8f : .4f) * halo(d, 6));
            k.lay(0x14182C, fill(d));
            k.lay(mix(c, 0xFFFFFF, .25f), line(d + .7f, 1.4f));
            k.lay(c, halo(far - 2, 4));
            k.lay(0xFFE8E0, fill(far - 2.4f));
        });
    };
    auto beacon = []() -> const Sprite& {
        return painted(520, YELLOW, 33, 33, [](Ink& k, float x, float y) {
            const float pole = block(x + 5, y, 1.1f, 11, 1), foot = block(x + 5, y - 10.5f, 5, 1.2f, 1), cloth = std::max({-x - 3.5f, (x * .5f + fabsf(y + 5) * .866f) - 4.6f});
            k.lay(YELLOW, .7f * halo(cloth, 7));
            k.lay(0xFFFFFF, fill(std::min(pole, foot)));
            k.lay(mix(YELLOW, 0xFFFFFF, .2f - (y + 5) * .08f), fill(cloth));
        });
    };
    const bool lost = mines.state() == S::Lost;
    uint32_t board = keyOf({0x311E, lost});
    for (int r = 0; r < mines.ROWS; ++r) for (int c = 0; c < mines.COLS; ++c) board = keyOf({board, uint32_t(mines.shown(c, r) * 32 + mines.flagged(c, r) * 16 + (mines.shown(c, r) ? mines.near(c, r) : 0))});
    char b[16];
    ui::page(board, [&] {
        circuitry(MX - 4, MY - 4, C * mines.COLS + 8, C * mines.ROWS + 8, CYAN, 7);
        for (int r = 0; r < mines.ROWS; ++r)
            for (int c = 0; c < mines.COLS; ++c) {
                const int x = MX + c * C, y = MY + r * C, mx = x + C / 2, my = y + C / 2;
                const bool mine = mines.mine(c, r), shown = mines.shown(c, r);
                if (shown) { box(x + 1, y + 1, C - 2, C - 2, mine ? 0x5A0A14 : 0x02040C, mine ? 255 : 120); box(x + 1, y + 1, C - 2, 1, 0, 160); box(x + 1, y + C - 2, C - 2, 1, 0x4A64B8, 90); }
                else stamp(tile((c + r) & 1), mx, my);
                if (mine && (shown || lost)) stamp(bomb(shown), mx, my);
                else if (shown) { if (const int n = mines.near(c, r)) { snprintf(b, sizeof b, "%d", n); title(b, mx, y + 10, 14, NUMBER[n], Align::Center); } }
                else if (mines.flagged(c, r)) stamp(beacon(), mx + 1, my);
            }
        rim(MX - 3, MY - 3, C * mines.COLS + 6, C * mines.ROWS + 6, CYAN);
    });
    if (held >= 0) { box(MX + cx * C + 1, MY + cy * C + 1, C - 2, C - 2, 0xFFFFFF, 90); gfx::cell(MX + cx * C, MY + cy * C, C, C, 2, flags != (held > .25f) ? YELLOW : CYAN); }
    static float boom = 0;
    if (!lost) boom = 0;
    else if (boom < .5f) {
        const int x = MX + cx * C + C / 2, y = MY + cy * C + C / 2;
        if (boom == 0) burst(x, y, 40, ORANGE, 320);
        boom += dt;
        stamp(light(0xFFB060, 60), x, y, 1 - boom * 2);
    }
    drawSparks(dt);
    snprintf(b, sizeof b, "%d:%02d", static_cast<int>(played) / 60, static_cast<int>(played) % 60);
    header(b);
    text("Mines", 446, 48, 16, DIM, Align::Center);
    snprintf(b, sizeof b, "%d", mines.left());
    title(b, 446, 68, 14, YELLOW, Align::Center);
    ui::button(422, 100, 50, 88, "Dig", flags ? 0x5A6A9A : CYAN, [] { flags = false; });
    ui::button(422, 196, 50, 88, "Flag", flags ? YELLOW : 0x5A6A9A, [] { flags = true; });
    if (done && over > .5f) {
        char line[40];
        snprintf(line, sizeof line, "%s   Best %s", clock(played), clock(m.fast[MINES]));
        soloOver(mines.state() == S::Won ? "ALL CLEAR" : "BOOM", mines.state() == S::Won ? line : "That was a mine");
    }
}

// ---- Merge ----
void playMerge(float dt)
{
    using W4 = core::Merge::Way;
    static int ax, ay;
    static bool ready = false;
    static float glide = 1;  // 0..1: how far the numbers are on their way
    static int top = 0;
    if (merge.over()) { if (over == 0) ended(merge.score(), m.bestMerge); over += dt; if (again()) { begin(MERGE); return; } }
    if (one.pressed) { ax = one.x; ay = one.y; ready = true; }
    if (!one.down) ready = false;
    if (const int dx = one.x - ax, dy = one.y - ay; ready && std::max(abs(dx), abs(dy)) > 30) {
        ready = false;  // one slide per swipe
        const int before = merge.score();
        if (merge.slide(abs(dx) > abs(dy) ? (dx > 0 ? W4::Right : W4::Left) : dy > 0 ? W4::Down : W4::Up)) {
            audio::tone(merge.score() > before ? Tone::Jump : Tone::Tap);
            glide = 0;
            int now = 0;
            for (int i = 0; i < 16; ++i) now = std::max(now, merge.at(i % 4, i / 4));
            if (now > top && now >= 2048) { char t[40]; snprintf(t, sizeof t, "%d! How far can you go?", now); toast(t); audio::tone(Tone::Win); }
            top = now;
        }
    }
    char b[24];
    static constexpr uint32_t COLOR[] = {0x7A8AC8, 0x3A8CFF, CYAN, GREEN, YELLOW, 0xFF9A3C, 0xFF5A3C, MAGENTA, 0xB24DFF, 0x7A5CFF, 0xFFFFFF};
    const bool up = tall();
    const int C = up ? 74 : 68, GX = up ? 12 : 104, GY = up ? 70 : 42;
    static int was[16];
    static float pop[16];
    glide = std::min(1.f, glide + dt * 9);
    const bool moving = glide < 1;
    uint32_t board = keyOf({0x3E6, uint32_t(way()), moving});
    for (int i = 0; i < 16; ++i) {
        const int v = merge.at(i % 4, i / 4);
        board = keyOf({board, uint32_t(v)});
        if (v != was[i] && (merge.trip(i).other >= 0 || (v && merge.trip(i).from < 0 && moving))) pop[i] = 1;
        was[i] = v;
    }
    auto colorOf = [&](int v) { return COLOR[std::min(10, 30 - __builtin_clz(v))]; };
    auto tile = [&](int v, int x, int y) {
        const int s = C - 6;
        const uint32_t color = colorOf(v);
        plate(x, y, s, s, color, .75f);
        stamp(light(color, 30), x + s / 2, y + s / 2, .55f);
        for (int k = 0, n = 31 - __builtin_clz(v); k < std::min(n, 11); ++k) box(x + 13 + k * 4, y + s - 7, 3, 2, mix(color, 0xFFFFFF, .5f));  // how often it was doubled
        snprintf(b, sizeof b, "%d", v);
        const int cap = v < 100 ? 22 : 14;
        title(b, x + s / 2, y + (s - cap) / 2, cap, 0xFFFFFF, Align::Center);
    };
    baked(board, [&] {
        circuitry(0, TOP - 2, width(), height() - TOP + 2, 0xB24DFF, 51);
        for (int i = 0; i < 16; ++i) {
            const int v = merge.at(i % 4, i / 4), x = GX + i % 4 * C + 3, y = GY + i / 4 * C + 3, s = C - 6;
            if (!v || moving) {  // a socket
                cutBox(x, y, s, s, 0x02030A, 190);
                frame(x, y, s, s, 0x8A6AD8, 90);
                for (const int e : {-1, 1}) box(x + s / 2 - 5, y + s / 2 + e * 3, 10, 1, 0x8A6AD8, 90), box(x + s / 2 + e * 3, y + s / 2 - 5, 1, 10, 0x8A6AD8, 90);
                continue;
            }
            tile(v, x, y);
        }
        rim(GX - 3, GY - 3, C * 4 + 6, C * 4 + 6, 0xB24DFF);
    });
    header();
    if (moving) for (int i = 0; i < 16; ++i) {
        const auto& t = merge.trip(i);
        const int v = merge.at(i % 4, i / 4);
        for (const int from : {t.from, t.other}) {
            if (from < 0 || !v) continue;
            const float u = 1 - (1 - glide) * (1 - glide), c = from % 4 + (i % 4 - from % 4) * u, r = from / 4 + (i / 4 - from / 4) * u;
            tile(t.other >= 0 ? v / 2 : v, lroundf(GX + c * C) + 3, lroundf(GY + r * C) + 3);
        }
    }
    for (int i = 0; i < 16 && !moving; ++i) {
        if (pop[i] <= 0) continue;
        pop[i] -= dt * 4;
        if (!was[i]) continue;
        const int x = GX + i % 4 * C + C / 2, y = GY + i / 4 * C + C / 2, r = C / 2 - 3 + 8 * (1 - pop[i]);
        stamp(light(0xFFFFFF, 30), x, y, pop[i] * .8f);
        frame(x - r, y - r, r * 2, r * 2, mix(colorOf(was[i]), 0xFFFFFF, .5f), 255 * std::max(0.f, pop[i]));
    }
    const int bx = up ? 250 : 428, by = up ? 390 : 130;
    const int sx = up ? 70 : 52;
    snprintf(b, sizeof b, "%d", merge.score());
    text(merge.score() ? "Score" : "Swipe", sx, by, 18, DIM, Align::Center);
    text(merge.score() ? b : "to slide", sx, by + 20, merge.score() ? 20 : 18, merge.score() ? TEXT : DIM, Align::Center);
    text("Best", bx, by, 18, DIM, Align::Center);
    snprintf(b, sizeof b, "%d", std::max(m.bestMerge, merge.score()));
    text(b, bx, by + 20, 20, YELLOW, Align::Center);
    ui::button(up ? 120 : 392, up ? 392 : 200, up ? 80 : 76, 44, "Undo", VIOLET, [] { if (merge.undo()) audio::tone(Tone::Tap); }, merge.canUndo() && !merge.over());
    if (merge.over()) soloOver(merge.score(), m.bestMerge);
}

// ---- Checkers ----
void playCheckers(float dt)
{
    constexpr int C = 34, BX = 104, BY = 42;
    static bool dragging = false;
    static int sx, sy;
    checkers.must(m.mustJump);
    // One person sits at the bottom; two sit at the left and the right end
    const bool alone = solo();
    auto place = [alone](int sq) { return alone ? Point{sq / 8, 7 - sq % 8} : Point{sq % 8, sq / 8}; };
    auto played = [](bool jump) {
        const int w = checkers.winner();
        if (w >= 0) ++matches[CHECKERS].wins[w];
        audio::tone(checkers.over() ? (w == 1 && solo() ? Tone::Lose : Tone::Win) : jump ? Tone::Jump : Tone::Tap);
    };
    auto go = [&](int to) {
        const int from = chosen;
        if (!checkers.play(from, to)) return false;
        played(abs(from % 8 - to % 8) == 2);
        chosen = checkers.chain();
        dragging = false;
        return true;
    };
    int under = -1;  // the square below the finger
    if (one.x >= BX && one.x < BX + 8 * C && one.y >= BY && one.y < BY + 8 * C) {
        const int c = (one.x - BX) / C, r = (one.y - BY) / C;
        under = alone ? c * 8 + 7 - r : r * 8 + c;
    }
    if (checkers.over()) { over += dt; if (again()) { matches[CHECKERS].first = 1 - matches[CHECKERS].first; begin(CHECKERS); return; } }
    else if (alone && checkers.turn() == 1) {
        if ((thinking += dt) > .6f) {
            thinking = 0;
            const auto all = checkers.moves();
            // Easy: often any move at all
            const auto move = m.rival == 0 && dice.unit() < .45f ? all.at[dice.below(all.count)] : checkers.think(m.rival * 2 + 1);
            checkers.play(move.from, move.to);
            played(abs(move.from % 8 - move.to % 8) == 2);
        }
    } else if (one.pressed && under >= 0) {
        sx = one.x; sy = one.y;
        if (chosen < 0 || !go(under)) {
            const auto all = checkers.moves();
            const int p = checkers.at(under);
            bool can = false, jump = false;
            for (int i = 0; i < all.count; ++i) { can |= all.at[i].from == under; jump |= abs(all.at[i].from % 8 - all.at[i].to % 8) == 2; }
            if (can) { chosen = under; dragging = true; }
            else if (p && ((p - 1) & 1) == checkers.turn()) toast(checkers.chain() >= 0 ? "Go on with the same piece, or stop" : jump && checkers.must() ? "You have to jump, with a piece that glows" : "That one can't move");
            else if (checkers.chain() < 0) chosen = -1;
        }
    } else if (dragging && !one.down) {
        dragging = false;
        if (under >= 0 && under != chosen && chosen >= 0) go(under);
    }

    const auto now = checkers.over() ? core::Checkers::Moves{} : checkers.moves();
    const bool human = !alone || checkers.turn() == 0;
    const bool lifted = dragging && chosen >= 0 && std::max(abs(one.x - sx), abs(one.y - sy)) > 8;
    uint64_t can = 0, target = 0;
    for (int i = 0; i < now.count && human; ++i) { can |= 1ull << now.at[i].from; if (chosen >= 0 && now.at[i].from == chosen) target |= 1ull << now.at[i].to; }
    uint32_t board = keyOf({0xC4E, uint32_t(chosen + 1), uint32_t(can), uint32_t(can >> 32), alone});
    for (int sq = 0; sq < 64; ++sq) board = keyOf({board, uint32_t(checkers.at(sq))});
    auto piece = [&](int sq, bool bright) -> const Sprite& { const int p = checkers.at(sq), s = (p - 1) & 1; return token(SIDE[s], 14, p > 2 ? Mark::Crown : s ? Mark::Diamond : Mark::Ring, bright); };
    baked(board, [&] {
        circuitry(0, TOP - 2, W, H - TOP + 2, 0x5A7CFF, 33);
        for (int sq = 0; sq < 64; ++sq) {
            const Point at = place(sq);
            const int x = BX + at.x * C, y = BY + at.y * C;
            if ((sq % 8 + sq / 8) % 2) { shade(x, y, C, C, 0x080B1C, 0x10183A); box(x, y, C, 1, 0, 120); box(x, y + C - 1, C, 1, 0x5A7CFF, 70); }
            else { shade(x, y, C, C, 0x32428C, 0x202C64); box(x, y, C, 1, 0x8AA4FF, 90); box(x, y, 1, C, 0x8AA4FF, 60); box(x + 5, y + 5, 3, 3, 0x8AA4FF, 70); box(x + C - 8, y + C - 8, 3, 3, 0x8AA4FF, 70); }
            if (checkers.at(sq) && sq != chosen) stamp(piece(sq, can >> sq & 1), x + C / 2, y + C / 2 - 1);
        }
        rim(BX - 2, BY - 2, C * 8 + 4, C * 8 + 4, 0x5A7CFF);
    });
    header();
    const float beat = .6f + .35f * sinf(ui::seconds() * 6);
    const bool forced = checkers.must() && human && now.count && abs(now.at[0].from % 8 - now.at[0].to % 8) == 2;
    for (int sq = 0; sq < 64; ++sq) {
        const Point at = place(sq);
        const int x = BX + at.x * C + C / 2, y = BY + at.y * C + C / 2;
        if (forced && chosen < 0 && can >> sq & 1) stamp(light(YELLOW, 30), x, y, beat);  // these have to jump
        if (target >> sq & 1) { stamp(light(YELLOW, 15), x, y, beat); ball(x, y, 4, 0xFFFBC0); }
        if (sq == chosen && checkers.at(sq)) stamp(light(SIDE[(checkers.at(sq) - 1) & 1], 28), x, y, beat);
    }
    if (chosen >= 0 && checkers.at(chosen)) {
        const Point at = place(chosen);
        if (lifted) ball(one.x + 3, one.y - 6, 14, 0x04060F), stamp(piece(chosen, true), one.x, one.y - 14);
        else stamp(piece(chosen, true), BX + at.x * C + C / 2, BY + at.y * C + C / 2 - 4);
    }
    sidePanels(matches[CHECKERS].wins, checkers.over() ? -1 : checkers.turn(), checkers.winner(), checkers.over() && checkers.winner() < 0);
    if (human && checkers.chain() >= 0 && !checkers.must() && !checkers.over()) ui::button(checkers.turn() && !alone ? 410 : 8, 190, 62, 48, "Stop", YELLOW, [] { if (checkers.stop()) chosen = -1; });
}

// ---- Dots and boxes ----
void playDots(float dt)
{
    constexpr int C = 52, DX = 110, DY = 48;
    if (dots.over()) { over += dt; if (again()) { matches[DOTS].first = 1 - matches[DOTS].first; begin(DOTS); return; } }
    else if (solo() && dots.turn() == 1) {
        if ((thinking += dt) > .55f) {
            thinking = 0;
            const auto l = core::think(dots, m.rival, dice);
            const int made = dots.play(l.across, l.r, l.c);
            audio::tone(dots.over() ? dots.winner() ? Tone::Lose : Tone::Win : made > 0 ? Tone::Jump : Tone::Tap);
        }
    }
    else if (one.pressed && one.x > DX - 24 && one.x < DX + 5 * C + 24) {
        // The line whose middle is nearest
        const float gx = (one.x - DX) / float(C), gy = (one.y - DY) / float(C);
        const int c1 = floorf(gx), r1 = lroundf(gy), c2 = lroundf(gx), r2 = floorf(gy);
        const float across = hypotf(gx - c1 - .5f, gy - r1), down = hypotf(gx - c2, gy - r2 - .5f);
        const int made = across < down ? dots.play(true, r1, c1) : dots.play(false, r2, c2);
        if (made >= 0) audio::tone(dots.over() ? dots.winner() && solo() ? Tone::Lose : Tone::Win : made ? Tone::Jump : Tone::Tap);
    }
    uint32_t board = 0xD07;
    for (int r = 0; r <= dots.N; ++r) for (int c = 0; c <= dots.N; ++c) board = keyOf({board, uint32_t((c < dots.N && dots.line(true, r, c)) * 8 + (r < dots.N && dots.line(false, r, c)) * 4 + (r < dots.N && c < dots.N ? dots.box(r, c) : 0))});
    baked(board, [] {
        circuitry(0, TOP - 2, W, H - TOP + 2, YELLOW, 71);
        for (int r = 0; r < dots.N; ++r)
            for (int c = 0; c < dots.N; ++c)
                if (const int who = dots.box(r, c)) {
                    const uint32_t color = SIDE[who - 1];
                    const int x = DX + c * C, y = DY + r * C;
                    shade(x + 3, y + 3, C - 6, C - 6, mix(DARK, color, .5f), mix(DARK, color, .22f));
                    for (int k = 0; k < 8; ++k) gfx::cell(x + 4 + k, y + 4 + k, C - 8 - 2 * k, C - 8 - 2 * k, 1, mix(mix(DARK, color, .36f), color, .6f - k * .08f));
                    stamp(token(color, 13, who == 1 ? Mark::Ring : Mark::Diamond), x + C / 2, y + C / 2);
                }
        for (int r = 0; r <= dots.N; ++r)
            for (int c = 0; c <= dots.N; ++c)
                for (const bool flat : {true, false}) {
                    if ((flat ? c : r) == dots.N) continue;
                    const int x = DX + c * C, y = DY + r * C;
                    if (!dots.line(flat, r, c)) { for (int k = 12; k < C - 10; k += 6) box(flat ? x + k : x, flat ? y : y + k, flat ? 3 : 1, flat ? 1 : 3, 0x8A94C8, 170); continue; }
                    for (int k = 6; k >= 0; --k) box(flat ? x : x - k, flat ? y - k : y, flat ? C : 2 * k + 1, flat ? 2 * k + 1 : C, k ? CYAN : 0xFFFFFF, k > 1 ? 34 : k ? 230 : 255);  // a beam of light
                }
        const Sprite post = painted(530, YELLOW, 29, 29, [](Ink& k, float x, float y) {
            const float d = hexagon(x, y, 6);
            k.lay(YELLOW, .55f * halo(d, 8));
            k.lay(0x1A1804, fill(d));
            k.lay(YELLOW, line(d + 1, 2.2f));
            k.lay(0xFFFFE0, fill(sqrtf(x * x + y * y) - 2));
        });
        for (int r = 0; r <= dots.N; ++r) for (int c = 0; c <= dots.N; ++c) stamp(post, DX + c * C, DY + r * C);
    });
    header();
    sidePanels({dots.score(0), dots.score(1)}, dots.over() ? -1 : dots.turn(), dots.over() ? dots.winner() : -1, false);
}

void renewTable() { dealt = false; }

void startTable(int id)
{
    dice = core::Rng(esp_random());
    switch (id) {
        case SOLITAIRE: if (!dealt || cards.won()) deal(); dealt = true; break;  // otherwise carry on
        case MINES: mines.reset(esp_random()); played = 0; flags = false; break;
        case MERGE: merge.reset(esp_random()); break;
        case CHECKERS: checkers.clear(matches[CHECKERS].first); chosen = -1; thinking = 0; break;
        case DOTS: dots.clear(matches[DOTS].first); thinking = 0; break;
    }
}
}  // namespace games
