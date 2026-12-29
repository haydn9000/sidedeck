#pragma once
#include "radar.h"

// The screens for what `radar` hears.
namespace signals {
void open(radar::Mode m, bool trackersOnly = false);
void draw();
}  // namespace signals
