#include "worm.h"

namespace core {
void Worm::reset(uint32_t seed)
{
    rng_ = Rng(seed);
    body_ = {{6, ROWS / 2}, {5, ROWS / 2}, {4, ROWS / 2}};
    turns_.clear();
    dir_ = Dir::Right;
    state_ = State::Ready;
    score_ = bites_ = 0;
    wait_ = bonus_ = held_ = 0;
    feed();
}

bool Worm::on(Cell c) const { return std::find(body_.begin(), body_.end(), c) != body_.end(); }

void Worm::feed()
{
    if (!put(food_)) state_ = State::Over;  // filled the whole board
}

bool Worm::deadly(Cell c) const
{
    if (c.x < 0 || c.y < 0 || c.x >= COLS || c.y >= ROWS) return true;
    return on(c) && !(c == body_.back() && !(c == food_));  // the tail moves away in time
}

bool Worm::put(Cell& c)
{
    const int free = COLS * ROWS - static_cast<int>(body_.size());
    if (free <= 0) return false;
    int n = rng_.below(free);
    for (int y = 0; y < ROWS; ++y)
        for (int x = 0; x < COLS; ++x)
            if (!on({x, y}) && n-- == 0) { c = {x, y}; return true; }
    return false;
}

void Worm::turn(Dir d)
{
    if (state_ == State::Over) return;
    state_ = State::Running;
    const Dir from = turns_.empty() ? dir_ : turns_.back();
    if ((static_cast<int>(d) - static_cast<int>(from)) % 2 == 0 || turns_.size() >= 2) return;  // same or opposite
    turns_.push_back(d);
}

Worm::Cell Worm::next(Dir d) const
{
    Cell h = body_.front();
    h.x += d == Dir::Right ? 1 : d == Dir::Left ? -1 : 0;
    h.y += d == Dir::Down ? 1 : d == Dir::Up ? -1 : 0;
    return h;
}

float Worm::along() const { return std::min(1.f, wait_ / every()); }

bool Worm::step(float dt)
{
    if (state_ != State::Running) return false;
    wait_ += dt;
    bonus_ = std::max(0.f, bonus_ - dt);
    const float each = every();
    if (wait_ < each) return false;
    const Dir to = turns_.empty() ? dir_ : turns_.front();
    if (deadly(next(to)) && held_ < each) { held_ += dt; wait_ = each; return false; }
    held_ = 0;
    wait_ = std::min(wait_ - each, each);
    if (!turns_.empty()) { dir_ = turns_.front(); turns_.pop_front(); }
    const Cell h = next(dir_);
    const bool eat = h == food_;
    const Cell tail = body_.back();
    if (!eat) body_.pop_back();  // the tail moves away first, so following it is safe
    if (h.x < 0 || h.y < 0 || h.x >= COLS || h.y >= ROWS || on(h)) {
        if (!eat) body_.push_back(tail);
        state_ = State::Over;
        return false;
    }
    body_.push_front(h);
    if (bonus_ > 0 && h == extra_) { bonus_ = 0; score_ += EXTRA; return true; }
    if (eat) {
        ++score_;
        feed();
        if (++bites_ % 5 == 0 && bonus_ <= 0 && put(extra_) && !(extra_ == food_)) bonus_ = 7;
    }
    return eat;
}
}  // namespace core
