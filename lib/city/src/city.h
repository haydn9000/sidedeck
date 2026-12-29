#pragma once
#include <cstddef>
#include <cstdint>

// The city on the home screen: a still picture with everything that moves drawn on top.
// No Arduino or LVGL in here, so it can be drawn on a PC too: tools/art/preview.cpp.
namespace city {
constexpr int W = 480, H = 434;       // the picture. Standing up shows its full height, lying down the lower part
constexpr int WIDE_ROWS = 286;        // rows seen lying down
constexpr int STREET = 372;           // first row of the road
enum Weather : uint8_t { Clear, Cloud, Rain, Snow };

struct Look {
    float t = 0;           // seconds, for animation
    float lights = 1;      // 0..1, while powering up and down
    Weather weather = Clear;
    float night = 1;       // 0..1
    bool clock = false;    // is the time known?
    int minutes = 0;
    bool music = false, alert = false, cheer = false, sleeping = false;
    float level = 0;       // 0..1, loudness
    const char *top = "", *bottom = "";  // on the billboard
};

// Four layers slide past each other as the viewer moves: sky, tall towers, near towers, and the houses, which stay put.
void unpackDepth(uint8_t* out, const uint8_t* packed, bool byColumn);  // art/depth.bin to W x STREET layers
void turnPicture(uint16_t* out, const uint16_t* picture, int first = 0, int end = H);  // rows first to end of the same, stored column by column, for a panel that stands up

// The still part, some of its lines, RGB565 with swapped bytes. way: 0 = lying down, 1 = its left end up, 2 = its right end up.
// Lying down: rows 0..320 of the panel. Standing up: columns 0..W of the picture, all of them, so that panel holds 480 x 480 and
// the part from column `left` on begins lineOf(way, left) lines into it. Its picture and depth are by column. pan: -8..8, where the viewer is.
void compose(uint16_t* panel, int way, float pan, const uint16_t* picture, const uint8_t* depth, int from, int to);
constexpr int lineOf(int way, int left) { return way == 0 ? 0 : way == 1 ? W - 320 - left : left; }

// Everything that moves, on top of that. sprites: art/sprites.bin. Returns the middle of the courier, in picture columns.
float draw(uint16_t* panel, int way, int left, float pan, const uint8_t* sprites, const Look& look);

void neonWord(uint16_t* panel, int way, const char* s, float cx, float y, float size, uint32_t rgb);  // letters of glowing tube, 7 x size high
void skyColors(float hour, Weather w, uint32_t& top, uint32_t& bottom);
}  // namespace city
