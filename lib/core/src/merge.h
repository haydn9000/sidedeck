#pragma once
#include <cstring>

#include "rng.h"

// Neon Merge: slide everything one way, equal numbers join.
namespace core {
class Merge {
public:
    static constexpr int N = 4;
    enum class Way { Up, Right, Down, Left };

    explicit Merge(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed)
    {
        rng_ = Rng(seed);
        score_ = 0;
        back_ = false;
        for (Trip& t : trip_) t = {};
        for (auto& row : grid_) for (int& v : row) v = 0;
        add();
        add();
    }
    int at(int c, int r) const { return grid_[r][c]; }
    int score() const { return score_; }
    struct Trip { int from = -1, other = -1; };  // the places a number came from in the last slide. other: the one it joined
    const Trip& trip(int i) const { return trip_[i]; }
    bool undo()  // one step
    {
        if (!back_) return false;
        std::memcpy(grid_, before_, sizeof grid_);
        score_ = scored_;
        for (Trip& t : trip_) t = {};
        back_ = false;
        return true;
    }
    bool canUndo() const { return back_; }
    bool slide(Way w)  // false if nothing moved
    {
        bool moved = false;
        int old[N][N];
        std::memcpy(old, grid_, sizeof old);
        const int had = score_;
        Trip trips[N * N];
        for (int i = 0; i < N; ++i) {
            int line[N], out[N] = {}, n = 0;
            Trip way[N];
            bool joined = false;  // the last number put down is itself the result of joining
            for (int k = 0; k < N; ++k) line[k] = *cell(w, i, k);
            for (int k = 0; k < N; ++k) {
                const int v = line[k], place = static_cast<int>(cell(w, i, k) - grid_[0]);
                if (!v) continue;
                if (n && out[n - 1] == v && !joined) { out[n - 1] *= 2; score_ += v * 2; way[n - 1].other = place; joined = true; }
                else { way[n].from = place; out[n++] = v; joined = false; }
            }
            for (int k = 0; k < N; ++k) { moved |= line[k] != out[k]; *cell(w, i, k) = out[k]; trips[cell(w, i, k) - grid_[0]] = way[k]; }
        }
        if (moved) {
            std::memcpy(before_, old, sizeof old);
            std::memcpy(trip_, trips, sizeof trips);
            scored_ = had;
            back_ = true;
            add();
        }
        return moved;
    }
    bool over() const
    {
        for (int r = 0; r < N; ++r)
            for (int c = 0; c < N; ++c)
                if (!grid_[r][c] || (c + 1 < N && grid_[r][c] == grid_[r][c + 1]) || (r + 1 < N && grid_[r][c] == grid_[r + 1][c])) return false;
        return true;
    }

private:
    int* cell(Way w, int i, int k)  // k counts from the wall things slide towards
    {
        if (w == Way::Right || w == Way::Down) k = N - 1 - k;
        return w == Way::Left || w == Way::Right ? &grid_[i][k] : &grid_[k][i];
    }
    void add()
    {
        int free = 0;
        for (auto& row : grid_) for (const int v : row) free += !v;
        int n = rng_.below(free);
        for (auto& row : grid_) for (int& v : row) if (!v && n-- == 0) v = rng_.unit() < .9f ? 2 : 4;
    }
    Rng rng_;
    int grid_[N][N] = {}, before_[N][N] = {}, score_ = 0, scored_ = 0;
    Trip trip_[N * N];
    bool back_ = false;
};
}  // namespace core
