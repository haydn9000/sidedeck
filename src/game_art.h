#pragma once
#include <functional>
#include <initializer_list>

#include "gfx.h"

// Neon pieces and boards for the games. Each piece is painted once, dot by dot with soft edges and light around it, and then stamped.
namespace games {
struct Ink {  // one dot while it is painted
    float r = 0, g = 0, b = 0, a = 0;
    void lay(uint32_t rgb, float k);  // on top of what is there; k: 0..1
};
// How much of a dot belongs to a shape, from its distance to the edge (negative inside)
float fill(float d);
float line(float d, float w);
float halo(float d, float r);  // light that fades out, r dots away
float hexagon(float x, float y, float r);  // distance to one with a flat top; r: from its middle to a flat side
float block(float x, float y, float w, float h, float round);  // and to a block, w and h from its middle

// The piece with this name and color. paint() gets x and y from its middle, and runs only the first time
const gfx::Sprite* known(int name, uint32_t color);
const gfx::Sprite& paintNew(int name, uint32_t color, int w, int h, const std::function<void(Ink&, float x, float y)>& paint);
template <class F> const gfx::Sprite& painted(int name, uint32_t color, int w, int h, F&& paint)
{
    if (const gfx::Sprite* s = known(name, color)) return *s;
    return paintNew(name, color, w, h, paint);
}
void forget();  // all of them, when another game starts

enum class Mark { Ring, Diamond, Crown };
const gfx::Sprite& token(uint32_t color, int r, Mark mark, bool bright = false);  // a chip for a board game
const gfx::Sprite& light(uint32_t color, int r);  // nothing but glow

uint32_t keyOf(std::initializer_list<uint32_t> parts);  // for gfx::baked()
void circuitry(int x, int y, int w, int h, uint32_t color, uint32_t seed);  // a dark circuit board
void rim(int x, int y, int w, int h, uint32_t color);  // a neon tube around it

void burst(float x, float y, int n, uint32_t color, float force = 150);
void drawSparks(float dt);
void noSparks();
}  // namespace games
