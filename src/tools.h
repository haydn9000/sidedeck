#pragma once

// Timers, things for the table (tips, dice, scores) and a look at the radio signals around you.
#include "widgets.h"

namespace tools {
enum Id { TIMER, STOPWATCH, TIP, OFF, CALC, PAYS, DICE, SCORES, LIGHT, SCAPE, METER, TUNER, PASSWORD, CONVERT, FOCUS, WORKOUT, COUNTDOWN, BREATHE, SUBNET, CRON, WIFI, BLUETOOTH, TRACKERS, ATTACKS, NETWORK, CAPTURE, COUNT };
ui::Tile tile(Id id, const char* section = nullptr);  // for a menu
void menu();
void signalMenu();
void draw(float dt);
void open(int id);
void openTimer();
bool stays();  // the open one is still there when the screen comes back on
void leave();  // stops the radio and the light
}  // namespace tools
