#pragma once
#include <cstddef>
#include <cstdint>

// The pictures of Neon Drive and Sky Raid. All are painted once, by the functions below, and then only copied.
namespace neon {
// RGB565. ends: where the first and the last dot of each row are that can be seen, so that empty corners cost nothing
struct Art { int w = 0, h = 0; uint16_t* color = nullptr; uint8_t *alpha = nullptr, *ends = nullptr; };
constexpr int SIZES = 4;  // each picture is also kept at a half, a quarter and an eighth, so that far things don't flicker
struct Set { Art size[SIZES]; bool turned = false; };  // turned: kept by column, for a panel that stands up. Reading across the memory's rows is slow

enum Id {
    OWN, OWN_TURN, OWN_TURN2, OWN_TURN3, OWN_TURN4, SEDAN, WEDGE, HAULER, CELL, LAMP, SIGN, SIGN2, SIGN3, PALM, GATE,                                   // Neon Drive
    SHIP, SHIP_LEAN, FLAME, SCOUT, WEAVER, WEAVER2, WEAVER3, WEAVER4, GUNNER, TANK, SHOT, BOLT, GIFT, FLASH, RING,  // Sky Raid
    COUNT
};
// OWN_TURN: nose to the left; flip it for the right
constexpr int CAR_BODY = 128;    // dots across a car in its picture, which has room for the glow around it
constexpr int GATE_ROAD = 208;   // and between the posts of the gate
void paint(Set& s, Id id, void* (*take)(size_t));  // take: where its memory comes from

struct Look {
    float wide = 1, high = 1;  // times its own size
    float lean = 0;            // how far the top moves aside, in dots of the screen
    int strength = 32;         // 0..32
    bool flip = false;
    int32_t only = -1;         // one colour for all of it (RGB565): a flash, or a shadow
    int top = 32;              // nothing above this row
};
// Neon Drive's are for a panel that lies down (way 0), Sky Raid's for one that stands (1 or 2).
// cx: its middle. base: where its lowest row lands. panel, way: as in city.h
void stamp(uint16_t* panel, int way, const Set& s, float cx, float base, const Look& l = {});

// Backgrounds of 480x320 that repeat after 480 dots, for gfx::scroll(). RGB565 with swapped bytes
constexpr int HORIZON = 128;
void skyline(uint16_t* px);             // the city at the end of the road, and its reflection on wet ground
void streets(uint16_t* px, int way);    // a city seen from above, flying up. way: 1 or 2
}  // namespace neon
