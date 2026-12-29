#pragma once
#include <cstdint>
#include <functional>
#include <lvgl.h>

// Drawing for the whole UI. Everything lands in one 480x320 canvas.
// Call only from the LVGL task, or with the display lock held.
namespace gfx {
constexpr int W = 480, H = 320;  // the panel, lying down

constexpr uint32_t DARK = 0x07080D, CYAN = 0x00E5FF, MAGENTA = 0xFF2E88, YELLOW = 0xFCEE0A;
constexpr uint32_t TEXT = 0xEAF0FB, DIM = 0x8D97B3, PANEL = 0x121728, CORAL = 0xFF8F7F, RED = 0xFF4A4A;

enum class Align { Left, Center, Right };

bool begin(lv_obj_t* parent);
lv_obj_t* canvas();
bool snapshot(uint16_t* out);  // copies the next frame. Not with the display lock held
uint16_t* target();        // the one being drawn: 480x320 as the panel lies, RGB565 with swapped bytes
void finish();             // waits until the panel has everything. Draw nothing after it
void present();            // show what was drawn; the next frame starts from its backdrop

// A still picture as big as the panel, in its orientation and with swapped bytes, that frames start from.
// The DMA engine lays it down while another frame is being drawn. Memory: 64-byte aligned, then settle() after writing.
struct Backdrop { const uint16_t* px = nullptr; uint32_t id = 0; int way = -1, left = 0; float pan = 0; int shift = 0; };  // way to pan: only for the city. shift: see scroll()
uint32_t newId();                    // for each new content
void settle(uint16_t* px);
bool inUse(const uint16_t* px);      // being copied: don't write to it
void nextFrames(const Backdrop& b);  // from the frame after next on
const Backdrop& under();             // what this frame started from
void lay(const Backdrop& b);         // both, and makes sure that this frame has it already
void baked(uint32_t key, const std::function<void()>& draw);  // backdrop() and what draw() adds to it, drawn again only when key changes
// A background that glides past at no cost: the DMA engine starts reading it further on. paint() fills 480x320 dots, as the panel lies,
// that repeat after 480 of them. shift: 0..479, how many of those have gone out at the left of the panel. False: no memory for it
bool scroll(uint32_t key, int shift, const std::function<void(uint16_t*)>& paint);

// Everything but frame() can also be drawn for a panel that stands up. Screens that do both use width() and height().
void turn(int way);  // 0 = lying down, 1 = its left end up, 2 = its right end up
int way();
bool tall();
int width();
int height();
void toView(int& x, int& y);  // from a place on the panel to one in the picture

uint32_t mix(uint32_t a, uint32_t b, float t);

struct Sprite { int w = 0, h = 0; uint16_t* color = nullptr; uint8_t* alpha = nullptr; };  // RGB565
void stamp(const Sprite& s, int cx, int cy, float strength = 1);  // with its middle there

void only(int top = 0, int bottom = 9999);  // draw nothing outside these rows, for lists that scroll
void box(int x, int y, int w, int h, uint32_t rgb, uint8_t alpha = 255);
void cutBox(int x, int y, int w, int h, uint32_t rgb, uint8_t alpha = 255);  // two corners round, two cut off
void frame(int x, int y, int w, int h, uint32_t rgb, uint8_t alpha = 170);  // its outline
void setGlass(const Backdrop& behind, const uint16_t* panels);  // blurred pictures as big as the panel, for backdrop() and glass()
void glass(int x, int y, int w, int h, uint32_t tint = 0);      // a frosted panel, with a little color falling in from the top
void clear(int x, int y, int w, int h);  // back to the backdrop
struct Point { int x, y; };
Point lean(int cx, int cy, float z);  // where something z dots above the glass appears
void icon(int index, int cx, int cy, int lift = 0, float form = 1);  // art::Icon. lift: 0..32, brighter. form: 0..1, while it appears as a hologram does
void barIcon(int index, int cx, int y, uint32_t rgb);  // of a tab, in one color
// What you can press: a dark pane with a thin line of light around it. lit: 0..1, as it is pressed. live: false when it does nothing now
void plate(int x, int y, int w, int h, uint32_t color, float lit = 0, bool live = true);
void cell(int x, int y, int w, int h, int line, uint32_t rgb);  // outline of a battery, square inside; its tip sticks out to the right
void ball(int cx, int cy, int r, uint32_t rgb);  // with a smooth rim
void orb(int cx, int cy, int r, uint32_t rgb);   // a glass bead
void slab(int x, int y, int w, int h, uint32_t rgb, int z = 3);  // a block that stands up; z: how high, inside h
void shade(int x, int y, int w, int h, uint32_t from, uint32_t to);  // from top to bottom, without steps
void backdrop();  // the blurred city behind every other screen
// Headline letters. cap is their height: 10, 14, 22, or 44 (digits only). y is the top of the letters.
void title(const char* s, int x, int y, int cap, uint32_t rgb, Align a = Align::Left);
void glitch(const char* s, int x, int y, int cap, uint32_t rgb, Align a = Align::Left);  // with colour ghosts
void turned(const char* s, int cx, int cy, int cap, uint32_t rgb, int side);  // centred, readable from side 0 (left) or 1 (right)
int titleWidth(const char* s, int cap);
int textWidth(const char* s, int size);
// size: 16, 18, 20, 24 or 28. y is the top of the text. Text never runs past maxW: it ends in "...".
void text(const char* s, int x, int y, int size, uint32_t rgb, Align a = Align::Left, int maxW = 0);
const lv_font_t* font(int size);
}  // namespace gfx
