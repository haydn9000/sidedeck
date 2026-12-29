#include <Arduino.h>
#include <alarm.h>
#include <battery.h>
#include <charge.h>
#include <display.h>
#include <driver/ledc.h>
#include <driver/rtc_io.h>
#include <driver/usb_serial_jtag.h>
#include <esp_bsp.h>
#include <esp_lcd_panel_io.h>
#include <esp_sleep.h>
#include <esp_wifi.h>

#include <algorithm>
#include <atomic>

#include "gfx.h"
#include "model.h"
#include "power.h"
#include "services.h"
#include "ui.h"
#include "widgets.h"

// The board has no power switch. BOOT is the power button: press for the screen, hold to turn off (deep sleep).
namespace power {
namespace {
constexpr gpio_num_t BUTTON = GPIO_NUM_0, BACKLIGHT = GPIO_NUM_41, AMP_OFF = GPIO_NUM_1;
constexpr gpio_num_t LED = GPIO_NUM_40;
constexpr int BATTERY = 8;
constexpr struct { gpio_num_t pin; int off; } QUIET[] = {{BACKLIGHT, 0}, {AMP_OFF, 1}, {LED, 0}};  // held like this while asleep
constexpr uint32_t HOLD_MS = 2000, DIM_MS = 60000, SLEEP_MS = 300000;

bool on = true, dimmed = false, goingOff = false;
int bright = 90, testWake = 0;
uint32_t lastTouch = 0, pressedAt = 0, offAt = 0;
bool longDone = false;
bool letGo = false;  // the press that turned it on is over
float cell = 0;
core::Charge charge;
core::EmptyBattery empty;
core::Idle idle;
std::atomic<int> sparkWanted{-1};

// Written just before deep sleep. This memory is lost with the power, and so is a sleep that the slide switch cut short.
RTC_DATA_ATTR struct { float volts; int64_t at; } bedtime;
RTC_DATA_ATTR int64_t ringAt;  // the alarm it sleeps towards, 0 = none
struct { float before = 0, after = 0; int64_t seconds = 0; } night;  // the sleep that just ended, not judged yet

#if SIDEDECK_DEV
bool fakeHeld = false, unplugged = false;
float fakeVolts = 0;
constexpr size_t STORY = 3000;
char* const story = static_cast<char*>(heap_caps_calloc(1, STORY, MALLOC_CAP_SPIRAM));
void note(const char* what, unsigned n = 0)
{
    const size_t at = strlen(story);
    if (at < STORY - 80) snprintf(story + at, STORY - at, "%lu.%03lu %s %u, usb %d, %.2f V\n", millis() / 1000, millis() % 1000, what, n, usb_serial_jtag_is_connected(), cell);
}
#else
void note(const char*, unsigned = 0) {}
#endif

int lit = 0;
void backlight(int percent) { lit = percent; bsp_display_brightness_set(percent); }
float evening = 1;        // what is left of the brightness when it is dark outside
bool flashlight = false;  // as bright as it goes
int level() { return flashlight ? 100 : std::max(std::min(bright, 5), static_cast<int>(lroundf(bright * evening))); }
void shine() { if (on) backlight(dimmed ? std::clamp(level() / 2, 3, 8) : level()); }

float measure(int times)
{
    uint32_t mv = 0;
    for (int i = 0; i < times; ++i) mv += analogReadMilliVolts(BATTERY);
    return mv * 2.f / times / 1000;  // 1:2 divider
}

// The display lock is held. True if it is worth keeping in flash now
bool judge()
{
    if (night.before <= 0) return false;
    Model& m = model::get();
    core::BatteryMemory& c = m.cell;
    m.sleepSkipped = !core::judgeSleep(night.before, night.after, night.seconds, c.last);
    night = {};
    if (m.sleepSkipped || !c.last.sure()) return false;
    c.asleep = c.last.perHour();
    return true;
}

void readBattery()
{
    static uint32_t next = 0;
    if (millis() < next) return;
    next = millis() + 2000;
    const float v = measure(16);
    cell = cell == 0 ? v : cell * .9f + v * .1f;
    // A computer is the only power on USB that the board can be sure of: no wire tells about a plain charger
    bool usb = usb_serial_jtag_is_connected();
#if SIDEDECK_DEV
    if (unplugged) usb = false;
    if (fakeVolts) cell = fakeVolts;
#endif
    const int pct = cell < 2.5f ? -1 : static_cast<int>(core::batteryPercent(cell));
    const bool moved = charge.update(v, usb, millis());
    bsp_display_lock(0);
    Model& m = model::get();
    if (m.usb != usb && on) activity();  // on USB the screen never dims: without this it did so the moment the cable came out
    m.usb = usb;
    m.battery = pct;
    m.charging = pct >= 0 && charge.on();
    m.volts = cell;
    static uint32_t logAt = 5000;
    static uint32_t savedAt = 0;
    bool keep = judge() || m.saveCell;
    m.saveCell = false;
    if (pct >= 0 && millis() >= logAt) {
        logAt = millis() + 60000;
        m.log.add(core::batteryPercent(cell), m.charging, on);
        if (float s; on && !m.charging && m.log.speed(s) && s < -.5f) m.cell.lit = -s;
        if (m.timeValid) m.cell.week.add(time(nullptr) / 3600, pct, m.charging);
        if (millis() - savedAt > 3 * 3600000) keep = true;  // the slide switch may cut the power any time
    }
    if (keep) savedAt = millis();
    const bool tell = moved && pct >= 0 && millis() > 8000 && !m.recording && !m.ringing;
    bsp_display_unlock();
    if (keep) storage::saveBattery();
    if (tell) note("charging is now", charge.on());
    static bool warned = false;
    if (pct > 20 || charge.on()) warned = false;
    else if (pct >= 0 && pct <= 15 && on && !warned) { warned = true; audio::say(core::Line::BatteryLow); }
    if (tell) {
        audio::tone(charge.on() ? audio::Tone::Plug : audio::Tone::Unplug);
        audio::say(charge.on() ? core::Line::Connected : core::Line::Disconnected, charge.on() ? .6f : .4f);
    }
}

// The light on the back. Call with the display lock held; the caller sends the color.
uint32_t light()
{
    static core::Glow glow;
    static uint32_t last = millis();
    const uint32_t ms = millis();
    const float dt = (ms - last) / 1000.f;
    last = ms;
    if (const int s = sparkWanted.exchange(-1); s >= 0) glow.spark(static_cast<audio::Tone>(s));
    const Model& m = model::get();
    const ui::Ambience a = ui::ambience();
    return glow.step({.screen = on && !dimmed, .charging = m.charging, .ringing = m.ringing, .recording = m.recording, .playing = m.playing || m.scape || (m.playingNote >= 0 && !m.noteHeld),
                      .battery = m.battery, .level = m.level, .color = a.color, .look = a.look, .strength = m.glow}, dt);
}

int64_t secondsToAlarm()  // -1 = none
{
    const Model& m = model::get();
    if (!m.alarmOn || !m.timeValid) return -1;
    const time_t t = time(nullptr);
    tm p;
    localtime_r(&t, &p);
    return core::Alarm::minutesUntil(m.alarmMin, p.tm_hour * 60 + p.tm_min) * 60LL - p.tm_sec;
}

void setQuiet()
{
    for (const auto& q : QUIET) {
        gpio_set_level(q.pin, q.off);
        pinMode(q.pin, OUTPUT);
        gpio_set_level(q.pin, q.off);
    }
}

[[noreturn]] void deepSleep()
{
    rtc_gpio_init(BUTTON);
    rtc_gpio_set_direction(BUTTON, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_en(BUTTON);
    rtc_gpio_pulldown_dis(BUTTON);
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    esp_sleep_enable_ext0_wakeup(BUTTON, 0);
    if (testWake) esp_sleep_enable_timer_wakeup(testWake * 1000000ULL);
    else if (ringAt) {
        // The clock drifts while asleep, so wake a little early. begin() goes back to sleep if it was too early.
        const int64_t s = ringAt - time(nullptr), early = std::max<int64_t>(30, s * 3 / 100);
        esp_sleep_enable_timer_wakeup(std::max<int64_t>(1, s - early) * 1000000ULL);
    }
    esp_deep_sleep_start();
}

[[noreturn]] void sleepNow()
{
    storage::flush();
    storage::saveBattery();
    storage::saveForecast(true);
    backlight(0);
    bsp_display_lock(0);  // for good: nothing is drawn any more
    gfx::finish();
    // Put the panel to sleep. The port keeps its IO handle first in the driver context.
    auto io = *static_cast<esp_lcd_panel_io_handle_t*>(lv_disp_get_default()->driver->user_data);
    esp_lcd_panel_io_tx_param(io, (0x02 << 24) | (0x28 << 8), nullptr, 0);
    esp_lcd_panel_io_tx_param(io, (0x02 << 24) | (0x10 << 8), nullptr, 0);
    delay(120);
    rgbLedWrite(LED, 0, 0, 0);

    audio::powerDown();
    ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 0);
    setQuiet();
    for (const auto& q : QUIET) gpio_hold_en(q.pin);
    gpio_deep_sleep_hold_en();

    // With everything off, as it will be on waking. While charging the voltage reads too high
    esp_wifi_stop();
    delay(300);
    bedtime = {model::get().charging && !testWake ? 0 : measure(64), time(nullptr)};

    while (digitalRead(BUTTON) == LOW) delay(10);  // or the same press would wake it
    delay(50);
    const int64_t s = secondsToAlarm();
    ringAt = s < 0 || (bedtime.volts > 0 && bedtime.volts < core::EmptyBattery::DANGER) ? 0 : time(nullptr) + s;
    deepSleep();
}
}  // namespace

void begin()
{
    // Woken long before the alarm: sleep on, with the screen still dark and every pin still held
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER && ringAt && ringAt - time(nullptr) > 90) deepSleep();
#if SIDEDECK_DEV
    if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED) for (const auto& q : QUIET) {  // before the holds go: what the pin did all night
        gpio_input_enable(q.pin);
        note(gpio_get_level(q.pin) == q.off ? "stayed off: pin" : "WAS ON: pin", q.pin);
    }
