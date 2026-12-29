#pragma once
#include <cstdint>

// The faces and the back of a deck, painted when they are first needed. The rank is not in the picture: it is text.
namespace city {
constexpr int CARD_W = 60, CARD_H = 54;
constexpr int CARD_CORNER = 6;
// out: CARD_W x CARD_H dots, RGB565 with swapped bytes. suit: 0 spade, 1 heart, 2 club, 3 diamond. rank: 0 = ace, 12 = king; -1 paints the back
void paintCard(uint16_t* out, int suit, int rank);
uint32_t cardInk(int suit);
}  // namespace city
