#pragma once
#include <cstdint>

// The pictures in flash (art/), made by tools/art. Needs PSRAM.
namespace art {
enum Icon { CLOCK, WEATHER, RADIO, NOTES, BOARD, SETTINGS, BATTERY, SYSTEM, HOPPER, WORM, BREAKER, SOLITAIRE, MINES, MERGE, DROP, DRIVE, RAID, ECHO_PADS, CODE, RALLY, TRAILS, QUICK, FOUR,
            CHECKERS, DOTS, REVERSI, PUCK, TIP, DISCOUNT, CALC, PAYS, DICE, SCORES, LIGHT, METER, TUNER, SCAPE, PASSWORD, CONVERT, WIFI, BLUETOOTH, TRACKER, ATTACK, NETWORK, SUDOKU, PIXELS, CIRCUIT, BLACKOUT, TIMER, STOPWATCH, FOCUS, WORKOUT, COUNTDOWN, BREATHE, HOUSE, CAPTURE, SUBNET, CRON, ICONS };
constexpr int ICON = 72;  // width and height
enum Scene { NIGHT, MIST, DUSK, DAY, GREY };

bool scene(Scene s, uint16_t* out);  // city::W x city::H, RGB565. Takes a quarter of a second
struct Dots { const uint16_t* color; const uint8_t* alpha; };
constexpr int BAR_W = 28, BAR_H = 20;
const uint8_t* barIcon(int i);  // of tab i, BAR_W x BAR_H: how strong each dot is
Dots icon(int i);  // ICON x ICON, RGB565 and how strong each dot is
const uint8_t* sprites();
const uint8_t* depth();
}  // namespace art
