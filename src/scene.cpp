#include "scene.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <freertos/idf_additions.h>

#include <algorithm>
#include <atomic>
#include <cmath>

#include "art.h"
#include "gfx.h"

namespace scene {
namespace {
// A quiet task does the slow work: unpacks pictures, blurs them, and puts the layers of the city together
// each time the viewer moves. The screen uses what is ready.
struct Wish { int scene = -1, way = 0; float pan = 0; };
Wish wish;                                    // guarded by guard
portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
gfx::Backdrop views[2];                       // the finished city
std::atomic<int> latest{-1};
std::atomic<uint32_t> looking{0};             // id of the view the screen has seen last
uint16_t *shown = nullptr, *turned = nullptr;  // the picture; and by column, for a panel that stands up
uint8_t *depth = nullptr, *depthTurned = nullptr;
uint16_t *dark = nullptr, *light = nullptr;   // frosted glass: behind a page, and for the panels on it
std::atomic<int> now{-1};
std::atomic<uint32_t> glassId{0};
std::atomic<int> glassWay{-1};
TaskHandle_t worker = nullptr;

void makeGlass(int way);

void work(void*)
{
    city::unpackDepth(depth, art::depth(), false);
    city::unpackDepth(depthTurned, art::depth(), true);
    bool turnedFresh = false, glassFresh = false;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500));
        portENTER_CRITICAL(&guard);
        const Wish w = wish;
        portEXIT_CRITICAL(&guard);
        if (w.scene < 0) continue;
        bool fresh = false;
        if (w.scene != now) {
            if (!art::scene(static_cast<art::Scene>(w.scene), shown)) { delay(1000); continue; }
            now = w.scene;
            turnedFresh = glassFresh = false;
            fresh = true;
        }
        if (w.way && !turnedFresh) {
            for (int y = 0; y < city::H; y += 31) { city::turnPicture(turned, shown, y, std::min(city::H, y + 31)); vTaskDelay(1); }
            turnedFresh = true;
        }
        const int have = latest;
        const bool same = have >= 0 && !fresh && views[have].way == w.way && views[have].pan == w.pan;
        if (!same && (have < 0 || !looking || looking == views[have].id || views[have].way != w.way || fresh)) {  // else the screen may still be on the other one
            const int other = have < 0 ? 0 : 1 - have;
            gfx::Backdrop& v = views[other];
            while (gfx::inUse(v.px)) delay(1);
            for (int y = 0; y < (w.way ? city::W : gfx::H); y += 40) {
                city::compose(const_cast<uint16_t*>(v.px), w.way, w.pan, w.way ? turned : shown, w.way ? depthTurned : depth, y, y + 40);
                vTaskDelay(1);
            }
            gfx::settle(const_cast<uint16_t*>(v.px));
            if (w.way) gfx::settle(const_cast<uint16_t*>(v.px) + city::lineOf(2, city::W - gfx::H) * gfx::W);  // the lines below
            v.way = w.way; v.pan = w.pan;
            v.id = gfx::newId();
            latest = other;
        }
        // The city first, it is what you see first
        if (!glassFresh || glassWay != w.way) { makeGlass(w.way); glassFresh = true; }
    }
}

bool begin()
{
    static bool tried = false;
    if (tried) return worker;
    tried = true;
    auto big = [](size_t n) { return heap_caps_aligned_calloc(64, n, 1, MALLOC_CAP_SPIRAM); };
    for (uint16_t** p : {&shown, &turned}) *p = static_cast<uint16_t*>(big(city::W * city::H * 2));
    for (uint16_t** p : {&dark, &light}) *p = static_cast<uint16_t*>(big(gfx::W * gfx::H * 2));
    for (uint8_t** p : {&depth, &depthTurned}) *p = static_cast<uint8_t*>(big(city::W * city::STREET));
    for (auto& v : views) v.px = static_cast<uint16_t*>(big(gfx::W * city::W * 2));
    // Fast memory is scarce, so its stack is in PSRAM too. It never writes to flash. On core 0: the other one is busy drawing
    return shown && turned && dark && light && depth && depthTurned && views[0].px && views[1].px && xTaskCreatePinnedToCoreWithCaps(work, "scene", 6144, nullptr, 1, &worker, 0, MALLOC_CAP_SPIRAM) == pdPASS;
}

