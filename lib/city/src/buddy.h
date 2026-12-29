#pragma once
#include <cstdint>

// The one who lives here: a cyborg crab with armor, gears and pistons, or a courier in a yellow raincoat with cat ears.
// Their parts are pictures, joined and moved here: legs that step, a body that squashes and stretches,
// and a head, eyes or claws that swing behind.
namespace city {
struct Pen;
class Buddy {
public:
    enum class Kind : uint8_t { Crab, Courier };
    static inline Kind kind = Kind::Crab;  // the same one everywhere

    enum class Act : uint8_t { Idle, Walk, Run, Air, Cheer, Dance, Sleep, Alert, Sad };
    // dir: where it goes, -1..1, 0 faces you. vy: falling speed in dots per second, for Air. moved: dots walked, so that no boot slides
    void step(float dt, Act act, float dir = 0, float vy = 0, float moved = 0);
    bool footfall() const { return foot_; }  // a boot touched the ground in the last step
    // x, y: between the boots. size: width of its body in dots
    void draw(const Pen& pen, float x, float y, float size, const uint8_t* sprites, bool mirror = false) const;
    void draw(uint16_t* panel, int way, float x, float y, float size, const uint8_t* sprites) const;  // in screen coordinates

private:
    void drawCourier(const Pen& pen, float x, float y, float size, const uint8_t* sprites, bool mirror) const;
    void drawCrab(const Pen& pen, float x, float y, float size, const uint8_t* sprites, bool mirror) const;
    struct Foot { float x, y, pitch; };
    Foot feet_[2] = {{-6, 0, 0}, {6, 0, 0}};
    Act act_ = Act::Idle;
    float t_ = 0, phase_ = 0, face_ = 0, body_ = 0, up_ = 0, side_ = 0, lean_ = 0, squash_ = 0, squashV_ = 0, aerial_ = 0, aerialV_ = 0, fall_ = 0;
    bool foot_ = false;
};
}  // namespace city
