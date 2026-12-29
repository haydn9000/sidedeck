#pragma once
#include "adpcm.h"

// What the device says, unpacked from art/voice.bin. tools/sound/voice.py makes that file and explains it.
namespace core {
enum class Line { StartUp, StartUpPlain, TimesUp, WakeUp, GetReady, Go, Rest, LastRound, WorkoutDone, Three, Two, One, Focus, Break, FocusDone, BreatheIn, Hold, BreatheOut, WellDone, BatteryLow, GoingDark, NewRecord, Heads, Tails, Attack,
                  VoiceOn, Connected, Disconnected, COUNT };  // StartUpPlain: without words

class Speech {
public:
    static constexpr int RATE = 22050;
    explicit Speech(const uint8_t* file) : file_(file) {}
    void start(Line l);
    void stop() { left_ = 0; }
    bool playing() const { return left_ > 0; }
    void mix(float* stereo, int frames, float gain);  // adds to it, at twice RATE

private:
    float next();
    const uint8_t *file_, *at_ = nullptr;
    uint32_t left_ = 0;
    Adpcm wave_;
    bool high_ = false;
    float last_ = 0;
};
}  // namespace core