// Strongly blurred, darkened copies of the city, in the direction the panel is held
void makeGlass(int way)
{
    constexpr int C = 16, COLS = gfx::W / C, ROWS = gfx::H / C;  // cells of 16 dots, as the panel lies
    using Grid = float[ROWS][COLS][3];
    auto* grid = static_cast<Grid*>(heap_caps_malloc(2 * sizeof(Grid), MALLOC_CAP_SPIRAM));
    if (!grid) return;
    const int cols = way ? ROWS : COLS, rows = way ? COLS : ROWS;  // as you see it
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            float sum[3] = {};
            for (int v = 0; v < 8; ++v) for (int u = 0; u < 8; ++u) {
                const uint16_t p = shown[(60 + (r * 8 + v) * 330 / (rows * 8)) * city::W + (c * 8 + u) * city::W / (cols * 8)];
                sum[0] += (p >> 11) / 31.f; sum[1] += (p >> 5 & 63) / 63.f; sum[2] += (p & 31) / 31.f;
            }
            float* to = way == 0 ? grid[0][r][c] : way == 1 ? grid[0][ROWS - 1 - c][r] : grid[0][c][COLS - 1 - r];
            for (int k = 0; k < 3; ++k) to[k] = sum[k] / 64;
        }
    for (int pass = 0; pass < 4; ++pass)
        for (int r = 0; r < ROWS; ++r) for (int c = 0; c < COLS; ++c) for (int k = 0; k < 3; ++k) {
            float sum = 0;
            for (int v = -1; v <= 1; ++v) for (int u = -1; u <= 1; ++u) sum += grid[pass & 1][std::clamp(r + v, 0, ROWS - 1)][std::clamp(c + u, 0, COLS - 1)][k];
            grid[~pass & 1][r][c][k] = sum / 9;
        }
    vTaskDelay(1);
    static constexpr uint8_t DITHER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    static constexpr float BASE[2][3] = {{.012f, .014f, .035f}, {.055f, .062f, .105f}}, GAIN[2] = {.26f, .36f};
    for (int g = 0; g < 2; ++g)
        for (int y = 0; y < gfx::H; ++y) {
            if (y % 16 == 0) vTaskDelay(1);
            uint16_t* out = (g ? light : dark) + y * gfx::W;
            const float fy = std::clamp((y - C / 2.f) / C, 0.f, ROWS - 1.001f), dy = fy - static_cast<int>(fy);
            auto at = [&](int c, int k) {  // on this row, in the middle of a cell: 0..255 of 16.16
                const auto* a = &grid[0][static_cast<int>(fy)];
                const float v = std::min(.62f, a[0][c][k] * (1 - dy) + a[1][c][k] * dy);  // a bright day must not wash out the text
                return static_cast<int>((BASE[g][k] + v * GAIN[g]) * 255 * 65536);
            };
            for (int c = -1, x = 0; c < COLS; ++c) {  // from one middle to the next in even steps
                int v[3], step[3];
                for (int k = 0; k < 3; ++k) { v[k] = at(std::max(0, c), k); step[k] = (at(std::min(COLS - 1, c + 1), k) - v[k]) / C; }
                for (const int end = std::min<int>(gfx::W, c * C + C + C / 2); x < end; ++x) {
                    const int d = DITHER[y & 3][x & 3] << 15;  // up to one step of red and blue
                    out[x] = __builtin_bswap16(static_cast<uint16_t>((v[0] + d) >> 19 << 11 | (v[1] + d / 2) >> 18 << 5 | (v[2] + d) >> 19));
                    for (int k = 0; k < 3; ++k) v[k] += step[k];
                }
            }
        }
    heap_caps_free(grid);
    gfx::settle(dark);
    glassWay = way;
    glassId = gfx::newId();
}
}  // namespace

void refresh(float h, city::Weather weather)
{
    if (!begin()) return;
    const bool late = h >= 20 || h < 5.5f, low = (h >= 17.5f && h < 20) || (h >= 5.5f && h < 8), clear = weather == city::Clear;
    const int want = late ? (clear ? art::NIGHT : art::MIST) : low ? (clear ? art::DUSK : h > 18.7f || h < 6.5f ? art::MIST : art::GREY) : clear ? art::DAY : art::GREY;
    portENTER_CRITICAL(&guard);
    const bool other = wish.scene != want || wish.way != gfx::way();
    wish.scene = want;
    wish.way = gfx::way();
    portEXIT_CRITICAL(&guard);
    if (other) xTaskNotifyGive(worker);
    static uint32_t glass = 0;
    if (glass != glassId) { glass = glassId; gfx::setGlass({dark, glass}, light); }
}

bool draw(city::Look& k, int left, float pan, int& seenLeft, float& robotX)
{
    pan = lroundf(pan * 4) / 4.f;  // finer steps cost frames, and nobody sees them
    portENTER_CRITICAL(&guard);
    const bool moved = wish.pan != pan;
    wish.pan = pan;
    portEXIT_CRITICAL(&guard);
    if (moved) xTaskNotifyGive(worker);
    const int i = latest;
    if (i < 0) return false;
    gfx::Backdrop v = views[i];
    v.left = left;  // the DMA engine starts reading there: the whole city slides along with every frame
    v.shift = city::lineOf(v.way, left) * gfx::W;
    looking = v.id;
    const bool usable = gfx::under().way >= 0 && gfx::under().way == gfx::way();
    if (usable) gfx::nextFrames(v);
    else if (v.way == gfx::way()) gfx::lay(v);
    else { gfx::backdrop(); return true; }  // just turned
    const gfx::Backdrop& b = gfx::under();
    k.night = now == art::DAY || now == art::GREY ? 0 : now == art::DUSK ? .6f : 1;
    seenLeft = b.left;
    robotX = city::draw(gfx::target(), b.way, b.left, b.pan, art::sprites(), k);
    return true;
}

bool towers()
{
    if (now < 0) return false;
    uint16_t* out = gfx::target();
    for (int i = 0; i < gfx::W * gfx::H; ++i) out[i] = __builtin_bswap16(shown[i + 30 * city::W] >> 1 & 0x7BEF);  // half as bright
    return true;
}
}  // namespace scene
