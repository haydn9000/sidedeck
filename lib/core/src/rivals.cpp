#include "rivals.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace core {
namespace {
constexpr int MIDDLE_FIRST[] = {3, 2, 4, 1, 5, 0, 6};

// Every row of four places: more of one color and none of the other is good
int worth(const FourLine& g, int me)
{
    static constexpr int VALUE[] = {0, 1, 6, 28, 0};
    int v = 0;
    for (int r = 0; r < g.ROWS; ++r) for (int c = 0; c < g.COLS; ++c) for (const auto& d : {std::pair{1, 0}, std::pair{0, 1}, std::pair{1, 1}, std::pair{1, -1}}) {
        const int c3 = c + d.first * 3, r3 = r + d.second * 3;
        if (c3 >= g.COLS || r3 < 0 || r3 >= g.ROWS) continue;
        int n[3] = {};
        for (int i = 0; i < 4; ++i) ++n[g.at(c + d.first * i, r + d.second * i)];
        if (!n[2 - me]) v += VALUE[n[me + 1]];
        else if (!n[me + 1]) v -= VALUE[n[2 - me]];
    }
    return v;
}

int search(const FourLine& g, int depth, int low, int high)  // for whoever's turn it is
{
    if (g.over()) return 0;
    if (!depth) return worth(g, g.turn());
    for (const int c : MIDDLE_FIRST) {
        FourLine next = g;
        if (next.drop(c) < 0) continue;
        const int v = next.winner() >= 0 ? 10000 + depth : -search(next, depth - 1, -high, -low);
        low = std::max(low, v);
        if (low >= high) break;
    }
    return low;
}
}  // namespace

int think(const FourLine& g, int level, Rng& rng)
{
    const int depth = level == 0 ? 1 : level == 1 ? 3 : 5;
    int best = -100000, move = -1;
    for (const int c : MIDDLE_FIRST) {
        FourLine next = g;
        if (next.drop(c) < 0) continue;
        int v = next.winner() >= 0 ? 20000 : -search(next, depth - 1, -20000, 20000);
        if (level == 0 && v < 9000) v += rng.below(60);  // it overlooks things, but not its own four
        else v = v * 4 + rng.below(4);
        if (v > best) { best = v; move = c; }
    }
    return move;
}

namespace {
int sides(const Dots& g, int r, int c) { return g.line(true, r, c) + g.line(true, r + 1, c) + g.line(false, r, c) + g.line(false, r, c + 1); }
// How many boxes the other side can take in one go after this
int gift(Dots g)
{
    int n = 0;
    for (bool more = true; more;) {
        more = false;
        for (int r = 0; r < g.N && !more; ++r) for (int c = 0; c < g.N && !more; ++c) {
            if (g.box(r, c) || sides(g, r, c) != 3) continue;
            more = true;
            for (const int i : {0, 1}) { if (!g.line(true, r + i, c)) { n += g.play(true, r + i, c); break; } if (!g.line(false, r, c + i)) { n += g.play(false, r, c + i); break; } }
        }
    }
    return n;
}
}  // namespace

Stroke think(const Dots& g, int level, Rng& rng)
{
    Stroke best{true, 0, 0};
    int top = -1000000;
    for (const bool across : {true, false}) for (int r = 0; r <= g.N; ++r) for (int c = 0; c <= g.N; ++c) {
        Dots next = g;
        const int made = next.play(across, r, c);
        if (made < 0) continue;
        // Take what is there; otherwise give away as little as possible
        int v = made * 100;
        if (!made && (level || rng.unit() < .5f)) v -= gift(next) * (level > 1 ? 40 : 15) + 1;
        v = v * 8 + rng.below(level > 1 ? 8 : 90);
        if (v > top) { top = v; best = {across, r, c}; }
    }
    return best;
}

