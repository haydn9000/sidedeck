#include "trails.h"

#include <algorithm>
#include <cstring>

namespace core {
void Trails::reset()
{
    score_[0] = score_[1] = 0;
    start();
}

void Trails::start()
{
    std::memset(grid_, 0, sizeof grid_);
    head_[0] = {8, ROWS / 2};
    head_[1] = {COLS - 9, ROWS / 2};
    dir_[0] = next_[0] = 1;
    dir_[1] = next_[1] = 3;
    grid_[head_[0].y][head_[0].x] = 1;
    grid_[head_[1].y][head_[1].x] = 2;
    state_ = State::Ready;
    lost_ = 0;
    wait_ = 2;
    move_ = time_ = 0;
}

void Trails::turn(int side, int way)
{
    if (state_ == State::Running) next_[side] = (dir_[side] + way + 4) % 4;  // one turn per square, so no turning back
}

bool Trails::step(float dt)
{
    if (state_ == State::Over) return false;
    if (state_ != State::Running) {
        if ((wait_ -= dt) > 0) return false;
        if (state_ == State::Crashed) start();
        else state_ = State::Running;
        return false;
    }
    time_ += dt;
    move_ += dt * std::min(26.f, 13 + time_ * .4f);
    for (; move_ >= 1; move_ -= 1) {
        static constexpr int DX[] = {0, 1, 0, -1}, DY[] = {-1, 0, 1, 0};
        for (int s = 0; s < 2; ++s) {
            dir_[s] = next_[s];
            head_[s].x += DX[dir_[s]];
            head_[s].y += DY[dir_[s]];
        }
        for (int s = 0; s < 2; ++s) {
            const Cell h = head_[s];
            if (h.x < 0 || h.y < 0 || h.x >= COLS || h.y >= ROWS || grid_[h.y][h.x]) lost_ |= 1 << s;
        }
        if (head_[0].x == head_[1].x && head_[0].y == head_[1].y) lost_ = 3;
        for (int s = 0; s < 2; ++s)
            if (!(lost_ & (1 << s))) grid_[head_[s].y][head_[s].x] = s + 1;
        if (!lost_) continue;
        if (lost_ != 3) ++score_[lost_ == 1 ? 1 : 0];  // both crashed: nobody scores
        state_ = std::max(score_[0], score_[1]) >= WIN ? State::Over : State::Crashed;
        wait_ = 1.8f;
        return true;
    }
    return false;
}
}  // namespace core
