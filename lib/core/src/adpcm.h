#pragma once
#include <algorithm>
#include <cstdint>

// IMA ADPCM, a public standard: each half byte says how far the next value lies, and how far such steps should reach from then on
namespace core {
struct Adpcm {
    int value = 0, step = 0;
    int next(int c)
    {
        static constexpr int16_t STEP[] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
                                           724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
                                           18500, 20350, 22385, 24623, 27086, 29794, 32767};
        static constexpr int8_t MOVE[] = {-1, -1, -1, -1, 2, 4, 6, 8};
        const int s = STEP[step], d = (s >> 3) + (c & 4 ? s : 0) + (c & 2 ? s >> 1 : 0) + (c & 1 ? s >> 2 : 0);
        value = std::clamp(c & 8 ? value - d : value + d, -32768, 32767);
        step = std::clamp<int>(step + MOVE[c & 7], 0, sizeof STEP / sizeof *STEP - 1);
        return value;
    }
};
inline uint32_t u32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }
}  // namespace core
