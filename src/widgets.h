#pragma once
#include <functional>
#include <string>

#include <glow.h>

#include "art.h"
#include "gfx.h"
#include "ui.h"

// Pieces shared by the screens. Only for use while a frame is being drawn.
namespace ui {
void hit(int x, int y, int w, int h, std::function<void()> tap);
void page(uint32_t key = 0, const std::function<void()>& paint = nullptr);  // the background of a page with buttons; call it first. paint() adds to it, again when key changes, but not where a button is
void button(int x, int y, int w, int h, const char* label, uint32_t color, std::function<void()> tap, bool enabled = true);
void repeats();  // the button just drawn works on while it is held down
int barEnd();  // where the turn button and the numbers begin, seen from the left
void bar(const char* title, uint32_t color);  // the top 30 rows; status goes at its right end. Back goes to the tab it came from
// Content taller than its space: drag to scroll. Draw between the two calls, from the returned y on.
int scroll(int top, int bottom, int height);
void scrollEnd();
float scrolled();  // how far down the page is, before scroll() is called
void list(int top, int bottom, int count, int step, const std::function<void(int i, int y)>& row);  // draws only the rows in sight
int paragraph(const char* s, int x, int y, int size, uint32_t color, int maxW, gfx::Align a = gfx::Align::Left);  // wraps; returns the y below it
int linesOf(const char* s, int size, int maxW);  // how many it would take
struct Tile { int icon; const char *name, *about; uint32_t color; std::function<void()> tap; const char* section = nullptr; };  // icon: art::Icon. section: a heading above it, and a new row
void tiles(const Tile* all, int count, int top = 32, int cols = 0);  // a page of big buttons, above the tabs
void cells(int x, int y, int w, int h, float part, uint32_t color);  // a slanted bar of light. part: 0..1
void panel(int x, int y, int w, int h, const char* name, uint32_t color);  // glass with a small heading; its content starts 28 lower
void resetTastes();  // back to the defaults. Wi-Fi, city, alarm, to-dos, favorites and scores stay
void slider(int x, int y, int w, const char* label, int percent, uint32_t color, std::function<void(int)> set);
void qr(const char* s, int cx, int cy, int size);  // for a phone's camera
// A page with a keyboard, on top of the open one. done gets the text, without blanks around it and never empty. erase: a key to delete what it is about. signs: begins with digits and signs
void type(const char* title, uint32_t color, const std::string& text, size_t most, std::function<void(const std::string&)> done, std::function<void()> erase = nullptr, bool signs = false);
struct Finger { int x, y; };
int fingers(Finger (&out)[5]);  // how many are on the panel right now
// The light on the back follows the open page: bar() sets its color, a page may ask for more
struct Ambience { uint32_t color = 0; core::Glow::Look look = core::Glow::Look::Neon; };
Ambience& ambience();
float seconds();                // for animation
float frameSeconds();           // since the last frame
}  // namespace ui
