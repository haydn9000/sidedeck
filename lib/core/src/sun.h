#pragma once
#include <algorithm>
#include <cmath>

// When the sun rises and sets, worked out from the place and the date, so it needs no internet.
namespace core {
struct Sun { int rise = 7 * 60, set = 18 * 60; };  // minutes after midnight, local time. Equal: it stays dark. 0 and 1440: it stays light

// The formulas of NOAA's solar calculator, right to a few minutes. day: 0 = January 1. offset: of local time, minutes
inline Sun sunOf(float lat, float lon, int day, int offset)
{
    constexpr float PI_ = 3.14159265f;
    const float g = 2 * PI_ / 365 * day, la = lat * PI_ / 180;
    const float late = 229.18f * (.000075f + .001868f * cosf(g) - .032077f * sinf(g) - .014615f * cosf(2 * g) - .040849f * sinf(2 * g));  // minutes the sun is ahead of the clock
    const float high = .006918f - .399912f * cosf(g) + .070257f * sinf(g) - .006758f * cosf(2 * g) + .000907f * sinf(2 * g) - .002697f * cosf(3 * g) + .00148f * sinf(3 * g);
    const float c = cosf(90.833f * PI_ / 180) / (cosf(la) * cosf(high)) - tanf(la) * tanf(high);
    if (!(c < 1)) return {720, 720};
    if (c <= -1) return {0, 1440};
    const float half = acosf(c) * 180 / PI_ * 4, noon = 720 - 4 * lon - late + offset;
    auto day24 = [](float m) { return (static_cast<int>(lroundf(m)) % 1440 + 1440) % 1440; };
    return {day24(noon - half), day24(noon + half)};
}

// The hour of a day on which the sun rises at 7 and sets at 18.7: the pictures and colors of the city are made for that one.
// It is dark (20) 35 minutes after sunset, when daylight is gone for the eye.
inline float skyHour(int minutes, Sun s)
{
    if (s.rise == s.set) return 0;
    if (s.rise == 0 && s.set == 1440) return 12;
    if (s.rise < 40 || s.set > 1400 || s.set - s.rise < 125) return minutes / 60.f;  // near the poles
    const float at[] = {0, s.rise - 35.f, s.rise + 0.f, s.rise + 60.f, s.set - 60.f, s.set + 0.f, s.set + 35.f, 1440};
    static constexpr float HOUR[] = {0, 5.5f, 7, 8, 17.5f, 18.7f, 20, 24};
    int i = 0;
    while (i < 6 && minutes >= at[i + 1]) ++i;
    return HOUR[i] + (HOUR[i + 1] - HOUR[i]) * (minutes - at[i]) / (at[i + 1] - at[i]);
}
}  // namespace core
