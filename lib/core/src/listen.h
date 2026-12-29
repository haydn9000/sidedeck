#pragma once
#include <cstddef>
#include <cstdint>

// What can be read from a short piece of sound: how loud it is, and which note.
namespace core {
float loudness(const int16_t* s, int n);  // dB below full scale (0 is the loudest); steady offsets don't count

// The pitch in Hz, or 0 if there is no clear one. From about 38 to 1300 Hz: a bass guitar to a violin's upper strings.
// work: n / 2 floats of scratch memory
float pitch(const int16_t* s, int n, int rate, float* work);

struct Heard { int note = -1; float cents = 0; };  // note: 69 is A4; cents: how far off, -50..50
Heard nearest(float hz, float a4 = 440);
const char* noteName(int note);  // C, C#, D ...
}  // namespace core
