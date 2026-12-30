#pragma once
#include <cmath>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

#include <battery.h>
#include <forecast.h>
#include <lamps.h>
#include <timing.h>

// Everything the screens show. Hold the display lock to read or change it from outside the LVGL task.
struct Weather {
    bool valid = false;
    float temp = 0, wind = 0, high = 0, low = 0;
    int code = 0;  // WMO weather code
    int hourTemp[8] = {}, hour0 = 0;
    int sunrise = 7 * 60, sunset = 18 * 60;  // minutes after midnight
    time_t at = 0;       // when it was fetched
    time_t seen = 0;     // when temp, wind and code were measured; the forecast takes over an hour later
};

enum class Sky { Clear, Cloud, Rain, Snow };

struct Track { std::string title, sub, url; bool card = false; };  // card: it was found on the SD card
struct Todo { std::string text; bool done = false; };
struct Occasion { std::string name; int year = 2026, month = 1, day = 1; };
struct Note { std::string name, path; int seconds = 0; };

// How the owner likes it. These are the defaults, of a new device and after a reset: nothing else may repeat them
struct Tastes {
    int brightness = 60;        // percent: easy to read indoors, and much longer on battery than full light
    bool nightDim = false;      // darker after sunset
    int glow = 50;              // the light on the back, percent
    int volume = 45, effects = 25;  // percent. It is used among people
    bool voice = true;          // it speaks
    int sleepAfter = 30;        // minutes with the screen off, 0 = never
    int buddy = 1;              // who lives in the city: 0 = the crab, 1 = the courier
    int turn = 0;               // how the device is held: see gfx::turn
    int rival = 1;              // how well the computer plays: 0 easy, 1 normal, 2 hard
    bool mustJump = true;       // checkers: a jump has to be taken, as the official rules say
    std::vector<uint32_t> hidden;  // tiles the user does not want to see, by core::markOf their name
};

struct Model : Tastes {
    // time
    bool timeValid = false;
    bool alarmOn = false;
    int alarmMin = 7 * 60;
    double timer = 0, timerFull = 0;  // seconds left, 0 = off, -1 = ringing; and what it began with
    bool timerHeld = false;           // paused
    void startTimer(double s) { timer = timerFull = s; timerHeld = false; }
    bool timing() const { return timer > 0 && !timerHeld; }
    bool ringing = false;
    void hush() { ringing = false; if (timer < 0) timer = 0; }  // with audio::ring(false). A timer that still runs goes on
    core::Stopwatch watch;
    core::Intervals focus, workout;   // steps of work and rest
    int focusPlan[3] = {25, 5, 4};    // minutes, minutes, rounds
    int workoutPlan[3] = {40, 20, 8};  // seconds, seconds, rounds
    std::vector<Occasion> occasions;  // days to count down to
    // place
    std::string city, wifiName, ip, setupPass;
    int prefix = 24;  // of the network that ip is in
    bool wifi = false, setup = false, metric = true;
    float lat = NAN, lon = NAN;  // of the city, once looked up
    int signal = 0;              // of the Wi-Fi, dBm
    int utcOffset = 0;           // seconds
    Weather weather;
    core::Forecast forecast;
    std::string weatherError;
    std::vector<Todo> board;
    // the house: Home Assistant
    bool home = false;       // it has an address and a key
    bool lightsRead = false;
    std::vector<core::Light> lights;
    core::LightSort lightSort = core::LightSort::Name;
    bool lightsMoved = false;  // they have to be put in order again
    std::string homeError;
    uint32_t lightsSeen = 0;  // when their page was last drawn
    // sound
    std::vector<Track> stations, songs;
    std::vector<uint32_t> pins;  // the favorites among them and the lights, by core::markOf
    std::vector<Note> notes;
    int track = 0;
    bool fromSd = false, playing = false, recording = false;
    int playingNote = -1;
    bool noteHeld = false;  // paused
    int scape = 0;  // a soundscape is on: core::Scape::Kind
    float scapeLeft = 0;  // seconds until it stops, 0 = never
    std::string nowPlaying, soundError;
    float level = 0;  // 0..1, loudness right now
    uint32_t recStart = 0;
    // board
    bool sd = false, usb = false, charging = false;
    int battery = -1;  // percent, -1 = none
    float volts = 0;
    core::BatteryLog log;
    core::BatteryMemory cell;
    bool saveCell = false;     // write it to flash soon
    int capacity = 3000;       // mAh
    bool sleepSkipped = false;  // the last sleep said nothing, because the battery went up
    uint32_t cardUsed = 0, cardTotal = 0;  // MB; 0 = not measured yet
    int ownTip = 0, ownOff = 0;  // percentages you typed
    int best = 0, bestWorm = 0, bestIce = 0, bestMerge = 0, bestDrop = 0, bestDrive = 0, bestRaid = 0, bestEcho = 0, bestLights = 0;
    // Per game, in the order of games::Id. fast: the least seconds, tries or milliseconds it took
    static constexpr int GAMES = 24;
    int won[GAMES] = {}, played[GAMES] = {}, fast[GAMES] = {}, sudoku[3] = {};
};

namespace model {
Model& get();
void lookOutside(time_t now);  // brings the weather up to this hour, from the last forecast. Display lock held
Sky sky(const Weather& w);
const char* describe(int code);
}  // namespace model
