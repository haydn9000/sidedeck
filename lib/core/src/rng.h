#pragma once
#include <cstdint>

namespace core {
// Small random numbers that repeat for the same seed, so games can be tested.
class Rng {
public:
    explicit Rng(uint32_t seed = 1) : s_(seed ? seed : 1) {}
    float unit()  // 0..1
    {
        s_ ^= s_ << 13; s_ ^= s_ >> 17; s_ ^= s_ << 5;
        return (s_ & 0xFFFF) / 65536.f;
    }
    int below(int n) { return static_cast<int>(unit() * n); }

private:
    uint32_t s_;
};
}  // namespace core
