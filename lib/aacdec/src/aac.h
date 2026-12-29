#pragma once
#include <cstddef>
#include <cstdint>

// Sidedeck: a small door to the decoder for radio stations. It takes one ADTS frame at a time and checks its header first,
// because the decoder trusts what it is told.
class Aac {
public:
    static constexpr int BIGGEST = 2048, PCM = 4096;  // bytes of a frame; values that come out at most
    static size_t needs();                  // bytes of memory
    // How long the frame at p is, or 0 if there is none. n: at least 7
    static int frame(const uint8_t* p, size_t n);
    bool begin(void* memory);               // needs() of them, on a multiple of 8. Stays with it
    void reset() { rate_ = -1; }
    // The whole frame. pcm: PCM values, left and right in turn. Returns how many of those pairs, or 0
    int decode(const uint8_t* p, int n, int16_t* pcm, int& hertz);

private:
    void* memory_ = nullptr;
    int rate_ = -1, channels_ = 0;
    bool works_ = false;
    alignas(8) unsigned char config_[256];
    uint8_t in_[BIGGEST + 16];
};
