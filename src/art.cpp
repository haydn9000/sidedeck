#include "art.h"

#include <city.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <rom/tjpgd.h>

#include <algorithm>
#include <cstring>

#define ART(name) extern const uint8_t name##_start[] asm("_binary_art_" #name "_start"), name##_end[] asm("_binary_art_" #name "_end")
ART(night_jpg); ART(mist_jpg); ART(dusk_jpg); ART(day_jpg); ART(grey_jpg); ART(icons_bin);
extern const uint8_t sprites_bin_start[] asm("_binary_art_sprites_bin_start"), depth_bin_start[] asm("_binary_art_depth_bin_start");

namespace art {
namespace {
struct Source { const uint8_t *at, *end; uint16_t* out; int w, h; };

UINT feed(JDEC* d, BYTE* buf, UINT n)
{
    auto* s = static_cast<Source*>(d->device);
    n = std::min<UINT>(n, s->end - s->at);
    if (buf) memcpy(buf, s->at, n);
    s->at += n;
    return n;
}

UINT store(JDEC* d, void* data, JRECT* r)
{
    static int blocks = 0;
    if (++blocks % 64 == 0) vTaskDelay(1);  // this takes a while: let the core's other work through
    const auto* s = static_cast<Source*>(d->device);
    const auto* p = static_cast<const uint8_t*>(data);
    for (int y = r->top; y <= r->bottom; ++y)
        for (int x = r->left; x <= r->right; ++x, p += 3)
            if (x < s->w && y < s->h) {  // the panel has 65,000 colors: mixing neighbours hides the steps in a sky
                static constexpr uint8_t MIX[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};
                const int d = MIX[y & 3][x & 3];
                s->out[y * s->w + x] = std::min(255, p[0] + d) >> 3 << 11 | std::min(255, p[1] + d / 2) >> 2 << 5 | std::min(255, p[2] + d) >> 3;
            }
    return 1;
}

bool decode(const uint8_t* from, const uint8_t* to, uint16_t* out, int w, int h)
{
    constexpr size_t POOL = 3100;
    void* pool = heap_caps_malloc(POOL, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!pool) return false;
    Source s{from, to, out, w, h};
    JDEC d;
    const bool ok = jd_prepare(&d, feed, pool, POOL, &s) == JDR_OK && d.width == w && d.height == h && jd_decomp(&d, store, 0) == JDR_OK;
    heap_caps_free(pool);
    return ok;
}
}  // namespace

bool scene(Scene s, uint16_t* out)
{
    const uint8_t* const ALL[][2] = {{night_jpg_start, night_jpg_end}, {mist_jpg_start, mist_jpg_end}, {dusk_jpg_start, dusk_jpg_end}, {day_jpg_start, day_jpg_end}, {grey_jpg_start, grey_jpg_end}};
    return decode(ALL[s][0], ALL[s][1], out, city::W, city::H);
}

Dots icon(int i)
{
    constexpr int N = ICON * ICON;
    const uint8_t* p = icons_bin_start + i * N * 3;
    return {reinterpret_cast<const uint16_t*>(p), p + N * 2};
}
const uint8_t* barIcon(int i) { return icons_bin_start + ICONS * ICON * ICON * 3 + i * BAR_W * BAR_H; }
const uint8_t* sprites() { return sprites_bin_start; }
const uint8_t* depth() { return depth_bin_start; }
}  // namespace art
