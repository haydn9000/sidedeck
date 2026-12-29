#pragma once
#include "adpcm.h"

// Sounds to sleep, read or work by. Nature is recorded (art/scape.bin, made by tools/sound/nature.py): stretches of it from
// random places flow into each other, so no loop is heard. The reactor and the hush are made up as they go.
namespace core {
class Scape {
public:
    enum Kind : uint8_t { Quiet, Rain, Waves, Wind, Fire, Reactor, Hush, COUNT };
    static constexpr int RECORDED = 4;  // the first ones
    static const char* name(int kind);
    explicit Scape(const uint8_t* file, uint32_t seed = 7) : file_(file), seed_(seed) {}
    void want(Kind k) { next_ = k; }  // the old one fades out first
    bool active() const { return next_ != Quiet || gain_ > 0; }
    void mix(float* stereo, int frames);  // adds to it, 44100 per second and an even number; peaks stay below 1

private:
    static constexpr int RATE = 44100, BLOCK = 504;  // values in a block of 256 bytes
    float noise() { seed_ = seed_ * 1664525 + 1013904223; return static_cast<int32_t>(seed_) / 2147483648.f; }
    float chance() { seed_ = seed_ * 1664525 + 1013904223; return (seed_ >> 8) / 16777216.f; }
    float recorded();  // the next value, 22050 per second
    const uint8_t* file_;
    Kind now_ = Quiet, next_ = Quiet;
    float gain_ = 0, open_ = 0, target_ = 0, last_ = 0;
    struct Side { float a = 0, b = 0, c = 0, d = 0; } side_[2];  // filters
    struct Stretch { const uint8_t* at = nullptr; int in = 0, done = 0, length = 0; Adpcm wave; } part_[2];
    int newest_ = 0;
    uint32_t seed_;
};
}  // namespace core
