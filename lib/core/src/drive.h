#pragma once
#include "rng.h"

// Neon Drive: a night road with three lanes and traffic. Passing close by scores extra, more for several in a row. Three hits end it. Units: metres and seconds.
namespace core {
class Drive {
public:
    static constexpr int CARS = 14;
    static constexpr int SHIELDS = 3, CELLS = 5;  // CELLS: how many make a shield
    static constexpr float SIDEWAYS = 2.1f;
    static constexpr float LANE = .62f, FAR = 220, CAR = .24f, LENGTH = 4.5f;  // x is -1..1 over the road; CAR: half a car
    struct Thing { float x = 0, z = -99; int kind = -1; bool passed = false; };   // z: how far ahead. kind: 0..2 traffic, 3 an energy cell, -1 nothing
    struct Events { bool cell = false, close = false, crash = false, shield = false; };  // crash: a hit. shield: enough cells for one more

    explicit Drive(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed);
    void steer(float x) { want_ = x < -.76f ? -.76f : x > .76f ? .76f : x; }  // on the road
    Events step(float dt);
    bool over() const { return over_; }
    float x() const { return x_; }
    float heading() const { return side_ / SIDEWAYS; }  // -1..1: how far the nose points aside
    int shields() const { return shields_; }
    int cells() const { return cells_; }  // towards the next shield
    int combo() const { return combo_; }  // close ones in a row
    bool safe() const { return safe_ > 0; }  // just hit
    float speed() const { return speed_; }
    float distance() const { return distance_; }
    int score() const { return static_cast<int>(distance_ / 10) + bonus_; }
    const Thing& thing(int i) const { return things_[i]; }

private:
    void put(float x, int kind);
    Rng rng_;
    Thing things_[CARS];
    float x_ = 0, want_ = 0, speed_ = 0, distance_ = 0, row_ = 0, side_ = 0, safe_ = 0, since_ = 0;
    int bonus_ = 0, free_ = 1, shields_ = SHIELDS, cells_ = 0, combo_ = 0;
    bool over_ = false;
};
}  // namespace core
