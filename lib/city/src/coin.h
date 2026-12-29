#pragma once
#include <cstdint>

// A coin of dark metal with light in its grooves: the courier on one side, the city on the other.
namespace city {
// How it flies: up, over and over, two small bounces, and still again
class Toss {
public:
    void start(bool heads);                // which side it will show is settled before it leaves the hand
    bool step(float dt);                   // true each time it touches down
    bool flying() const { return at_ < LENGTH; }
    bool heads() const { return angle_ == 0 ? heads_ : showsHeads(); }
    float height() const { return height_; }  // 0..1
    float angle() const { return angle_; }    // turns of the side it began with, in radians
    float twist() const { return twist_; }    // how far its axis leans
    bool showsHeads() const;                  // the side that faces you right now
    static constexpr float UP = 1.05f, SECOND = .3f, THIRD = .16f, LENGTH = UP + SECOND + THIRD;

private:
    bool from_ = true, heads_ = true;
    int turns_ = 0;
    float at_ = LENGTH, height_ = 0, angle_ = 0, twist_ = 0;
};

class Coin {
public:
    static constexpr int SIZE = 144;                  // of its two pictures
    static constexpr int BYTES = SIZE * SIZE * 3 * 2;
    explicit Coin(int8_t* memory) : face_(memory) {}  // BYTES of it, zeroed: a blank
    bool engrave(int rows);                           // the next rows of its pictures, heads first; false when all is done
    // angle: 0 faces you, pi/2 is on its edge. twist: of the axis it turns around. shine: 0..1, where the light passes
    void draw(uint16_t* panel, int way, float cx, float cy, float r, bool heads, float angle, float twist, float shine, float light) const;

private:
    int8_t* face_;  // for each dot: slope across, slope down, and how much it glows (or its finish: negative)
    int row_ = 0;
    float above_[SIZE] = {};  // heights in the row before
};
}  // namespace city
