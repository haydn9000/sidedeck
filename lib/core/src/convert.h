#pragma once
#include <cmath>
#include <cstdio>

// Units: everything is counted in the first one of its kind.
namespace core {
struct Unit { const char *name, *full; double each, zero; };  // value * each + zero
struct Quantity { const char* name; int count; Unit unit[8]; int from, to; };
constexpr Quantity QUANTITY[] = {
    {"Length", 8, {{"m", "meters", 1, 0}, {"cm", "centimeters", .01, 0}, {"mm", "millimeters", .001, 0}, {"km", "kilometers", 1000, 0}, {"in", "inches", .0254, 0}, {"ft", "feet", .3048, 0}, {"yd", "yards", .9144, 0}, {"mi", "miles", 1609.344, 0}}, 4, 1},
    {"Weight", 5, {{"kg", "kilograms", 1, 0}, {"g", "grams", .001, 0}, {"lb", "pounds", .45359237, 0}, {"oz", "ounces", .028349523125, 0}, {"st", "stones", 6.35029318, 0}}, 2, 0},
    {"Heat", 3, {{"\xC2\xB0""C", "Celsius", 1, 0}, {"\xC2\xB0""F", "Fahrenheit", 5 / 9., -160 / 9.}, {"K", "kelvins", 1, -273.15}}, 1, 0},
    {"Liquid", 8, {{"ml", "milliliters", 1, 0}, {"l", "liters", 1000, 0}, {"tsp", "US teaspoons", 4.92892159375, 0}, {"tbsp", "US tablespoons", 14.78676478125, 0}, {"cup", "US cups", 236.5882365, 0}, {"fl oz", "US fluid ounces", 29.5735295625, 0}, {"pt", "US pints", 473.176473, 0}, {"gal", "US gallons", 3785.411784, 0}}, 4, 0},
    {"Speed", 4, {{"km/h", "", 1, 0}, {"mph", "miles per hour", 1.609344, 0}, {"m/s", "meters per second", 3.6, 0}, {"kn", "knots", 1.852, 0}}, 1, 0},
    {"Area", 6, {{"m\xC2\xB2", "square meters", 1, 0}, {"ft\xC2\xB2", "square feet", .09290304, 0}, {"ha", "hectares", 10000, 0}, {"ac", "acres", 4046.8564224, 0}, {"km\xC2\xB2", "", 1e6, 0}, {"mi\xC2\xB2", "square miles", 2589988.110336, 0}}, 1, 0},
};
constexpr int QUANTITIES = sizeof QUANTITY / sizeof *QUANTITY;

inline double convert(const Quantity& q, int from, int to, double v) { return (v * q.unit[from].each + q.unit[from].zero - q.unit[to].zero) / q.unit[to].each; }

inline void neat(char* out, size_t n, double v)  // six digits that matter, no empty zeros
{
    if (fabs(v) < 1e-9) v = 0;
    snprintf(out, n, fabs(v) >= 1e6 && fabs(v) < 1e10 ? "%.0f" : "%.6g", v);
}
}  // namespace core
