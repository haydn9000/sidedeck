#pragma once

// The arcade: a menu, games for one, and games for two people facing each other.
namespace games {
void menu();
void start(int id);  // or go on, if it was left in the middle
void away();          // the screen is left or goes dark: fast ones wait
void pause();         // and its menu: how to play, a new game, the other player
void play(float dt);
bool turns();  // does this one work both lying down and standing up?
int way();     // how the picture must be turned for it: see gfx::turn
}  // namespace games
