#include "puzzles.h"

#include <algorithm>

namespace core {
namespace {
constexpr int blockOf(int i) { return i / 27 * 3 + i % 9 / 3; }

// Fills a grid, always at the cell with the fewest choices left
struct Solver {
    uint16_t row[9] = {}, column[9] = {}, block[9] = {};
    uint8_t* grid;
    Rng* rng = nullptr;
    int found = 0, most = 1;

    explicit Solver(uint8_t* g) : grid(g) { for (int i = 0; i < 81; ++i) if (g[i]) use(i, g[i]); }
    void use(int i, int d) { row[i / 9] ^= 1 << d; column[i % 9] ^= 1 << d; block[blockOf(i)] ^= 1 << d; }
    int choices(int i) const { return ~(row[i / 9] | column[i % 9] | block[blockOf(i)]) & 0x3FE; }
    void run()
    {
        int best = -1, few = 10, open = 0;
        for (int i = 0; i < 81 && few > 1; ++i) {
            if (grid[i]) continue;
            const int c = choices(i), n = __builtin_popcount(c);
            if (n < few) { few = n; best = i; open = c; }
        }
        if (best < 0) { ++found; return; }
        const int shift = rng ? rng->below(9) : 0;
        for (int k = 0; k < 9 && found < most; ++k) {
            const int d = 1 + (k + shift) % 9;
            if (!(open >> d & 1)) continue;
            grid[best] = d;
            use(best, d);
            run();
            use(best, d);
            if (found >= most && rng) return;  // keep the full grid
            grid[best] = 0;
        }
    }
};
}  // namespace

int Sudoku::count(const uint8_t (&grid)[CELLS], int most)
{
    uint8_t copy[CELLS];
    std::copy_n(grid, CELLS, copy);
    Solver s(copy);
    s.most = most;
    s.run();
    return s.found;
}

void Sudoku::make(uint32_t seed, Level level)
{
    Rng rng(seed);
    std::fill_n(answer_, CELLS, uint8_t(0));
    Solver full(answer_);
    full.rng = &rng;
    full.run();
    std::copy_n(answer_, CELLS, value_);
    int order[CELLS];
    for (int i = 0; i < CELLS; ++i) order[i] = i;
    for (int i = CELLS - 1; i > 0; --i) std::swap(order[i], order[rng.below(i + 1)]);
    int left = CELLS;
    const int want = level == Level::Easy ? 42 : level == Level::Medium ? 34 : 27;
    for (const int i : order) {
        if (left <= want) break;
        const uint8_t was = value_[i];
        value_[i] = 0;
        if (count(value_, 2) == 1) --left;
        else value_[i] = was;
    }
    for (int i = 0; i < CELLS; ++i) { given_[i] = value_[i]; notes_[i] = 0; }
}

bool Sudoku::put(int i, int digit)
{
    if (given_[i] || solved()) return false;
    value_[i] = value_[i] == digit ? 0 : digit;
    notes_[i] = 0;
    if (!value_[i]) return true;
    for (int k = 0; k < CELLS; ++k) if (k / 9 == i / 9 || k % 9 == i % 9 || blockOf(k) == blockOf(i)) notes_[k] &= ~(1 << digit);  // no longer possible there
    return true;
}

bool Sudoku::mark(int i, int digit)
{
    if (value_[i]) return false;
    notes_[i] ^= 1 << digit;
    return true;
}

bool Sudoku::clash(int i) const
{
    if (!value_[i]) return false;
    for (int k = 0; k < CELLS; ++k) if (k != i && value_[k] == value_[i] && (k / 9 == i / 9 || k % 9 == i % 9 || blockOf(k) == blockOf(i))) return true;
    return false;
}

int Sudoku::hint(int i)
{
    if (i < 0 || value_[i] == answer_[i]) { i = 0; while (i < CELLS && value_[i] == answer_[i]) ++i; }
    if (i == CELLS) return -1;
    value_[i] = 0;
    put(i, answer_[i]);
    return i;
}

int Sudoku::missing() const { return static_cast<int>(std::count(value_, value_ + CELLS, 0)); }

bool Sudoku::solved() const
{
    for (int i = 0; i < CELLS; ++i) if (!value_[i] || clash(i)) return false;
    return true;
}

Pixels::Clue Pixels::clue(uint8_t line)
{
    Clue c{};
    for (int i = 0; i < N; ++i) {
        if (!(line >> i & 1)) continue;
        if (!i || !(line >> (i - 1) & 1)) ++c.count;
        ++c.run[c.count - 1];
    }
    return c;
}

namespace {
bool same(const Pixels::Clue& a, const Pixels::Clue& b) { return a.count == b.count && std::equal(a.run, a.run + 4, b.run); }
}  // namespace

bool Pixels::logical(const uint8_t (&rows)[N], const uint8_t (&columns)[N])
{
    uint8_t on[2][N] = {}, off[2][N] = {};  // what is certain, seen by rows and by columns
    Clue want[2][N];
    for (int i = 0; i < N; ++i) { want[0][i] = clue(rows[i]); want[1][i] = clue(columns[i]); }
    for (bool news = true; news;) {
        news = false;
        for (int way = 0; way < 2; ++way)
            for (int i = 0; i < N; ++i) {
                int always = 255, never = 255;
                for (int line = 0; line < 256; ++line) {
                    if ((line & on[way][i]) != on[way][i] || (line & off[way][i]) || !same(clue(line), want[way][i])) continue;
                    always &= line;
                    never &= ~line;
                }
                for (int k = 0; k < N; ++k) {
                    if ((always & ~on[way][i]) >> k & 1) { on[way][i] |= 1 << k; on[1 - way][k] |= 1 << i; news = true; }
                    if ((never & ~off[way][i]) >> k & 1) { off[way][i] |= 1 << k; off[1 - way][k] |= 1 << i; news = true; }
                }
            }
    }
    for (int i = 0; i < N; ++i) if ((on[0][i] | off[0][i]) != 255) return false;
    return true;
}

void Pixels::make(uint32_t seed)
{
    Rng rng(seed);
    do {
        int lit = 0;
        std::fill_n(columns_, N, uint8_t(0));
        for (int r = 0; r < N; ++r) {
            rows_[r] = 0;
            for (int c = 0; c < N / 2; ++c) if (rng.unit() < (c == 0 ? .42f : .66f)) rows_[r] |= 1 << c | 1 << (N - 1 - c);  // the same on both sides
            lit += __builtin_popcount(rows_[r]);
            for (int c = 0; c < N; ++c) columns_[c] |= (rows_[r] >> c & 1) << r;
        }
        if (lit < 26 || lit > 46) continue;
        if (std::any_of(rows_, rows_ + N, [](uint8_t l) { return !l; }) || std::any_of(columns_, columns_ + N, [](uint8_t l) { return !l; })) continue;
        if (logical(rows_, columns_)) break;
    } while (true);
    for (auto& row : mark_) std::fill_n(row, N, Empty);
}

bool Pixels::rowDone(int r) const
{
    int line = 0;
    for (int c = 0; c < N; ++c) line |= (mark_[r][c] == Lit) << c;
    return same(clue(line), clue(rows_[r]));
}

bool Pixels::columnDone(int c) const
{
    int line = 0;
    for (int r = 0; r < N; ++r) line |= (mark_[r][c] == Lit) << r;
    return same(clue(line), clue(columns_[c]));
}

bool Pixels::solved() const
{
    for (int i = 0; i < N; ++i) if (!rowDone(i) || !columnDone(i)) return false;
    return true;
}

namespace {
constexpr int DC[] = {0, 1, 0, -1}, DR[] = {-1, 0, 1, 0};  // up, right, down, left
int beside(int i, int side)
{
    const int c = i % Circuit::COLS + DC[side], r = i / Circuit::COLS + DR[side];
    return c < 0 || c >= Circuit::COLS || r < 0 || r >= Circuit::ROWS ? -1 : r * Circuit::COLS + c;
}
}  // namespace

void Circuit::make(uint32_t seed)
{
    Rng rng(seed);
    std::fill_n(wire_, CELLS, uint8_t(0));
    source_ = ROWS / 2 * COLS + COLS / 2;
    // Grows from the source, until every cell hangs on it. No crossings of four: turning those does nothing
    int grown[CELLS] = {source_}, n = 1;
    while (n < CELLS) {
        const int from = grown[rng.below(4) ? std::max(0, n - 1 - rng.below(4)) : rng.below(n)], side = rng.below(4), to = beside(from, side);
        if (to < 0 || wire_[to] || to == source_ || __builtin_popcount(wire_[from]) >= 3) continue;
        wire_[from] |= 1 << side;
        wire_[to] |= 1 << (side + 2) % 4;
        grown[n++] = to;
    }
    do for (uint8_t& w : wire_) for (int k = rng.below(4); k; --k) w = quarter(w);
    while (flow(), lit() > CELLS / 2);
    turns_ = 0;
}

void Circuit::flow()
{
    std::fill_n(live_, CELLS, false);
    int todo[CELLS] = {source_}, n = 1;
    live_[source_] = true;
    while (n) {
        const int i = todo[--n];
        for (int side = 0; side < 4; ++side) {
            const int to = beside(i, side);
            if (to < 0 || live_[to] || !(wire_[i] >> side & 1) || !(wire_[to] >> (side + 2) % 4 & 1)) continue;
            live_[to] = true;
            todo[n++] = to;
        }
    }
}

int Circuit::lit() const { return static_cast<int>(std::count(live_, live_ + CELLS, true)); }

void Blackout::press(int i)
{
    const int c = i % N, r = i / N;
    lamps_ ^= 1u << i;
    if (c) lamps_ ^= 1u << (i - 1);
    if (c < N - 1) lamps_ ^= 1u << (i + 1);
    if (r) lamps_ ^= 1u << (i - N);
    if (r < N - 1) lamps_ ^= 1u << (i + N);
}

void Blackout::make(uint32_t seed, int level)
{
    Rng rng(seed);
    level_ = level;
    moves_ = 0;
    const int most = std::min(15, 2 + level);
    do {
        lamps_ = 0;
        uint32_t used = 0;
        for (int n = 0; n < most;) { const int i = rng.below(N * N); if (used >> i & 1) continue; used |= 1u << i; press(i); ++n; }
    } while (!lamps_);
}
}  // namespace core
