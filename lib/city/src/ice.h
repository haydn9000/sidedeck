#pragma once
#include <cstdint>

// The blocks of Ice Breaker: chipped ice with a neon circuit frozen inside. Made once, then copied.
namespace ice {
constexpr int W = 46, H = 20, ROWS = 5, KINDS = 4;  // H: 16 for the block and its drips below
enum State { Clear, Armour, Cracked, STATES };
constexpr uint32_t GLOW[ROWS] = {0xFF4FD8, 0xB06CFF, 0x5C8CFF, 0x22D8FF, 0x3CFFD0};  // the circuit in each row
void block(uint16_t* out, int row, State s, int kind);  // W * H dots, RGB565 with swapped bytes. 0 = see-through
}  // namespace ice