int think(const Trails& g, int level, Rng& rng)
{
    static constexpr int DX[] = {0, 1, 0, -1}, DY[] = {-1, 0, 1, 0};
    const auto h = g.head(1);
    auto free = [&](int x, int y) { return x >= 0 && y >= 0 && x < g.COLS && y < g.ROWS && !g.at(x, y); };
    auto run = [&](int d, int most) { int n = 0; for (int x = h.x + DX[d], y = h.y + DY[d]; n < most && free(x, y); x += DX[d], y += DY[d]) ++n; return n; };
    // How much room a way leads to
    auto room = [&](int d, int most) {
        std::vector<bool> seen(Trails::ROWS * Trails::COLS);  // not kept: fast memory is scarce
        std::vector<uint16_t> line(seen.size());
        int n = 0, at = 0;
        auto add = [&](int x, int y) { if (free(x, y) && !seen[y * g.COLS + x]) { seen[y * g.COLS + x] = true; line[n++] = y * g.COLS + x; } };
        add(h.x + DX[d], h.y + DY[d]);
        for (; at < n && n < most; ++at) for (int k = 0; k < 4; ++k) add(line[at] % g.COLS + DX[k], line[at] / g.COLS + DY[k]);
        return n;
    };
    const int now = g.way(1), ahead = run(now, 40), look = level == 0 ? 3 : level == 1 ? 5 : 8;
    const auto you = g.head(0);
    const bool bored = rng.unit() < (level == 2 ? .03f : .015f);
    if (ahead > look && !bored) return 0;
    int best = 0, top = -1;
    for (const int turn : {0, -1, 1}) {
        const int d = (now + turn + 4) % 4, straight = run(d, 40);
        if (!straight) continue;
        int v = level == 0 ? straight * 10 : room(d, level == 1 ? 260 : 2100) * 10 + straight;
        if (level == 2) v += (you.x - h.x) * DX[d] + (you.y - h.y) * DY[d] > 0 ? 40 : 0;  // it comes for you
        if (!turn && bored) v = v * 9 / 10;
        if (v > top) { top = v; best = turn; }
    }
    return best;
}

float Goalie::rally(const Rally& g, int level, float dt, Rng& rng)
{
    const bool coming = g.toward() == 1 && g.x() > (level == 0 ? 300 : level == 1 ? 230 : 130);
    if (coming && !coming_) miss_ = (rng.unit() - .5f) * (level == 0 ? 150 : level == 1 ? 104 : 93);  // where on the paddle it wants the ball, or beside it
    coming_ = coming;
    const float want = coming ? g.y() + miss_ : (Rally::TOP + Rally::BOTTOM) / 2.f, most = (level == 0 ? 170 : level == 1 ? 230 : 320) * dt;
    return y_ += std::clamp(want - y_, -most, most);
}

Puck::Spot Goalie::puck(const Puck& g, int level, float dt, Rng& rng)
{
    const auto p = g.puck();
    const auto me = g.mallet(1);
    if ((since_ += dt) > 1) { since_ = 0; miss_ = (rng.unit() - .5f) * (level == 0 ? 120 : level == 1 ? 80 : 24); }
    float x = Puck::W - 62, y = Puck::MIDDLE + (p.y - Puck::MIDDLE) * .55f;  // in front of the goal
    const bool mine = p.x > Puck::W / 2 - 4;
    if (mine && p.x < me.x - 4) { x = p.x - 20; y = p.y + miss_ * .5f; }       // go and hit it
    else if (mine) { x = p.x + 60; y = p.y + (p.y < Puck::MIDDLE ? 50 : -50); }  // it is behind: around it, not into the own goal
    const bool lunge = mine && p.x < me.x && std::hypot(p.x - me.x, p.y - me.y) < 85;
    const float fast = (level == 0 ? 55 : level == 1 ? 110 : 280) * (lunge ? 1.6f : 1) * dt, dx = x - x_, dy = y - y_, d = std::hypot(dx, dy), k = d > fast ? fast / d : 1;
    x_ = std::clamp(x_ + dx * k, Puck::W / 2 + Puck::MALLET, Puck::W - Puck::MALLET);
    y_ += dy * k;
    return {x_, y_};
}
}  // namespace core
