#pragma once
#include <cstdint>

// The device's voice: detuned saws, FM bells and digital noise through a closing filter, with an echo.
namespace core {
enum class Tone { Tap, Jump, Land, Lose, Chime, Ring, Win, Alert, Boot, Off, Plug, Unplug, Pad0, Pad1, Pad2, Pad3, Pad4, Pad5, Coin, COUNT };

class Synth {
public:
    static constexpr int RATE = 44100, ECHO = RATE * 13 / 100;
    explicit Synth(float* echo) : echo_(echo) {}  // ECHO floats, zeroed; may be null
    void start(Tone t);
    bool playing() const { return tune_ >= 0; }          // the notes themselves
    bool active() const { return tune_ >= 0 || tail_ > 0; }  // or their echo
    void mix(float* stereo, int frames);                 // adds to it

private:
    static constexpr int VOICES = 32;
    struct State { float phase, second, low, lower; } state_[VOICES] = {};
    float* echo_;
    int tune_ = -1, tail_ = 0, at_ = 0;
    uint32_t pos_ = 0, noise_ = 1;
    float last_ = 0, smooth_ = 0;
};
}  // namespace core