#endif
    setQuiet();  // first, or they would float for a moment
    for (const auto& q : QUIET) gpio_hold_dis(q.pin);
    gpio_deep_sleep_hold_dis();
    rtc_gpio_deinit(BUTTON);
    pinMode(BUTTON, INPUT_PULLUP);
    analogReadResolution(12);
    if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED && bedtime.volts > 2.5f) night = {bedtime.volts, measure(64), time(nullptr) - bedtime.at};  // before anything draws current
    bedtime = {};
    note("slept, seconds", night.seconds);
    note("millivolts before", night.before * 1000);
    note("millivolts after", night.after * 1000);
    rgbLedWrite(LED, 0, 0, 0);
    lastTouch = millis();
}

void setBrightness(int percent) { bright = percent; shine(); }
void setNight(float part)
{
    const int was = level();
    evening = part;
    if (level() != was) shine();
}
void torch(bool lit) { flashlight = lit; shine(); }
void spark(audio::Tone t) { sparkWanted = static_cast<int>(t); }
bool screenOn() { return on; }
bool ready() { return letGo; }
float volts() { return cell; }
void testOff(int seconds) { testWake = seconds; requestOff(); }

void wakeScreen()
{
    lastTouch = millis();
    if (on && !dimmed) return;
    note("screen on");
    on = true;
    dimmed = false;
    ui::show(true);
    shine();
}

