#include "listen.h"

#include <algorithm>
#include <cmath>

namespace core {
float loudness(const int16_t* s, int n)
{
    if (n <= 0) return -96;
    float mean = 0, sum = 0;
    for (int i = 0; i < n; ++i) mean += s[i];
    mean /= n;
    for (int i = 0; i < n; ++i) { const float v = (s[i] - mean) / 32768.f; sum += v * v; }
    return std::max(-96.f, 10 * log10f(sum / n + 1e-10f));
}

// The YIN method (de Cheveigne and Kawahara, 2002): compare the sound with itself, a little later each time.
// Where the difference is smallest, one wave has passed.
float pitch(const int16_t* s, int n, int rate, float* d)
{
    const int most = std::min(n / 2, rate / 38), least = std::max(2, rate / 1300), window = n - most;
    if (most <= least || loudness(s, n) < -62) return 0;
    float sum = 0;
    d[0] = 1;
    for (int lag = 1; lag < most; ++lag) {
        float diff = 0;
        for (int i = 0; i < window; i += 2) { const float v = s[i] - s[i + lag]; diff += v * v; }  // every second dot is enough
        sum += diff;
        d[lag] = sum > 0 ? diff * lag / sum : 1;
    }
    int at = 0;
    for (int lag = least; lag < most - 1; ++lag)
        if (d[lag] < .15f) { while (lag < most - 2 && d[lag + 1] < d[lag]) ++lag; at = lag; break; }
    if (!at) return 0;
    const float a = d[at - 1], b = d[at], c = d[at + 1], bend = a + c - 2 * b;  // the bottom lies between the dots
    return rate / (at + (bend > 0 ? std::clamp((a - c) / (2 * bend), -.5f, .5f) : 0));
}

Heard nearest(float hz, float a4)
{
    if (hz <= 0) return {};
    const float n = 69 + 12 * log2f(hz / a4);
    const int k = lroundf(n);
    return {k, (n - k) * 100};
}

const char* noteName(int note)
{
    static const char* NAME[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return note < 0 ? "-" : NAME[note % 12];
}
}  // namespace core
