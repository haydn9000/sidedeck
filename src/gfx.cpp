#include "gfx.h"

#include <Arduino.h>
#include <fonts.h>

#include "art.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <atomic>
#include <esp_cache.h>
#include <esp_heap_caps.h>
#include <esp_private/gdma.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <hal/dma_types.h>

namespace gfx {
namespace {
constexpr size_t FRAME = W * H * 2;
struct Canvas { uint16_t* px; Backdrop under; };
Canvas canvases[3];
Canvas* mine = nullptr;  // the one being drawn
uint16_t* hi = nullptr;  // its dots: byte-swapped RGB565, as the panel wants it
lv_obj_t* cv = nullptr;
QueueHandle_t full, clean;
Backdrop coming;  // what the next frames start from
portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
std::atomic<const uint16_t*> source{nullptr};  // of the last copy
uint16_t* photo = nullptr;  // wanted by snapshot()
SemaphoreHandle_t taken;

// A whole frame from PSRAM to PSRAM. The framework's esp_async_memcpy() cannot be installed: it was
// built without the setting that its own GDMA driver insists on. No interrupt here: they are used up, and the
// engine marks each piece when it is done.
class Copier {
public:
    bool begin()
    {
        const gdma_channel_alloc_config_t out = {.sibling_chan = nullptr, .direction = GDMA_CHANNEL_DIRECTION_TX, .flags = {.reserve_sibling = 1}};
        if (gdma_new_ahb_channel(&out, &tx_) != ESP_OK) return false;
        const gdma_channel_alloc_config_t in = {.sibling_chan = tx_, .direction = GDMA_CHANNEL_DIRECTION_RX, .flags = {.reserve_sibling = 0}};
        const gdma_transfer_config_t burst = {.max_data_burst_size = 32, .access_ext_mem = true};
        const gdma_strategy_config_t plan = {.owner_check = false, .auto_update_desc = false, .eof_till_data_popped = false};
        to_ = static_cast<dma_descriptor_t*>(heap_caps_calloc(PARTS * 2, sizeof(dma_descriptor_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
        if (!to_ || gdma_new_ahb_channel(&in, &rx_) != ESP_OK) return false;
        from_ = to_ + PARTS;
        uint32_t ids = 0;
        if (gdma_get_free_m2m_trig_id_mask(tx_, &ids) != ESP_OK || !ids) return false;
        const gdma_trigger_t link = {.periph = GDMA_TRIG_PERIPH_M2M, .instance_id = __builtin_ctz(ids), .bus_id = SOC_GDMA_BUS_AHB};
        good_ = gdma_connect(tx_, link) == ESP_OK && gdma_connect(rx_, link) == ESP_OK && gdma_config_transfer(tx_, &burst) == ESP_OK && gdma_config_transfer(rx_, &burst) == ESP_OK &&
                gdma_apply_strategy(tx_, &plan) == ESP_OK && gdma_apply_strategy(rx_, &plan) == ESP_OK;
        return good_;
    }
    bool good() const { return good_; }
    bool done() const { return !started_ || static_cast<volatile dma_descriptor_t&>(to_[PARTS - 1]).dw0.owner == DMA_DESCRIPTOR_BUFFER_OWNER_CPU; }
    void start(Canvas* c)  // only when done()
    {
        for (dma_descriptor_t* list : {to_, from_})
            for (size_t i = 0; i < PARTS; ++i) {
                const size_t n = std::min(PART, FRAME - i * PART);
                const bool in = list == to_, last = i == PARTS - 1;
                list[i].dw0.size = n;
                list[i].dw0.length = in ? 0 : n;
                list[i].dw0.suc_eof = !in && last;
                list[i].dw0.owner = DMA_DESCRIPTOR_BUFFER_OWNER_DMA;
                list[i].buffer = reinterpret_cast<uint8_t*>(in ? c->px : const_cast<uint16_t*>(c->under.px + c->under.shift)) + i * PART;
                list[i].next = last ? nullptr : &list[i + 1];
            }
        started_ = true;
        gdma_reset(rx_);
        gdma_reset(tx_);
        gdma_start(rx_, reinterpret_cast<intptr_t>(to_));
        gdma_start(tx_, reinterpret_cast<intptr_t>(from_));
    }

private:
    static constexpr size_t PART = 4032, PARTS = (FRAME + PART - 1) / PART;
    gdma_channel_handle_t tx_ = nullptr, rx_ = nullptr;
    dma_descriptor_t *to_ = nullptr, *from_ = nullptr;
    bool good_ = false, started_ = false;
} copier;

// Sends frames from the other core, so the next one can be drawn meanwhile. This calls the vendor flush
// directly (it rotates and waits for the panel's sync); LVGL's own refresh would copy every frame first.
// Then the DMA engine lays the background into the used canvas, which saves the drawing core half its time.
void pushTask(void*)
{
    lv_disp_drv_t* drv = lv_disp_get_default()->driver;
    const lv_area_t all = {0, 0, W - 1, H - 1};
    for (;;) {
        Canvas* c;
        xQueueReceive(full, &c, portMAX_DELAY);
        drv->flush_cb(drv, &all, reinterpret_cast<lv_color_t*>(c->px));
        portENTER_CRITICAL(&guard);
        c->under = coming;
        source = coming.px;
        portEXIT_CRITICAL(&guard);
        if (c->under.px && copier.good()) {
            esp_cache_msync(c->px, FRAME, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_INVALIDATE);  // nothing old may be written over it later
            while (!copier.done()) vTaskDelay(1);
            copier.start(c);
        } else {
            source = nullptr;
            c->under = {};
        }
        xQueueSend(clean, &c, portMAX_DELAY);
    }
}

uint16_t to565(uint32_t c) { return ((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F); }
uint16_t swap(uint16_t v) { return __builtin_bswap16(v); }

uint16_t blend(uint16_t bg, uint16_t fg, uint8_t a)
{
    const uint32_t k = std::min(255, a + 4) >> 3;  // 0..32
    uint32_t b = (bg | (bg << 16)) & 0x07E0F81F, f = (fg | (fg << 16)) & 0x07E0F81F;
    b = (b + (((f - b) * k) >> 5)) & 0x07E0F81F;
    return b | (b >> 16);
}

constexpr uint8_t DITHER[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};

bool clip(int& x, int& y, int& w, int& h, int mw, int mh)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    w = std::min(w, mw - x);
    h = std::min(h, mh - y);
    return w > 0 && h > 0;
}

}  // namespace

bool begin(lv_obj_t* parent)
{
    full = xQueueCreate(3, sizeof(Canvas*));
    clean = xQueueCreate(3, sizeof(Canvas*));
    taken = xSemaphoreCreateBinary();
    for (Canvas& c : canvases) {
        c.px = static_cast<uint16_t*>(heap_caps_aligned_calloc(64, FRAME, 1, MALLOC_CAP_SPIRAM));
        if (!c.px) return false;
        Canvas* p = &c;
        if (!mine) mine = p; else xQueueSend(clean, &p, 0);
    }
    hi = mine->px;
    copier.begin();  // without it the drawing core copies: slower, but it works
    cv = lv_canvas_create(parent);
    lv_canvas_set_buffer(cv, hi, W, H, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(cv, 0, 0);
    lv_obj_update_layout(cv);
    lv_disp_enable_invalidation(lv_disp_get_default(), false);
    return xTaskCreatePinnedToCore(pushTask, "push", 4096, nullptr, 5, nullptr, 0) == pdPASS;
}

lv_obj_t* canvas() { return cv; }

bool snapshot(uint16_t* out)
{
    photo = out;
    return xSemaphoreTake(taken, pdMS_TO_TICKS(1000)) == pdTRUE;
}

void present()
{
    if (photo) { memcpy(photo, hi, FRAME); photo = nullptr; xSemaphoreGive(taken); }
    xQueueSend(full, &mine, portMAX_DELAY);
    if (!xQueueReceive(clean, &mine, pdMS_TO_TICKS(3000))) esp_system_abort("display stuck");  // better than a frozen screen: saves a crash record, then restarts
    hi = mine->px;
    if (mine->under.px) while (!copier.done()) esp_rom_delay_us(20);
    if (mine->under.px) esp_cache_msync(hi, FRAME, ESP_CACHE_MSYNC_FLAG_DIR_M2C);  // see what the DMA wrote
}

void finish()
{
    for (int i = 0; i < 500 && uxQueueMessagesWaiting(clean) < 2; ++i) vTaskDelay(1);  // all but the one being drawn
}

void settle(uint16_t* px) { esp_cache_msync(px, FRAME, ESP_CACHE_MSYNC_FLAG_DIR_C2M); }
bool inUse(const uint16_t* px) { return source == px && !copier.done(); }
const Backdrop& under() { return mine->under; }
void nextFrames(const Backdrop& b)
{
    portENTER_CRITICAL(&guard);
    coming = b;
    portEXIT_CRITICAL(&guard);
}
void lay(const Backdrop& b)
{
    nextFrames(b);
    if (mine->under.id == b.id) return;
    memcpy(hi, b.px + b.shift, FRAME);
    mine->under = b;
}

uint32_t mix(uint32_t a, uint32_t b, float t)
{
    t = std::clamp(t, 0.f, 1.f);
    uint32_t out = 0;
    for (int s = 16; s >= 0; s -= 8) {
        const int x = (a >> s) & 255, y = (b >> s) & 255;
        out |= static_cast<uint32_t>(lroundf(x + (y - x) * t)) << s;
    }
    return out;
}

static int held = 0;
void turn(int w) { held = w; }
int way() { return held; }
uint16_t* target() { return hi; }
uint32_t newId() { static std::atomic<uint32_t> n{0}; return ++n; }
bool tall() { return held != 0; }
int width() { return held ? H : W; }
int height() { return held ? W : H; }
void toView(int& x, int& y)
{
    const int px = x;
    if (held == 1) { x = H - 1 - y; y = px; }
    if (held == 2) { x = y; y = W - 1 - px; }
}

static int top0 = 0, bottom0 = 9999;
void only(int top, int bottom) { top0 = top; bottom0 = bottom; }

void box(int x, int y, int w, int h, uint32_t rgb, uint8_t alpha)
{
    if (y < top0) { h -= top0 - y; y = top0; }
    if (!clip(x, y, w, h, width(), std::min(height(), bottom0))) return;
    if (held) {
        const int vx = x;
        x = held == 1 ? y : W - y - h;
        y = held == 1 ? H - vx - w : vx;
        std::swap(w, h);
    }
    const uint16_t c = to565(rgb), sc = swap(c);
    for (int j = y; j < y + h; ++j) {
        uint16_t* p = hi + j * W + x;
        if (alpha == 255) { std::fill_n(p, w, sc); continue; }
        // The strength differs a little from dot to dot, so that soft light has no steps in it
        uint8_t k[4];
        for (int i = 0; i < 4; ++i) k[i] = std::clamp(alpha + DITHER[j & 3][(x + i) & 3] - 4, 0, 255);
        for (int i = 0; i < w; ++i) p[i] = swap(blend(swap(p[i]), c, k[i & 3]));
    }
}

void shade(int x, int y, int w, int h, uint32_t from, uint32_t to)
{
    const int whole = h, first = y;
    if (y < top0) { h -= top0 - y; y = top0; }
    if (!clip(x, y, w, h, width(), std::min(height(), bottom0))) return;
    const int step = held == 0 ? 1 : held == 1 ? -W : W;
    for (int v = y; v < y + h; ++v) {
        const uint32_t c = mix(from, to, (v - first + .5f) / whole);
        uint16_t* p = hi + (held == 0 ? v * W + x : held == 1 ? (H - 1 - x) * W + v : x * W + W - 1 - v);
        uint16_t four[4];
        for (int i = 0; i < 4; ++i) {
            const int d = DITHER[v & 3][i];
            auto up = [d](int k, int most) { return std::min(most, k + d); };
            four[i] = swap(to565(up(c >> 16, 255) << 16 | up(c >> 8 & 255, 255) << 8 | up(c & 255, 255)));
        }
        for (int i = 0; i < w; ++i, p += step) *p = four[i & 3];
    }
}

// Panels have two round corners (top left, bottom right) and two that are cut off
constexpr int R = 8, CUT = 12;
static const struct Corner { uint8_t in[R], edge[R]; Corner() { for (int j = 0; j < R; ++j) { const float d = R - sqrtf(R * R - (R - j - .5f) * (R - j - .5f)); in[j] = d; edge[j] = 255 * (1 - (d - in[j])); } } } corner;
struct Row { int left, right; };  // how much is missing at each end
static Row inset(int j, int h)
{
    const int k = h - 1 - j;
    return {std::max(j < R ? corner.in[j] : 0, k < CUT ? CUT - k : 0), std::max(k < R ? corner.in[k] : 0, j < CUT ? CUT - j : 0)};
}

void cutBox(int x, int y, int w, int h, uint32_t rgb, uint8_t alpha)
{
    for (int j = 0; j < h; ++j) {
        if (j == CUT && h > 2 * CUT) { box(x, y + j, w, h - 2 * CUT, rgb, alpha); j = h - CUT; }
        const Row in = inset(j, h);
        box(x + in.left, y + j, w - in.left - in.right, 1, rgb, alpha);
    }
}

void frame(int x, int y, int w, int h, uint32_t rgb, uint8_t alpha)
{
    box(x + R, y, w - R - CUT, 1, rgb, alpha);
    box(x + CUT, y + h - 1, w - R - CUT, 1, rgb, alpha);
    box(x, y + R, 1, h - R - CUT, rgb, alpha);
    box(x + w - 1, y + CUT, 1, h - R - CUT, rgb, alpha);
    for (int j = 0; j < R; ++j) {
        const int in = corner.in[j], run = (j ? corner.in[j - 1] : R - 1) - in + 1;  // steep parts need more than one dot
        box(x + in, y + j, run, 1, rgb, alpha * 3 / 4);
        box(x + w - in - run, y + h - 1 - j, run, 1, rgb, alpha * 3 / 4);
    }
    for (int j = 0; j < CUT; ++j) {
        if (alpha == 255) { box(x + w - 1 - CUT + j, y + j, 2, 1, rgb); box(x + CUT - 1 - j, y + h - 1 - j, 2, 1, rgb); continue; }
        box(x + w - 1 - CUT + j, y + j, 1, 1, rgb, alpha);  // a full dot with a faint one at each side: a smooth slant
        box(x + CUT - j, y + h - 1 - j, 1, 1, rgb, alpha);
        for (const int side : {-1, 1}) { box(x + w - 1 - CUT + j + side, y + j, 1, 1, rgb, alpha * 2 / 5); box(x + CUT - j + side, y + h - 1 - j, 1, 1, rgb, alpha * 2 / 5); }
    }
}

static Backdrop glassDark;
static const uint16_t* glassLight = nullptr;
void setGlass(const Backdrop& d, const uint16_t* l) { glassDark = d; glassLight = l; }

static void copyRow(const uint16_t* from, int x, int y, int w)
{
    int h = 1;
    if (y < top0 || !clip(x, y, w, h, width(), std::min(height(), bottom0))) return;
    if (held == 0) memcpy(hi + y * W + x, from + y * W + x, w * 2);
    else for (int i = x; i < x + w; ++i) { const int at = held == 1 ? (H - 1 - i) * W + y : i * W + W - 1 - y; hi[at] = from[at]; }
}

void clear(int x, int y, int w, int h) { if (glassDark.px) for (int j = 0; j < h; ++j) copyRow(glassDark.px, x, y + j, w); else box(x, y, w, h, DARK); }

void glass(int x, int y, int w, int h, uint32_t tint)
{
    if (!glassLight) { cutBox(x, y, w, h, PANEL); frame(x, y, w, h, 0x3A4468); return; }
    for (int j = 0; j < h; ++j) { const Row in = inset(j, h); copyRow(glassLight, x + in.left, y + j, w - in.left - in.right); }
    if (tint) for (int j = 0; j < 28 && j < h - CUT; j += 2) { const Row in = inset(j, h); box(x + in.left, y + j, w - in.left - in.right, 2, tint, 62 - j * 2); }  // color falls in from the top
    box(x + R, y + 1, w - R - CUT - 1, 1, 0xFFFFFF, 60);  // light catches the edge
    frame(x, y, w, h, tint ? mix(tint, 0xFFFFFF, .15f) : 0xFFFFFF, tint ? 120 : 46);
}

// Raised things lean away from the middle of the screen, as they do when you look straight down on it
Point lean(int cx, int cy, float z)
{
    return {static_cast<int>(lroundf((cx - width() / 2) * z * .6f / (width() / 2))), static_cast<int>(lroundf((cy - height() / 2) * z * .4f / (height() / 2) - z * .7f))};
}

void stamp(const Sprite& s, int cx, int cy, float strength)
{
    const int x0 = cx - s.w / 2, y0 = cy - s.h / 2, k = 256 * std::min(1.f, strength), step = held == 0 ? 1 : held == 1 ? -W : W;
    const int a = std::max(0, -x0), b = std::min(s.w, width() - x0), last = std::min({s.h, height() - y0, bottom0 - y0});
    if (k <= 0 || a >= b) return;
    for (int v = std::max({0, -y0, top0 - y0}); v < last; ++v) {
        const int y = y0 + v, x = x0 + a;
        const uint8_t* alpha = s.alpha + v * s.w;
        const uint16_t* color = s.color + v * s.w;
        uint16_t* p = hi + (held == 0 ? y * W + x : held == 1 ? (H - 1 - x) * W + y : x * W + W - 1 - y);
        for (int u = a; u < b; ++u, p += step) {
            const int n = alpha[u] * k >> 8;
            if (n > 250) *p = swap(color[u]);
            else if (n > 3) *p = swap(blend(swap(*p), color[u], std::clamp(n + DITHER[y & 3][u & 3] - 4, 0, 255)));
        }
    }
}

void icon(int index, int cx, int cy, int lift, float form)
{
    constexpr int N = art::ICON;
    const art::Dots s = art::icon(index);
    const int x0 = cx - N / 2, y0 = cy - N / 2, shown = N * (1 - std::min(1.f, form * 1.6f));  // it builds up from below
    for (int v = std::max(shown, 0); v < N; ++v) {
        const int y = y0 + v;
        if (y < top0 || y < 0 || y >= std::min(height(), bottom0)) continue;
        // Until it is steady, slices of it stand aside
        const int aside = form >= 1 ? 0 : lroundf(sinf((v / 5) * 7.3f + form * 25) * 14 * (1 - form) * (1 - form));
        for (int u = 0; u < N; ++u) {
            const int i = v * N + u, a = s.alpha[i], x = x0 + u + aside;
            if (a < 6 || x < 0 || x >= width()) continue;
            uint16_t& p = hi[held == 0 ? y * W + x : held == 1 ? (H - 1 - x) * W + y : x * W + W - 1 - y];
            uint16_t c = s.color[i];
            if (lift) c = blend(c, 0xFFFF, lift * 8);
            p = swap(a > 250 ? c : blend(swap(p), c, std::clamp(a + DITHER[y & 3][x & 3] - 4, 0, 255)));
        }
    }
}

void barIcon(int index, int cx, int y, uint32_t rgb)
{
    const uint8_t* s = art::barIcon(index);
    for (int v = 0; v < art::BAR_H; ++v) for (int u = 0; u < art::BAR_W; ++u) if (const uint8_t a = s[v * art::BAR_W + u]) box(cx - art::BAR_W / 2 + u, y + v, 1, 1, rgb, a);
}

void plate(int x, int y, int w, int h, uint32_t color, float lit, bool live)
{
    const int cut = std::min(w, h) < 44 ? 8 : 12;
    for (int j = 0; j < h; ++j) {
        const int k = h - 1 - j, left = k < cut ? cut - k : 0, right = j < cut ? cut - j : 0;
        const float up = float(j) / h;
        const uint32_t c = mix(0x04050E, color, (live ? .03f + .17f * up * up : .03f) + .27f * lit);
        shade(x + left, y + j, w - left - right, 1, c, c);  // for its fine mix of colors: no steps
    }
    const uint32_t edge = mix(0x080A18, color, live ? .62f + .38f * lit : .3f);
    box(x, y, w - cut, 1, edge);
    box(x + cut, y + h - 1, w - cut, 1, edge);
    box(x, y, 1, h - cut, edge);
    box(x + w - 1, y + cut, 1, h - cut, edge);
    for (int j = 0; j < cut; ++j)
        for (int side = -1; side <= 1; ++side) {  // a full dot with a faint one at each side: a smooth slant
            box(x + w - 1 - cut + j + side, y + j, 1, 1, edge, side ? 90 : 255);
            box(x + cut - j + side, y + h - 1 - j, 1, 1, edge, side ? 90 : 255);
        }
    if (!live) return;
    const uint32_t hot = mix(color, 0xFFFFFF, .25f + .5f * lit);  // two corners burn brighter
    const int a = std::min(18, w / 4), b = std::min(12, h / 4);
    box(x, y, a, 2, hot);
    box(x, y, 2, b, hot);
    box(x + w - a, y + h - 2, a, 2, hot);
    box(x + w - 2, y + h - b, 2, b, hot);
}

void cell(int x, int y, int w, int h, int line, uint32_t rgb)
{
    box(x, y, w, line, rgb);
    box(x, y + h - line, w, line, rgb);
    box(x, y, line, h, rgb);
    box(x + w - line, y, line, h, rgb);
    box(x + w, y + h / 3, 2 * line, h - h / 3 * 2, rgb);
}

void ball(int cx, int cy, int r, uint32_t rgb)
{
    // Dots on the rim are as strong as the circle covers them
    const float R = r + .4f, in = std::max(0.f, R - .5f), out = R + .5f;
    for (int y = -r - 1; y <= r + 1; ++y) {
        const float y2 = y * y;
        if (y2 >= out * out) continue;
        const int solid = y2 <= in * in ? static_cast<int>(sqrtf(in * in - y2)) : -1, last = sqrtf(out * out - y2);
        if (solid >= 0) box(cx - solid, cy + y, solid * 2 + 1, 1, rgb);
        for (int x = solid + 1; x <= last; ++x) {
            const int a = 255 * (out - sqrtf(x * x + y2));
            if (a < 12) continue;
            box(cx + x, cy + y, 1, 1, rgb, std::min(250, a));
            if (x) box(cx - x, cy + y, 1, 1, rgb, std::min(250, a));
        }
    }
}

void orb(int cx, int cy, int r, uint32_t rgb)
{
    ball(cx, cy, r, mix(DARK, rgb, .5f));
    if (r < 4) { ball(cx, cy, r - 1, rgb); return; }
    ball(cx - r / 12, cy - r / 9, r * 5 / 6, rgb);
    ball(cx - r / 5, cy - r / 4, r / 2, mix(rgb, 0xFFFFFF, .28f));
    ball(cx - r / 3, cy - r * 2 / 5, r / 5, 0xFFFFFF);
}

void slab(int x, int y, int w, int h, uint32_t rgb, int z)
{
    box(x + 2, y + 2, w, h, 0, 90);                                // shadow
    box(x, y + h - z, w, z, mix(DARK, rgb, .32f));                 // its front
    shade(x, y, w, h - z, mix(rgb, 0xFFFFFF, .18f), mix(DARK, rgb, .72f));
    box(x, y, w, 1, mix(rgb, 0xFFFFFF, .65f));                     // light on the edges
    box(x, y + 1, 1, h - z - 1, mix(rgb, 0xFFFFFF, .35f));
}

// A page that rarely changes is drawn once, and then used as a background itself
void baked(uint32_t key, const std::function<void()>& draw)
{
    static Backdrop page;
    static uint32_t have = 0, glass = 0;
    if (!glassDark.px) { backdrop(); draw(); return; }
    if (!page.px) page.px = static_cast<uint16_t*>(heap_caps_aligned_calloc(64, FRAME, 1, MALLOC_CAP_SPIRAM));
    if (!page.px) { backdrop(); draw(); return; }
    if (have != key || glass != glassDark.id) {
        have = key;
        glass = glassDark.id;
        nextFrames(glassDark);
        while (inUse(page.px)) delay(1);
        auto* to = const_cast<uint16_t*>(page.px);
        std::swap(hi, to);
        memcpy(hi, glassDark.px, FRAME);
        draw();
        settle(hi);
        std::swap(hi, to);
        page.id = newId();
    }
    lay(page);
}

bool scroll(uint32_t key, int shift, const std::function<void(uint16_t*)>& paint)
{
    static Backdrop page;
    static uint32_t have = 0;
    // One row more than the panel has: each row runs on into the one below it. So after 480 dots the picture
    // has slipped one dot aside, which nobody sees, and it starts again
    if (!page.px) page.px = static_cast<uint16_t*>(heap_caps_aligned_calloc(64, FRAME + W * 2, 1, MALLOC_CAP_SPIRAM));
    if (!page.px) return false;
    if (have != key) {
        have = key;
        nextFrames(glassDark);
        while (inUse(page.px)) delay(1);
        auto* px = const_cast<uint16_t*>(page.px);
        paint(px);
        memcpy(px + W * H, px, W * 2);
        settle(px);
        settle(px + W);
        page.id = newId();
    }
    page.shift = shift;
    lay(page);
    return true;
}

void backdrop()
{
    if (glassDark.px) { lay(glassDark); return; }
    static uint16_t plain[W], line[W];  // whole rows at once: far faster than boxes
    if (!line[0]) {
        std::fill_n(plain, W, swap(to565(DARK)));
        std::fill_n(line, W, swap(to565(0x10142A)));
        for (int x = 23; x < W; x += 24) plain[x] = line[0];
    }
    for (int y = 0; y < H; ++y) memcpy(hi + y * W, y % 24 == 7 ? line : plain, sizeof plain);
}

static const lv_font_t* titleFont(int cap) { return cap == 10 ? &neon_head_10 : cap == 14 ? &neon_head_14 : cap == 22 ? &neon_head_22 : &neon_head_44; }
int titleWidth(const char* s, int cap) { return lv_txt_get_width(s, strlen(s), titleFont(cap), 0, LV_TEXT_FLAG_NONE); }

// How strong the soft edge of a letter must be. A screen's brightness is a curve, so without this light letters look thin and dark ones fat.
static const struct Ink { uint8_t of[3][16]; Ink() { for (int k = 0; k < 3; ++k) for (int i = 0; i < 16; ++i) of[k][i] = lroundf(250 * powf(i / 15.f, k == 0 ? 1.3f : k == 1 ? 1 : .7f)); } } inks;
static const uint8_t* inkFor(uint32_t c) { const int l = ((c >> 16) * 2 + (c >> 8 & 255) * 5 + (c & 255)) / 8; return inks.of[l < 70 ? 0 : l < 100 ? 1 : 2]; }

// Letters straight into the frame. side: 0 = upright, 1 = read from the left end of the table, 2 = from the right end.
// Upright, x and y are the top left corner; turned, they are the middle.
static void put(const char* s, int x, int y, const lv_font_t* f, uint32_t rgb, int side = 0, int w = 0)
{
    const uint16_t c = to565(rgb), solid = swap(c);
    const uint8_t* edge = inkFor(rgb);
    const int up = f->line_height - f->base_line;
    const int right = width(), bottom = std::min(height(), bottom0);
    int pen = side ? -w / 2 : 0, drop = side ? -up / 2 : 0;
    for (uint32_t i = 0; s[i];) {
        const uint32_t ch = _lv_txt_encoded_next(s, &i);
        if (ch == '\n') { pen = 0; drop += f->line_height; continue; }
        lv_font_glyph_dsc_t g;
        if (!lv_font_get_glyph_dsc(f, &g, ch, 0)) continue;
        const uint8_t* bmp = lv_font_get_glyph_bitmap(g.resolved_font, ch);
        const int left = pen + g.ofs_x, top = drop + up - g.box_h - g.ofs_y;
        if (side == 0) {  // upright: row by row, most of the time in runs
            const int from = std::max(0, -(x + left)), to = std::min<int>(g.box_w, right - x - left), step = held == 0 ? 1 : held == 1 ? -W : W;
            for (int j = 0; bmp && j < g.box_h; ++j) {
                const int px = x + left + from, py = y + top + j;
                if (py < top0 || py >= bottom || from >= to) continue;
                uint16_t* p = hi + (held == 0 ? py * W + px : held == 1 ? (H - 1 - px) * W + py : px * W + W - 1 - py);
                for (int k = j * g.box_w + from, end = j * g.box_w + to; k < end; ++k, p += step) {
                    const uint8_t two = bmp[k >> 1];
                    if (!two && !(k & 1)) { ++k; p += step; continue; }
                    const int ink = k & 1 ? two & 15 : two >> 4;
                    if (ink == 15) *p = solid;
                    else if (ink) *p = swap(blend(swap(*p), c, edge[ink]));
                }
            }
            pen += g.adv_w;
            continue;
        }
        for (int k = 0, v = top; bmp && v < top + g.box_h; ++v)
            for (int u = left; u < left + g.box_w; ++u, ++k) {
                const int ink = k & 1 ? bmp[k >> 1] & 15 : bmp[k >> 1] >> 4;
                if (!ink) continue;
                const int px = side == 1 ? x - v : x + v, py = side == 1 ? y + u : y - u;
                if (px < 0 || py < top0 || px >= right || py >= bottom) continue;
                uint16_t& p = hi[held == 0 ? py * W + px : held == 1 ? (H - 1 - px) * W + py : px * W + W - 1 - py];
                p = ink == 15 ? solid : swap(blend(swap(p), c, edge[ink]));
            }
        pen += g.adv_w;
    }
}

void title(const char* s, int x, int y, int cap, uint32_t rgb, Align a)
{
    const int w = titleWidth(s, cap);
    put(s, a == Align::Left ? x : a == Align::Center ? x - w / 2 : x - w, y, titleFont(cap), rgb);
}

void glitch(const char* s, int x, int y, int cap, uint32_t rgb, Align a)
{
    const int d = cap > 20 ? 2 : 1, jump = millis() % 2900 < 90 ? 5 : 0;
    title(s, x - d - jump, y, cap, 0xB0104F, a);
    title(s, x + d + jump, y, cap, 0x0093B0, a);
    title(s, x, y, cap, rgb, a);
}

void turned(const char* s, int cx, int cy, int cap, uint32_t rgb, int side) { put(s, cx, cy, titleFont(cap), rgb, side + 1, titleWidth(s, cap)); }

const lv_font_t* font(int size)
{
    switch (size) {
        case 16: return &neon_text_16;
        case 18: return &neon_text_18;
        case 24: return &neon_text_24;
        case 28: return &neon_text_28;
        default: return &neon_text_20;
    }
}

int textWidth(const char* s, int size) { return lv_txt_get_width(s, strlen(s), font(size), 0, LV_TEXT_FLAG_NONE); }

void text(const char* s, int x, int y, int size, uint32_t rgb, Align a, int maxW)
{
    if (!s || !*s) return;
    const lv_font_t* f = font(size);
    char cut[160];
    int w = lv_txt_get_width(s, strlen(s), f, 0, LV_TEXT_FLAG_NONE);
    if (maxW > 0 && w > maxW) {
        size_t n = std::min(strlen(s), sizeof(cut) - 4);
        do {
            while (n > 0 && (s[n] & 0xC0) == 0x80) --n;  // never split a UTF-8 character
            memcpy(cut, s, n);
            strcpy(cut + n, "...");
            w = lv_txt_get_width(cut, n + 3, f, 0, LV_TEXT_FLAG_NONE);
        } while (w > maxW && n-- > 1);
        s = cut;
    }
    if (a == Align::Center) x -= w / 2;
    if (a == Align::Right) x -= w;
    put(s, x, y, f, rgb);
}
}  // namespace gfx
