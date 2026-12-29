#pragma once
#include <cstdint>

// The screens. Hold the display lock (bsp_display_lock) around every call from outside the LVGL task.
namespace ui {
enum class Screen { City, Apps, Arcade, Tools, Signals, Radio, Clock, Weather, Notes, Board, Settings, Battery, System, Lights, Game, Tool };  // the first five have a tab
constexpr int TABS = 5;
bool create();
void open(Screen s);
void show(bool on);                 // stop drawing while the backlight is off
void powerFade(bool on, bool empty = false);  // lights up or out; done() tells when it has finished. empty: the battery is
bool fadeDone();
void touch(int x, int y, bool down);  // the touch panel, or the test link
void cheer();
float fps();
bool gaming();  // a game is on the screen
#if SIDEDECK_DEV
struct Fake {  // for screenshots and tests
    float hour = -1;
    int sky = -1, fingers = 0;
    struct { int x, y; } at[5];
    char where[20] = "CITY";  // the screen that is open
    uint32_t frames = 0;
    bool autopilot = false;  // some action games play themselves
    bool nowhere = false;    // as if no city were set
};
Fake& fake();
#endif
}  // namespace ui
