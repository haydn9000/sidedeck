#pragma once
#include <city.h>

// The city behind everything: sharp on the home screen, as frosted glass behind the other pages.
namespace scene {
// Draws one frame. Returns false until the first picture is unpacked, a moment after the start.
// left: first column wanted on a panel that stands up; seenLeft: the one shown, a few frames behind.
// pan: -8..8, where the viewer is; near and far things move differently. robotX: where the crab or courier is, in picture columns.
bool draw(city::Look& look, int left, float pan, int& seenLeft, float& robotX);
void refresh(float hour, city::Weather weather);  // every frame: picks the picture for this hour and weather
bool towers();  // the upper city alone, as a backdrop for a game lying down
}  // namespace scene
