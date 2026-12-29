#include "synth.h"

#include <algorithm>
#include <cmath>

namespace core {
namespace {
enum Wave : uint8_t { Saw, Pulse, Fm, Noise };
// Starts at `at`, slides from one pitch to another while the filter moves from `open` to `shut`
struct Voice { float at, from, to, len, vol; Wave wave; float open, shut; };

constexpr float A2 = 110, C3 = 130.8f, E3 = 164.8f, F3 = 174.6f, G3 = 196, A3 = 220, C4 = 261.6f, E4 = 329.6f, G4 = 392, A4 = 440, B4 = 493.9f, C5 = 523.3f, E5 = 659.3f,
                G5 = 784, A5 = 880, B5 = 987.8f, E6 = 1318.5f, A6 = 1760;

constexpr Voice TAP[] = {{0, A5, A5, .05f, .16f, Fm, 9000, 2000}, {0, 6000, 6000, .008f, .08f, Noise, 9000, 9000}};
constexpr Voice JUMP[] = {{0, A3, A5, .13f, .3f, Saw, 900, 6000}, {.02f, A4, A6, .1f, .07f, Pulse, 5000, 5000}};
constexpr Voice LAND[] = {{0, 300, 90, .11f, .5f, Fm, 3000, 500}, {0, 3000, 900, .05f, .16f, Noise, 4000, 800}};
constexpr Voice LOSE[] = {{0, A4, 58, .8f, .36f, Saw, 5000, 300}, {0, 9000, 400, .18f, .2f, Noise, 7000, 1000}, {.3f, 900, 200, .12f, .12f, Noise, 4000, 1000}, {.5f, E3, 60, .4f, .16f, Pulse, 2000, 300}};
constexpr Voice CHIME[] = {{0, E5, E5, .22f, .24f, Fm, 8000, 2500}, {.09f, B5, B5, .5f, .26f, Fm, 9000, 2000}, {.09f, E4, E4, .35f, .12f, Saw, 3000, 500}};
constexpr Voice WIN[] = {{0, A4, A4, .14f, .26f, Saw, 5000, 1500}, {.1f, C5, C5, .14f, .26f, Saw, 5000, 1500}, {.2f, E5, E5, .14f, .26f, Saw, 6000, 1500}, {.3f, G5, G5, .14f, .26f, Saw, 6000, 1500},
                         {.4f, A5, A5, .9f, .24f, Saw, 7000, 700}, {.4f, E5, E5, .9f, .16f, Saw, 6000, 700}, {.4f, A3, A3, .9f, .22f, Saw, 3000, 300}, {.4f, A6, A6, .7f, .14f, Fm, 9000, 2000}, {.4f, 9000, 2000, .3f, .07f, Noise, 9000, 1500}};
constexpr Voice ALERT[] = {{0, E5, B5, .2f, .3f, Pulse, 5000, 3000}, {.25f, E5, B5, .2f, .3f, Pulse, 5000, 3000}, {.5f, E5, B5, .2f, .3f, Pulse, 5000, 3000}, {0, A2, A2, .75f, .3f, Saw, 1800, 900}};
constexpr Voice OFF[] = {{0, A3, 40, 1.1f, .42f, Saw, 4000, 150}, {0, A4, 80, .9f, .16f, Pulse, 3000, 200}, {.05f, B5, B5, .2f, .12f, Fm, 8000, 2000}, {.2f, E5, E5, .3f, .12f, Fm, 8000, 1500}, {.9f, 5000, 1000, .06f, .1f, Noise, 6000, 1000}};
constexpr Voice PLUG[] = {{0, 9000, 5000, .05f, .18f, Noise, 9000, 4000}, {.03f, A2, A4, .3f, .34f, Saw, 500, 5000}, {.28f, A5, A5, .16f, .2f, Fm, 9000, 3000}, {.38f, E6, E6, .5f, .2f, Fm, 9000, 2500}};
constexpr Voice UNPLUG[] = {{0, 7000, 2000, .04f, .16f, Noise, 9000, 2000}, {.02f, A4, A2, .28f, .32f, Saw, 4500, 400}, {.1f, E5, E5, .2f, .14f, Fm, 6000, 1500}};
// The six pads of Echo: a voice of its own for each
#define PAD(name, f) constexpr Voice name[] = {{0, f, f, .34f, .3f, Fm, 7000, 1500}, {0, f / 2, f / 2, .3f, .2f, Saw, 2600, 500}}
PAD(PAD0, C4); PAD(PAD1, E4 * .944f); PAD(PAD2, G4); PAD(PAD3, 466.2f); PAD(PAD4, C5); PAD(PAD5, G5);
#undef PAD
// A thumb, and metal that rings: three tones that do not fit together, as in a real coin
constexpr Voice COIN[] = {{0, 5000, 2500, .02f, .2f, Noise, 9000, 5000}, {0, 2093, 2089, .75f, .2f, Fm, 9000, 4000}, {0, 3372, 3368, .5f, .13f, Fm, 9500, 5000}, {.01f, 5210, 5200, .28f, .08f, Fm, 9900, 6000}, {0, A3, A5, .16f, .1f, Saw, 600, 3500}};
// The alarm: a bass line and a climbing arpeggio, two bars that repeat
constexpr Voice RING[] = {{0, A2, A2, .28f, .5f, Saw, 3500, 500}, {.3f, A2, A2, .28f, .45f, Saw, 3500, 500}, {.6f, C3, C3, .28f, .5f, Saw, 3500, 500}, {.9f, G3, G3, .28f, .45f, Saw, 3500, 500},
                          {1.2f, F3, F3, .28f, .5f, Saw, 4000, 500}, {1.5f, F3, F3, .28f, .45f, Saw, 4000, 500}, {1.8f, G3, G3, .28f, .5f, Saw, 4000, 500}, {2.1f, E3, E3, .28f, .5f, Saw, 4500, 500},
                          {0, A4, A4, .2f, .3f, Fm, 8000, 2500}, {.15f, C5, C5, .2f, .3f, Fm, 8000, 2500}, {.3f, E5, E5, .2f, .3f, Fm, 8000, 2500}, {.45f, A5, A5, .3f, .34f, Fm, 9000, 2500},
                          {.75f, G5, G5, .2f, .3f, Fm, 8000, 2500}, {.9f, E5, E5, .3f, .3f, Fm, 8000, 2500}, {1.2f, C5, C5, .2f, .3f, Fm, 8000, 2500}, {1.35f, E5, E5, .2f, .3f, Fm, 8000, 2500},
                          {1.5f, A5, A5, .2f, .34f, Fm, 9000, 2500}, {1.65f, B5, B5, .3f, .36f, Fm, 9000, 2500}, {1.95f, A5, A5, .2f, .32f, Fm, 9000, 2500}, {2.1f, G5, G5, .28f, .3f, Fm, 8000, 2500}};

struct Tune { const Voice* v; int count; float length, echo; };
#define TUNE(v, length, echo) {v, sizeof v / sizeof *v, length, echo}
// Boot has only its light: its sound is a recording, see speech.h
constexpr Tune TUNES[] = {TUNE(TAP, .06f, .15f), TUNE(JUMP, .14f, .25f), TUNE(LAND, .12f, .1f), TUNE(LOSE, .95f, .35f), TUNE(CHIME, .6f, .4f), TUNE(RING, 2.4f, .25f),
                          TUNE(WIN, 1.3f, .4f), TUNE(ALERT, .8f, .3f), {nullptr, 0, 0, 0}, TUNE(OFF, 1.15f, .3f), TUNE(PLUG, .9f, .4f), TUNE(UNPLUG, .35f, .35f),
                          TUNE(PAD0, .35f, .2f), TUNE(PAD1, .35f, .2f), TUNE(PAD2, .35f, .2f), TUNE(PAD3, .35f, .2f), TUNE(PAD4, .35f, .2f), TUNE(PAD5, .35f, .2f), TUNE(COIN, .75f, .3f)};
#undef TUNE
static_assert(sizeof TUNES / sizeof *TUNES == static_cast<int>(Tone::COUNT));

float wrap(float p) { return p - floorf(p); }
float sine(float p)  // p in turns; close enough, and much faster than sinf
{
    p = wrap(p) * 2 - 1;
    const float y = 4 * p * (1 - fabsf(p));
    return -(y * (.775f + .225f * fabsf(y)));
}
}  // namespace

void Synth::start(Tone t)
{
    tune_ = static_cast<int>(t);
    if (tune_ < 0 || t >= Tone::COUNT) { tune_ = -1; return; }
    static_assert(sizeof RING / sizeof *RING <= VOICES);
    std::fill_n(state_, VOICES, State{});
    pos_ = 0;
    smooth_ += last_;  // lets go of a cut-off sound softly
    last_ = 0;
}

void Synth::mix(float* out, int n)
{
    for (int i = 0; i < n && active(); ++i) {
        float v = 0, send = 0;
        if (tune_ >= 0) {
            const Tune& tune = TUNES[tune_];
            const float s = pos_++ / float(RATE);
            noise_ = noise_ * 1664525 + 1013904223;
            for (int k = 0; k < tune.count; ++k) {
                const Voice& o = tune.v[k];
                const float u = s - o.at;
                if (u < 0 || u >= o.len) continue;
                State& z = state_[k];
                const float x = u / o.len, f = (o.from + (o.to - o.from) * x), step = f / RATE;
                z.phase += step;
                float y = 0;
                switch (o.wave) {
                    case Saw: z.phase = wrap(z.phase); z.second = wrap(z.second + step * 1.009f); y = z.phase + z.second - 1; break;
                    case Pulse: z.phase = wrap(z.phase); y = z.phase < .25f ? .8f : -.27f; break;
                    case Fm: z.phase = wrap(z.phase); z.second = wrap(z.second + step * 1.41f); y = sine(z.phase + .45f * (1 - x) * sine(z.second)); break;
                    case Noise: if (z.phase >= 1) { z.phase = wrap(z.phase); z.second = (noise_ >> 16) / 32768.f - 1; } y = z.second; break;
                }
                const float cut = std::min(.9f, 6.283f * (o.open + (o.shut - o.open) * x) / RATE);
                z.low += (y - z.low) * cut;
                z.lower += (z.low - z.lower) * cut;
                const float env = std::min(1.f, u * 350) * (1 - x) * std::min(1.f, (o.len - u) * 200);
                v += z.lower * env * o.vol;
            }
            last_ = v;
            send = v * tune.echo;
            tail_ = echo_ ? ECHO * 5 : 0;
            if (s > tune.length) { tune_ = -1; last_ = 0; }
        } else --tail_;
        v += smooth_;
        smooth_ *= .985f;
        if (echo_) {
            const float back = echo_[at_];
            echo_[at_] = send + back * .42f;
            if (++at_ == ECHO) at_ = 0;
            v += back;
        }
        out[i * 2] += v;
        out[i * 2 + 1] += v;
    }
}
}  // namespace core
