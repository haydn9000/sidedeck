#pragma once
#include <cstdint>

#include "synth.h"

// What the light on the back does. One RGB light, so the story is told with color and rhythm.
// Nothing here flashes more than three times a second.
namespace core {
class Glow {
public:
    enum class Look { Neon, Lamp, Siren };  // a tired neon sign; a steady light; an alert
    struct Scene {
        bool screen = true, charging = false, ringing = false, recording = false, playing = false;
        int battery = -1;      // percent
        float level = 0;       // 0..1, loudness
        uint32_t color = 0;    // of the open page; 0 = the city's own
        Look look = Look::Neon;
        int strength = 50;     // percent, from the settings
    };
    void spark(Tone t) { tone_ = t; since_ = 0; }  // every sound has a flash
    uint32_t step(const Scene& s, float dt);       // 0xRRGGBB for the light

private:
    Tone tone_ = Tone::COUNT;
    float since_ = 99, t_ = 0, beat_ = 0;
};
}  // namespace core
