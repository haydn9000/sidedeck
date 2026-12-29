#pragma once
#include <algorithm>
#include <cmath>

// Shapes as distances to their outline: below 0 is inside. Pictures made of these have smooth edges at any size.
namespace city {
inline float disc(float x, float y, float r) { return sqrtf(x * x + y * y) - r; }
inline float slab(float x, float y, float w, float h, float round)
{
    const float a = fabsf(x) - w + round, b = fabsf(y) - h + round, p = std::max(a, 0.f), q = std::max(b, 0.f);
    return sqrtf(p * p + q * q) + std::min(std::max(a, b), 0.f) - round;
}
inline float stick(float x, float y, float ax, float ay, float bx, float by, float r)
{
    const float dx = bx - ax, dy = by - ay, k = std::clamp(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
    return disc(x - ax - dx * k, y - ay - dy * k, r);
}
inline float rise(float d, float soft) { const float k = std::clamp(.5f - d / soft, 0.f, 1.f); return k * k * (3 - 2 * k); }  // 1 inside, 0 outside
}  // namespace city
