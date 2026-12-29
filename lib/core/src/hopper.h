#pragma once
#include <cstdint>
#include <deque>

// Roof Hopper: a run across rooftops. A tap jumps, a second one in the air fires the rocket boots, once per jump. Chips on the way are worth ten. Units are hi-res pixels.
namespace core {
class Hopper {
public:
    struct Roof { float x, y, w; };
    struct Chip { float x, y; bool taken; };
    static constexpr float PLAYER_X = 92;
    enum class State { Ready, Running, Over };

    explicit Hopper(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed);
    void tap();            // start, jump, or boost
    void step(float dt);
    State state() const { return state_; }
    int score() const { return static_cast<int>(dist_ / 20) + chips_ * 10; }
    int chips() const { return chips_; }
    const std::deque<Chip>& onTheWay() const { return way_; }
    float distance() const { return dist_; }
    float y() const { return y_; }
    float falling() const { return v_; }  // speed, down is positive
    bool airborne() const { return air_; }
    bool boosted() const { return boosted_; }  // in this jump
    float speed() const;
    const std::deque<Roof>& roofs() const { return roofs_; }

private:
    float rnd();
    void grow();
    const Roof* under() const;
    std::deque<Roof> roofs_;
    std::deque<Chip> way_;
    int chips_ = 0;
    float early_ = 9, ledge_ = 9;  // since a tap that came too early, and since it ran off an edge
    State state_ = State::Ready;
    uint32_t rng_ = 1;
    float dist_ = 0, y_ = 230, v_ = 0;
    bool air_ = false, boosted_ = false;
};
}  // namespace core
