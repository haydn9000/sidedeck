#if SIDEDECK_DEV
#include "dev.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SD_MMC.h>
#include <esp_rom_crc.h>
#include <esp_bsp.h>
#include <esp_heap_caps.h>

#include "games.h"
#include "gfx.h"
#include "house.h"
#include "model.h"
#include "power.h"
#include "services.h"
#include "storage.h"
#include "tools.h"
#include "ui.h"

namespace audio { void debug(); void codecReg(int r, int v); }

namespace dev {
namespace {
// Survives a restart, but not a loss of power
struct Last { uint32_t magic, up, heap; char where[20]; };
RTC_NOINIT_ATTR Last last;
constexpr uint32_t MAGIC = 0x51DEDEC5;

// A second touch panel, so test taps take the same path through LVGL as a finger.
lv_indev_data_t finger;

// What happened, kept in flash once a minute: a frozen device gets its power cut, and that wipes everything else
struct Box {
    uint16_t taps[2][8];             // on battery or USB, by their greatest size
    uint16_t loading;                 // seconds at half speed, for the network
    uint16_t pauses, longest, deaf;   // the picture stood still for 0.7 s or more; the touch chip was not read for as long
    char where[20];                   // of the longest
} box;
bool boxed = true;  // nothing new
void readFinger(lv_indev_drv_t*, lv_indev_data_t* d) { d->point = finger.point; d->state = finger.state; }
void press(int x, int y, bool down)
{
    static lv_indev_drv_t drv;
    bsp_display_lock(0);
    if (!drv.read_cb) {
        lv_indev_drv_init(&drv);
        drv.type = LV_INDEV_TYPE_POINTER;
        drv.read_cb = readFinger;
        lv_indev_drv_register(&drv);
    }
    finger.point = {static_cast<lv_coord_t>(x), static_cast<lv_coord_t>(y)};
    finger.state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    bsp_display_unlock();
    delay(80);
}

// One long run of bytes: the chip's USB is fast at that, and slow at many small replies.
void send(const char* what, const uint8_t* p, size_t n)
{
    Serial.printf("%s %u %lu\n", what, (unsigned)n, esp_rom_crc32_le(0, p, n));
    uint32_t moved = millis();
    for (size_t i = 0; i < n && millis() - moved < 3000;) {  // the computer may have stopped reading
        const size_t k = Serial.write(p + i, std::min<size_t>(512, n - i));
        i += k;
        if (k) moved = millis();
        else delay(1);
    }
}

void shot()
{
    constexpr size_t n = gfx::W * gfx::H * 2;
    auto* copy = static_cast<uint8_t*>(heap_caps_malloc(n, MALLOC_CAP_SPIRAM));
    if (!copy) { Serial.println("ERR memory"); return; }
    if (gfx::snapshot(reinterpret_cast<uint16_t*>(copy))) send("SHOT", copy, n);
    else Serial.println("ERR screen is off");
    free(copy);
}

// Files go over in small pieces, each one answered, so nothing overflows.
void put(const String& path, size_t n)
{
    File f = SD_MMC.open(path, FILE_WRITE, true);
    if (!f) { Serial.println("ERR open"); return; }
    static uint8_t buf[2048];
    Serial.println("OK go");
    for (size_t got = 0; got < n;) {
        const size_t want = std::min(sizeof buf, n - got);
        if (Serial.readBytes(buf, want) != want || f.write(buf, want) != want) { Serial.println("ERR short"); return; }
        got += want;
        Serial.println("OK");
    }
    f.close();
    storage::scanStations();
    storage::scanMusic();
}

void get(const String& path)
{
    File f = SD_MMC.open(path);
    if (!f) { Serial.println("ERR open"); return; }
    const size_t n = f.size();
    auto* copy = static_cast<uint8_t*>(heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM));
    if (!copy) { Serial.println("ERR memory"); return; }
    f.read(copy, n);
    send("FILE", copy, n);
    free(copy);
}

void run(const String& l)
{
    int a = 0, b = 0;
    float f = 0;
    Model& m = model::get();
    if (sscanf(l.c_str(), "reg %x %x", &a, &b) == 2) { audio::codecReg(a, b); return; }
    if (sscanf(l.c_str(), "reg %x", &a) == 1) { audio::codecReg(a, -1); return; }
    if (l == "audio") { audio::debug(); return; }
    if (l == "stacks") {  // what each task has never used of its stack
        for (const char* n : {"LVGL task", "push", "net", "feeder", "player", "loopTask", "Tear task", "scene", "esp_timer", "Tmr Svc", "ipc0", "ipc1", "tiT", "sys_evt", "wifi"})
            if (const TaskHandle_t h = xTaskGetHandle(n)) Serial.printf("%s %u, ", n, static_cast<unsigned>(uxTaskGetStackHighWaterMark(h)));
        Serial.println("OK");
        return;
    }
    if (l == "shot") { shot(); return; }
    if (l == "journal") { Serial.print(power::journal()); Serial.println("OK"); return; }
    if (l == "box" || l == "box -") {  // since the last "box -"
        if (l == "box -") { box = {}; boxed = false; }
        for (int u = 0; u < 2; ++u) {
            Serial.print(u ? "  | usb" : "  | battery");
            for (int k = 1; k < 8; ++k) Serial.printf("  size %d: %u", k, box.taps[u][k]);
            Serial.println();
        }
        Serial.printf("OK %u pauses, longest %u ms on %s, touch not read %u times, %u restarts now, %u s loading, now: %u late, %u failed, %u gaps\n", box.pauses, box.longest, box.where, box.deaf, lvgl_port_touch_restarts, box.loading, lvgl_port_touch_late, lvgl_port_touch_failed, lvgl_port_touch_gaps);
        return;
    }
    if (l == "touchreset") lvgl_port_touch_restart = true;
    if (l == "touchreset" || l == "touchchip") {  // its registers: version, status, control, ..., scans at 10 and 11
        for (int k = 0; k < 6; ++k, delay(60)) {
            uint8_t r[16] = {};
            const esp_err_t e = lvgl_port_touch_registers(r, sizeof r);
            Serial.printf("  | %s", esp_err_to_name(e));
            for (const uint8_t v : r) Serial.printf(" %02x", v);
            Serial.println();
        }
        Serial.printf("OK %u restarts\n", lvgl_port_touch_restarts);
        return;
    }
    if (l == "touch") {  // what the glass feels, for five seconds
        lvgl_port_touches_t was{};
        for (const uint32_t from = millis(); millis() - from < 5000; delay(8)) {
            const lvgl_port_touches_t k = lvgl_port_touches;
            if (!memcmp(&k, &was, sizeof k)) continue;
            was = k;
            Serial.printf("  | %4lu ms: %u", millis() - from, unsigned(k.count));
            for (int i = 0; i < std::min<int>(5, k.count); ++i) Serial.printf("  %u,%u size %u force %u", k.x[i], k.y[i], k.size[i], k.force[i]);
            Serial.println();
        }
        Serial.println("OK");
        return;
    }
    if (l == "backlight") { Serial.printf("OK %d\n", power::backlightNow()); return; }
    if (l == "where") { Serial.printf("OK %s\n", ui::fake().where); return; }
    if (l == "boots") { Preferences p; p.begin("dev", true); Serial.print(p.getString("boots")); p.end(); Serial.println("OK"); return; }
    if (l.startsWith("put ") && sscanf(l.c_str(), "put %d", &a) == 1) { put(l.substring(l.indexOf('/')), a); return; }
    if (l.startsWith("get ")) { get(l.substring(4)); return; }
    if (l.startsWith("rm /music/") || l.startsWith("rm /notes/")) {
        const String path = l.substring(3);
        const bool ok = SD_MMC.remove(path) || SD_MMC.rmdir(path);
        storage::scanMusic();
        storage::scanNotes();
        Serial.println(ok ? "OK" : "ERR not removed");
        return;
    }
    if (l == "ls") {
        bsp_display_lock(0);
        for (const Track& t : m.songs) Serial.printf("song %s (%s)\n", t.url.c_str(), t.sub.c_str());
        for (const Note& t : m.notes) Serial.printf("note %s [%s] %ds\n", t.path.c_str(), t.name.c_str(), t.seconds);
        bsp_display_unlock();
        Serial.println("OK");
        return;
    }
    if (l == "stat") {
        Serial.printf("OK fps=%.1f heap=%u min=%u block=%u psram=%u lvmem=", ui::fps(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                      (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                      (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        lv_mem_monitor_t mon;
        bsp_display_lock(0);
        lv_mem_monitor(&mon);
        Serial.printf("%u up=%lu battery=%.2fV sd=%d wifi=%d weather=%d/%s/%lds playing=%d level=%.2f time=%lld err=%s now=%s\n", (unsigned)mon.free_size, millis() / 1000, power::volts(), m.sd, m.wifi, m.weather.valid, m.weatherError.c_str(), static_cast<long>(time(nullptr) - m.weather.seen),
                      m.playing, m.level, (long long)time(nullptr), m.soundError.c_str(), m.nowPlaying.c_str());
        bsp_display_unlock();
        return;
    }
    if (sscanf(l.c_str(), "tap %d %d", &a, &b) == 2) {
        press(a, b, true);
        press(a, b, false);
    } else if (sscanf(l.c_str(), "down %d %d", &a, &b) == 2) press(a, b, true);
    else if (sscanf(l.c_str(), "up %d %d", &a, &b) == 2) press(a, b, false);
    else if (l.startsWith("fingers")) {  // several at once: fingers X Y X Y ..., or nothing to lift them
        auto& k = ui::fake();
        k.fingers = 0;
        const char* p = l.c_str() + 7;
        for (int used; k.fingers < 5 && sscanf(p, " %d %d%n", &k.at[k.fingers].x, &k.at[k.fingers].y, &used) == 2; p += used) ++k.fingers;
    } else if (sscanf(l.c_str(), "hour %f", &f) == 1) ui::fake().hour = f;
    else if (sscanf(l.c_str(), "sky %d", &a) == 1) ui::fake().sky = a;
    else if (sscanf(l.c_str(), "timer %d", &a) == 1) { bsp_display_lock(0); m.startTimer(a); bsp_display_unlock(); }
    else if (sscanf(l.c_str(), "epoch %d", &a) == 1) { timeval tv{a, 0}; settimeofday(&tv, nullptr); m.timeValid = true; }
    else if (sscanf(l.c_str(), "tone %d", &a) == 1) audio::tone(static_cast<audio::Tone>(a));
    else if (sscanf(l.c_str(), "say %d", &a) == 1) audio::say(static_cast<core::Line>(a));
    else if (l == "startup") audio::startUp();
    else if (sscanf(l.c_str(), "ring %d", &a) == 1) audio::ring(a);
    else if (sscanf(l.c_str(), "vol %d", &a) == 1) { bsp_display_lock(0); audio::setVolume(a); bsp_display_unlock(); }
    else if (sscanf(l.c_str(), "fx %d", &a) == 1) { bsp_display_lock(0); audio::setEffects(std::clamp(a, 0, 100)); bsp_display_unlock(); }
    else if (sscanf(l.c_str(), "song %d", &a) == 1) { bsp_display_lock(0); m.fromSd = true; m.track = a; audio::playTrack(); bsp_display_unlock(); }
    else if (sscanf(l.c_str(), "station %d", &a) == 1) { bsp_display_lock(0); m.fromSd = false; m.track = a; audio::playTrack(); bsp_display_unlock(); }
    else if (sscanf(l.c_str(), "rec %d", &a) == 1) { bsp_display_lock(0); a ? audio::startRecording() : audio::stopRecording(); bsp_display_unlock(); }
    else if (sscanf(l.c_str(), "note %d", &a) == 1) { bsp_display_lock(0); audio::playNote(a); bsp_display_unlock(); }
    else if (sscanf(l.c_str(), "setup %d", &a) == 1) { bsp_display_lock(0); a ? net::startSetup() : net::stopSetup(); bsp_display_unlock(); }
    else if (sscanf(l.c_str(), "play %d", &a) == 1) { bsp_display_lock(0); games::start(a); ui::open(ui::Screen::Game); bsp_display_unlock(); }  // a game, by its number
    else if (sscanf(l.c_str(), "app %d", &a) == 1) { bsp_display_lock(0); ui::open(static_cast<ui::Screen>(std::clamp(a, 0, static_cast<int>(ui::Screen::Lights)))); bsp_display_unlock(); }  // a page, by its place in ui::Screen
    else if (l == "tastes keep" || l == "tastes back" || l == "tastes") {  // the owner's settings, around a test of Reset
        static Tastes kept;
        static bool has = false;
        bsp_display_lock(0);
        if (l == "tastes keep") { kept = m; has = true; }
        if (l == "tastes back" && has) {
            static_cast<Tastes&>(m) = kept;
            audio::setVolume(m.volume);
            audio::setEffects(m.effects);
            power::setBrightness(m.brightness);
            storage::saveSettings();
        }
        const Tastes now = m;
        bsp_display_unlock();
        Serial.printf("OK bright %d dim %d glow %d vol %d fx %d voice %d sleep %d buddy %d turn %d rival %d jump %d hidden %u\n", now.brightness, now.nightDim, now.glow, now.volume, now.effects, now.voice, now.sleepAfter, now.buddy, now.turn, now.rival, now.mustJump, unsigned(now.hidden.size()));
        return;
    }
    else if (l == "norecords") {  // forget what a test won and lost
        bsp_display_lock(0);
        for (int i = 0; i < m.GAMES; ++i) m.won[i] = m.played[i] = m.fast[i] = 0;
        for (int& s : m.sudoku) s = 0;
        storage::saveSettings();
        bsp_display_unlock();
    }
    else if (sscanf(l.c_str(), "nowhere %d", &a) == 1) ui::fake().nowhere = a;  // 1 = as if no city were set
    else if (sscanf(l.c_str(), "auto %d", &a) == 1) ui::fake().autopilot = a;
    else if (sscanf(l.c_str(), "tool %d", &a) == 1) { bsp_display_lock(0); tools::open(a); bsp_display_unlock(); }  // the same for tools
    else if (l == "home") { bsp_display_lock(0); ui::open(ui::Screen::City); bsp_display_unlock(); }
    else if (sscanf(l.c_str(), "turn %d", &a) == 1) { bsp_display_lock(0); m.turn = std::clamp(a, 0, 2); bsp_display_unlock(); }
    else if (sscanf(l.c_str(), "boot %d", &a) == 1) power::testButton(a);  // hold BOOT, or let go
    else if (int c = 0; sscanf(l.c_str(), "slept %d %d %d", &a, &b, &c) == 3) power::testSleep(a, b, c);  // seconds, millivolts before and after
    else if (sscanf(l.c_str(), "unplug %d %d", &a, &b) == 2) power::testBattery(a, b);  // 1 3350 = on battery at 3.35 V
    else if (sscanf(l.c_str(), "nap %d", &a) == 1) { bsp_display_lock(0); power::testNap(a); bsp_display_unlock(); }  // minutes
    else if (l == "nocell") { bsp_display_lock(0); m.cell = {}; m.saveCell = true; bsp_display_unlock(); }  // forget all that was measured
    else if (l == "week") { bsp_display_lock(0); for (int i = 0; i < 160; ++i) if (i % 24 > 6) m.cell.week.add(time(nullptr) / 3600 - 160 + i, i % 72 < 60 ? 98 - i % 72 : (i % 72 - 58) * 7, i % 72 >= 60); bsp_display_unlock(); }  // a made-up week
    else if (l == "press") { bsp_display_lock(0); power::shortPress(); bsp_display_unlock(); }
    else if (sscanf(l.c_str(), "off %d", &a) == 1) { Serial.println("OK sleeping"); Serial.flush(); bsp_display_lock(0); power::testOff(a); bsp_display_unlock(); return; }
    else if (l.startsWith("ha ")) {  // ha ADDRESS KEY, for a test server; "ha -" forgets it
        const int c = l.indexOf(' ', 3);
        if (!house::set(l[3] == '-' ? "" : l.substring(3, c).c_str(), l.substring(c + 1).c_str())) { Serial.println("ERR no good"); return; }
    }
    else if (l.startsWith("todo ")) { bsp_display_lock(0); m.board.push_back({l.substring(5).c_str(), false}); bsp_display_unlock(); }
    else { Serial.println("ERR unknown"); return; }
    Serial.println("OK");
}
}  // namespace

void begin()
{
    static const char* WHY[] = {"unknown", "power on", "reset pin", "software", "crash", "interrupt watchdog", "task watchdog", "watchdog", "woke from off", "power dip", "sdio", "usb", "jtag", "efuse", "power glitch", "cpu lockup"};
    const int why = esp_reset_reason();
    char b[120];
    if (last.magic == MAGIC) {
        last.where[sizeof last.where - 1] = 0;
        snprintf(b, sizeof b, "%s, after %lu s on %s, least memory %lu\n", why < 16 ? WHY[why] : "?", (unsigned long)last.up, last.where, (unsigned long)last.heap);
    } else snprintf(b, sizeof b, "%s, nothing known from before\n", why < 16 ? WHY[why] : "?");
    Preferences p;
    p.begin("dev");
    String log = p.getString("boots") + b;
    while (log.length() > 900) log = log.substring(log.indexOf('\n') + 1);
    p.putString("boots", log);
    p.end();
    p.begin("dev", true);
    if (p.getBytesLength("box") == sizeof box) p.getBytes("box", &box, sizeof box);
    p.end();
    last = {MAGIC, 0, 0, "START"};
}

void poll()
{
    last.up = millis() / 1000;
    last.heap = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    strlcpy(last.where, ui::fake().where, sizeof last.where);
    const uint32_t ms = millis();
    static uint32_t frames = 0, movedAt = 0, readAt = 0, savedAt = 0;
    static bool still = false, deaf = false;
    if (frames != ui::fake().frames || !power::screenOn()) {
        if (still && ms - movedAt > box.longest) { box.longest = std::min<uint32_t>(ms - movedAt, 65535); strlcpy(box.where, ui::fake().where, sizeof box.where); }
        frames = ui::fake().frames;
        movedAt = ms;
        still = false;
    } else if (!still && ms - movedAt > 700) { still = true; ++box.pauses; boxed = false; }
    if (gpio_get_level(EXAMPLE_PIN_NUM_QSPI_TOUCH_INT)) { readAt = ms; deaf = false; }  // low: it has something to tell
    else if (!deaf && ms - readAt > 700) { deaf = true; ++box.deaf; boxed = false; power::journal(still ? "touch not read, picture stands still too" : "touch not read, picture moves", ms - readAt); }
    static int most = 0;  // the size of the touch that is going on
    const lvgl_port_touches_t k = lvgl_port_touches;
    for (int i = 0; i < std::min<int>(5, k.count); ++i) most = std::max<int>(most, k.size[i]);
    // A finger that rests is one that isn't there, most of the time: it takes every tap
    static uint32_t restsSince = 0, told = 0;
    static int rx = 0, ry = 0;
    static bool rests = false;
    if (!k.count || abs(k.x[0] - rx) + abs(k.y[0] - ry) > 6) {
        if (rests) power::journal("finger gone after ms", ms - restsSince);
        rests = false;
        restsSince = ms;
        if (k.count) { rx = k.x[0]; ry = k.y[0]; }
    } else if (!rests && ms - restsSince > 3000) { rests = true; power::journal("finger rests, x * 1000 + y", rx * 1000 + ry); power::journal("of size", k.size[0]); }
    if (static unsigned late = 0, failed = 0; ms - told > 1000 && (late != lvgl_port_touch_late || failed != lvgl_port_touch_failed)) {
        told = ms;
        if (failed != lvgl_port_touch_failed) power::journal("touch reads failed", lvgl_port_touch_failed - failed);
        if (late != lvgl_port_touch_late) power::journal("touch reports without an edge", lvgl_port_touch_late - late);
        late = lvgl_port_touch_late;
        failed = lvgl_port_touch_failed;
    }
    if (!k.count && most) { ++box.taps[model::get().usb][std::min(most, 7)]; most = 0; boxed = false; }
    static uint32_t second = 0;
    if (ms - second >= 1000) { second = ms; if (net::busy()) { ++box.loading; boxed = false; } }
    if (!boxed && ms - savedAt > (still || deaf ? 2000 : 60000)) {
        savedAt = ms;
        boxed = true;
        Preferences p;
        p.begin("dev");
        p.putBytes("box", &box, sizeof box);
        p.end();
    }
    static String line;
    while (Serial.available()) {
        const char c = Serial.read();
        if (c == '\n') { line.trim(); if (line.length()) run(line); line = ""; }
        else if (line.length() < 200) line += c;
    }
}
}  // namespace dev
#endif
