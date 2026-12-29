#pragma once
#include <algorithm>

// Splitting a bill. Money is counted in cents, so nothing gets lost in rounding.
namespace core {
struct Tip { long tip, total, each; };

inline long percentOf(long cents, int percent) { return (cents * percent + 50) / 100; }

// roundUp: everyone pays a whole amount, and what is over goes to the tip.
inline Tip splitBill(long bill, int percent, int people, bool roundUp)
{
    people = std::max(1, people);
    Tip t;
    t.tip = percentOf(bill, percent);
    t.total = bill + t.tip;
    const long unit = roundUp ? 100 : 1, share = unit * people;
    t.each = (t.total + share - 1) / share * unit;  // never a cent short
    if (roundUp) { t.total = t.each * people; t.tip = t.total - bill; }
    return t;
}
}  // namespace core
