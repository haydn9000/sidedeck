#pragma once
// Test link over USB. Only in the `dev` build: see tools/deck.py.
namespace dev {
#if SIDEDECK_DEV
void begin();  // logs why it restarted
void poll();
#else
inline void begin() {}
inline void poll() {}
#endif
}  // namespace dev
