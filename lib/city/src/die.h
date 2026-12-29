#pragma once
#include <cstdint>

// Dice of dark glass with neon edges, and lights for pips. They are thrown in, tumble, bounce and settle.
namespace city {
struct Pose { float of[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; };  // rows: right, down, and towards you

class Throw {
public:
    void start(int value, uint32_t seed, float late);  // what it shows is settled before it leaves the hand. late: seconds
    bool step(float dt);                               // true each time it touches the table
    bool moving() const { return at_ < LENGTH; }
    bool seen() const { return at_ > 0; }
    int value() const { return value_; }
    float height() const { return height_; }  // 0..1
    float left() const;                       // 1..0: how much of its way over the table is still to go
    float side() const { return side_; }      // -1..1: where it comes from
    Pose pose(float sway = 0) const;
    static constexpr float LENGTH = 1.15f;

private:
    int value_ = 1;
    float at_ = LENGTH, height_ = 0, side_ = 0, askew_ = 0, axis_[3] = {1, 0, 0};
};

class Die {
public:
    static constexpr int SIZE = 112, BYTES = SIZE * SIZE * 6;
    explicit Die(uint8_t* memory) : face_(memory) {}  // BYTES of it, zeroed
    bool engrave(int rows);                           // the next rows of its faces; false when all is done
    void draw(uint16_t* panel, int way, float cx, float cy, float half, const Pose& p, uint32_t color, float flare) const;  // half: of its width. flare: 0..1
    static int shows(const Pose& p);                  // the face that looks at you most

private:
    uint8_t* face_;  // how much each dot glows: glass, then neon, then white
    int row_ = 0;
};
}  // namespace city
