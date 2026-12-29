#pragma once
#include <initializer_list>

// Dots and Boxes: draw a line, close a box to keep it and go again.
namespace core {
class Dots {
public:
    static constexpr int N = 5;  // boxes each way

    void clear(int first) { *this = Dots(); turn_ = first; }
    // across: line under dot row r, starting at dot column c. Otherwise the line going down from that dot.
    bool line(bool across, int r, int c) const { return across ? across_[r][c] : down_[r][c]; }
    int box(int r, int c) const { return box_[r][c]; }  // 0 = open, else side + 1
    int turn() const { return turn_; }
    int score(int side) const { return score_[side]; }
    bool over() const { return score_[0] + score_[1] == N * N; }
    int winner() const { return score_[0] > score_[1] ? 0 : 1; }  // N * N is odd: no draws
    int play(bool across, int r, int c)  // boxes closed, or -1 if that line can't be drawn
    {
        if (r < 0 || c < 0 || r > (across ? N : N - 1) || c > (across ? N - 1 : N) || line(across, r, c)) return -1;
        (across ? across_[r][c] : down_[r][c]) = true;
        int made = 0;
        for (const int back : {0, 1}) {
            const int br = r - (across ? back : 0), bc = c - (across ? 0 : back);
            if (br < 0 || bc < 0 || br >= N || bc >= N) continue;
            if (across_[br][bc] && across_[br + 1][bc] && down_[br][bc] && down_[br][bc + 1]) { box_[br][bc] = turn_ + 1; ++made; }
        }
        score_[turn_] += made;
        if (!made) turn_ = 1 - turn_;
        return made;
    }

private:
    bool across_[N + 1][N + 1] = {}, down_[N + 1][N + 1] = {};
    int box_[N][N] = {}, score_[2] = {}, turn_ = 0;
};
}  // namespace core