void activity() { wakeScreen(); }
#if SIDEDECK_DEV
const char* journal() { return story; }
int backlightNow() { return lit; }
void journal(const char* what, unsigned n) { note(what, n); }
void testNap(int minutes) { model::get().sleepAfter = minutes; testWake = 15; }
void testButton(bool held) { fakeHeld = held; }
void testBattery(bool on, int milliVolts) { unplugged = on; fakeVolts = milliVolts / 1000.f; }
void testSleep(int seconds, int before, int after) { night = {before / 1000.f, after / 1000.f, seconds}; }
#endif

void shortPress()
{
    if (Model& m = model::get(); m.ringing) { m.hush(); audio::ring(false); return; }
    if (!on || dimmed) { wakeScreen(); return; }
    note("screen off by button");
    on = false;
    backlight(0);
    ui::show(false);
}

void requestOff(bool emptyNow)
{
    if (goingOff) return;
    wakeScreen();
    goingOff = true;
    offAt = millis();
    Model& m = model::get();
    if (m.ringing) { m.hush(); audio::ring(false); }
    audio::stop();
    audio::scape(0);
    audio::stopRecording();
    audio::tone(audio::Tone::Off);
    audio::say(core::Line::GoingDark, .5f);
    ui::powerFade(false, emptyNow);
}

void poll()
{
    readBattery();
#if SIDEDECK_DEV
    const bool low = digitalRead(BUTTON) == LOW || fakeHeld;
#else
    const bool low = digitalRead(BUTTON) == LOW;
#endif
    bsp_display_lock(0);
    const uint32_t ms = millis();  // only now: a touch during the wait would lie in the future, and look 49 days old
    if (!low) letGo = true;
    const bool down = low && letGo;
    if (down && !pressedAt) { pressedAt = ms; longDone = false; }
    if (down && !longDone && ms - pressedAt > HOLD_MS) { longDone = true; requestOff(); }
    if (!down && pressedAt) {
        note("button, ms", ms - pressedAt);
        if (!longDone && ms - pressedAt > 30) shortPress();
        pressedAt = 0;
    }
    const Model& m = model::get();
    if (on && !goingOff && !m.usb && !m.ringing && !m.recording) {
        if (!dimmed && ms - lastTouch > DIM_MS) { note("dimmed"); dimmed = true; shine(); }
        if (ms - lastTouch > SLEEP_MS) { note("screen off after a while"); on = dimmed = false; backlight(0); ui::show(false); }
    }
    if (goingOff && m.ringing) { goingOff = false; ui::powerFade(true); }  // the alarm came first
    // Not while BOOT is held, a recording is being finished, or an alarm is so close that starting up would miss it
    const int64_t alarm = secondsToAlarm();
    const bool off = goingOff && ui::fadeDone() && !low && (!m.recording || ms - offAt > 5000) && (alarm < 0 || alarm > 40);
    if (empty.update(cell, m.usb, ms) && !m.ringing) requestOff(true);
    // Quietly, without lighting up the screen. A plain charger does not count as power, because the board cannot be
    // sure of it. That is harmless: it charges asleep too
    const bool busy = on || goingOff || low || m.usb || m.ringing || m.recording || m.playing || (m.playingNote >= 0 && !m.noteHeld) || m.scape || m.timing() || m.watch.running() || m.focus.running() || m.workout.running() || m.setup;
    const bool nap = idle.update(!busy, m.sleepAfter, ms) && (alarm < 0 || alarm > 40);
    const uint32_t c = light();
    bsp_display_unlock();
    static uint32_t shown = 0;
    if (c != shown) rgbLedWrite(LED, c >> 16, c >> 8, c);
    shown = c;
    if (off || nap) sleepNow();
}
}  // namespace power
