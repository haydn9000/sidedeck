#pragma once
#include "dots.h"
#include "fourline.h"
#include "puck.h"
#include "rally.h"
#include "rng.h"
#include "trails.h"

// The computer as the other player. It is always side 1. level: 0 easy, 1 normal, 2 hard.
namespace core {
int think(const FourLine& g, int level, Rng& rng);  // the column
struct Stroke { bool across; int r, c; };
Stroke think(const Dots& g, int level, Rng& rng);
int think(const Trails& g, int level, Rng& rng);  // -1 its left, 0 straight on, 1 its right. Ask once after every step
// These two see late and move slowly, so that they can be beaten. Call them every frame
class Goalie {
public:
    float rally(const Rally& g, int level, float dt, Rng& rng);  // where the paddle should go
    Puck::Spot puck(const Puck& g, int level, float dt, Rng& rng);

private:
    float y_ = 177, x_ = 410, miss_ = 0, since_ = 9;
    bool coming_ = false;
};
}  // namespace core
