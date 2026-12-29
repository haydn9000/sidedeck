#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <SD_MMC.h>
#include <esp_bsp.h>
#include <stations.h>

#include <algorithm>

#include "model.h"
#include "services.h"
#include "storage.h"

namespace storage {
namespace {
uint32_t due = 0;
bool measure = false;

const Track DEFAULT_STATIONS[] = {
    {"Groove Salad", "SomaFM, ambient and downtempo", "http://ice1.somafm.com/groovesalad-128-mp3"},
    {"DEF CON Radio", "SomaFM, music for hacking", "http://ice1.somafm.com/defcon-128-mp3"},
    {"Drone Zone", "SomaFM, deep space ambient", "http://ice1.somafm.com/dronezone-128-mp3"},
    {"Secret Agent", "SomaFM, spy lounge", "http://ice1.somafm.com/secretagent-128-mp3"},
    {"Underground 80s", "SomaFM, synthpop and new wave", "http://ice1.somafm.com/u80s-128-mp3"},
    {"Radio Paradise", "Hand-picked rock and more", "http://stream.radioparadise.com/mp3-128"},
};
}  // namespace

bool begin()
{
    SD_MMC.setPins(5, 4, 6, 7, 2, 3);
    const bool ok = SD_MMC.begin("/sd", false, false) && SD_MMC.cardType() != CARD_NONE;
    if (ok) {
        SD_MMC.mkdir("/music");
        SD_MMC.mkdir("/notes");
    }
    model::get().sd = ok;
    return ok;
}

static int64_t forecastInFlash = 0;  // when it was made

void loadSettings()
{
    Model& m = model::get();
    Preferences p;
    p.begin("sidedeck", true);
    std::string s(p.getBytesLength("conf"), 0);  // not a string entry: those stop at 4000 bytes
    p.getBytes("conf", s.data(), s.size());
    if (core::BatteryMemory c; p.getBytesLength("cell") == sizeof c && p.getBytes("cell", &c, sizeof c) == sizeof c) m.cell = c;
    core::Forecast sky;
    if (p.getBytesLength("sky") != sizeof sky || p.getBytes("sky", &sky, sizeof sky) != sizeof sky) sky = {};
    p.end();
    JsonDocument d;
    deserializeJson(d, s);
    m.brightness = std::clamp(d["bright"] | m.brightness, 5, 100);  // missing: the default, from Tastes
    m.nightDim = d["nightDim"] | m.nightDim;
    m.volume = std::clamp(d["vol"] | m.volume, 0, 100);
    m.effects = std::clamp(d["fx"] | m.effects, 0, 100);
    m.voice = d["voice"] | m.voice;
    m.glow = std::clamp(d["glow"] | m.glow, 0, 100);
    m.buddy = std::clamp(d["buddy"] | m.buddy, 0, 1);
    m.best = d["best"] | 0;
    m.bestWorm = d["bestWorm"] | 0;
    m.bestIce = d["bestIce"] | 0;
    m.bestMerge = d["bestMerge"] | 0;
    m.bestDrop = d["bestDrop"] | 0;
    m.bestDrive = d["bestDrive"] | 0;
    m.bestRaid = d["bestRaid"] | 0;
    m.bestEcho = d["bestEcho"] | 0;
    m.bestLights = d["bestLights"] | 0;
    auto list = [&](const char* name, int* to, int n) { for (int i = 0; i < n; ++i) to[i] = std::max(0, d[name][i] | 0); };
    list("won", m.won, m.GAMES);
    list("played", m.played, m.GAMES);
    list("fast", m.fast, m.GAMES);
    list("sudoku", m.sudoku, 3);
    m.rival = std::clamp(d["rival"] | m.rival, 0, 2);
    m.mustJump = d["forcedJump"] | m.mustJump;
    m.ownTip = std::clamp(d["tip"] | 0, 0, 100);
    m.ownOff = std::clamp(d["off"] | 0, 0, 100);
    m.capacity = std::clamp(d["mah"] | 3000, 500, 10000);
    m.sleepAfter = std::clamp(d["sleep"] | m.sleepAfter, 0, 1440);
    m.alarmOn = d["alarm"] | false;
    m.alarmMin = d["alarmAt"] | 420;
    m.metric = d["metric"] | true;
    m.turn = std::clamp(d["turn"] | m.turn, 0, 2);
    m.city = d["city"] | "";
    m.lat = d["lat"] | NAN;
    m.lon = d["lon"] | NAN;
    m.utcOffset = d["utc"] | 0;
    if (sky.isFor(m.lat, m.lon)) { m.forecast = sky; forecastInFlash = sky.made; }  // not after another city was chosen
    m.track = d["track"] | 0;
    for (int i = 0; i < 3; ++i) {
        m.focusPlan[i] = std::clamp(d["focus"][i] | m.focusPlan[i], 1, 120);
        m.workoutPlan[i] = std::clamp(d["workout"][i] | m.workoutPlan[i], i == 1 ? 0 : 1, 600);
    }
    for (JsonObject o : d["days"].as<JsonArray>()) {
        Occasion k{o["n"] | "", std::clamp(o["y"] | 2026, 2025, 2099), std::clamp(o["m"] | 1, 1, 12), 1};
        k.day = std::clamp(o["d"] | 1, 1, core::daysIn(k.year, k.month));
        m.occasions.push_back(std::move(k));
    }
    for (JsonObject b : d["board"].as<JsonArray>()) m.board.push_back({b["t"] | "", b["d"] | false});
    for (JsonObject r : d["radio"].as<JsonArray>()) m.stations.push_back({r["n"] | "", r["s"] | "", r["u"] | ""});
    for (JsonVariant v : d["pins"].as<JsonArray>()) if (m.pins.size() < 60) m.pins.push_back(v | 0u);
    for (JsonVariant v : d["hidden"].as<JsonArray>()) if (m.hidden.size() < 60) m.hidden.push_back(v | 0u);
    m.lightSort = static_cast<core::LightSort>(std::clamp(d["lightSort"] | 0, 0, core::LIGHT_SORTS - 1));
    if (m.stations.empty()) m.stations.assign(std::begin(DEFAULT_STATIONS), std::end(DEFAULT_STATIONS));
}

static void addSongs(File dir, int depth, std::vector<Track>& out)
{
    for (File f = dir.openNextFile(); f && out.size() < 500; f = dir.openNextFile()) {
        const String name = f.name();
        if (name.startsWith(".")) continue;
        if (f.isDirectory()) { if (depth < 3) addSongs(f, depth + 1, out); continue; }
        String low = name;
        low.toLowerCase();
        if (!low.endsWith(".mp3")) continue;
        const char* folder = strrchr(dir.path(), '/');
        out.push_back({name.substring(0, name.length() - 4).c_str(), depth ? folder + 1 : "SD card", f.path(), true});
    }
}

void scanStations()
{
    std::vector<Track> found;
    if (File f = model::get().sd ? SD_MMC.open("/radio.txt") : File()) {
        core::Station s;
        for (int i = 0; i < 300 && f.available() && found.size() < 60; ++i) {
            char line[402];
            const size_t n = f.readBytesUntil('\n', line, sizeof line);
            if (core::readStation(std::string(line, n), s)) found.push_back({s.name, s.about, s.url, true});
        }
    }
    bsp_display_lock(0);
    auto& all = model::get().stations;
    all.erase(std::remove_if(all.begin(), all.end(), [](const Track& t) { return t.card; }), all.end());
    all.insert(all.end(), found.begin(), found.end());
    bsp_display_unlock();
}

void scanMusic()
{
    std::vector<Track> songs;
    if (model::get().sd) addSongs(SD_MMC.open("/music"), 0, songs);
    std::sort(songs.begin(), songs.end(), [](const Track& a, const Track& b) { return a.url < b.url; });
    bsp_display_lock(0);
    model::get().songs = std::move(songs);
    bsp_display_unlock();
}

void scanNotes()
{
    std::vector<Note> notes;
    if (model::get().sd) {
        File dir = SD_MMC.open("/notes");
        for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
            const String name = f.name();
            if (!name.endsWith(".wav") || f.size() <= 44) continue;
            const int cut = name.indexOf(' ') + 1;  // drop the leading number
            String shown = name.substring(cut, name.length() - 4);
            shown.replace('.', ':');
            notes.push_back({shown.c_str(), f.path(), static_cast<int>((f.size() - 44) / 44100)});
        }
    }
    std::sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.path > b.path; });  // newest first
    bsp_display_lock(0);
    model::get().notes = std::move(notes);
    bsp_display_unlock();
}

void saveSettings() { due = millis() + 1500; }

void flush()
{
    if (!due) return;
    due = 0;
    JsonDocument d;
    bsp_display_lock(0);
    const Model& m = model::get();
    d["bright"] = m.brightness;
    d["nightDim"] = m.nightDim;
    d["vol"] = m.volume;
    d["fx"] = m.effects;
    d["voice"] = m.voice;
    d["glow"] = m.glow;
    d["buddy"] = m.buddy;
    d["best"] = m.best;
    d["bestWorm"] = m.bestWorm;
    d["bestIce"] = m.bestIce;
    d["bestMerge"] = m.bestMerge;
    d["bestDrop"] = m.bestDrop;
    d["bestDrive"] = m.bestDrive;
    d["bestRaid"] = m.bestRaid;
    d["bestEcho"] = m.bestEcho;
    d["bestLights"] = m.bestLights;
    auto list = [&](const char* name, const int* from, int n) { for (int i = 0; i < n; ++i) d[name][i] = from[i]; };
    list("won", m.won, m.GAMES);
    list("played", m.played, m.GAMES);
    list("fast", m.fast, m.GAMES);
    list("sudoku", m.sudoku, 3);
    d["rival"] = m.rival;
    d["forcedJump"] = m.mustJump;
    d["tip"] = m.ownTip;
    d["off"] = m.ownOff;
    d["mah"] = m.capacity;
    d["sleep"] = m.sleepAfter;
    d["alarm"] = m.alarmOn;
    d["alarmAt"] = m.alarmMin;
    d["metric"] = m.metric;
    d["turn"] = m.turn;
    d["lightSort"] = static_cast<int>(m.lightSort);
    d["city"] = m.city;
    if (!std::isnan(m.lat)) { d["lat"] = m.lat; d["lon"] = m.lon; }
    d["utc"] = m.utcOffset;
    if (!m.fromSd) d["track"] = m.track;
    for (int i = 0; i < 3; ++i) { d["focus"][i] = m.focusPlan[i]; d["workout"][i] = m.workoutPlan[i]; }
    for (const Occasion& k : m.occasions) { JsonObject o = d["days"].add<JsonObject>(); o["n"] = k.name; o["y"] = k.year; o["m"] = k.month; o["d"] = k.day; }
    for (const uint32_t p : m.pins) d["pins"].add(p);
    for (const uint32_t p : m.hidden) d["hidden"].add(p);
    for (const Todo& b : m.board) { JsonObject o = d["board"].add<JsonObject>(); o["t"] = b.text; o["d"] = b.done; }
    for (const Track& r : m.stations) if (!r.card) { JsonObject o = d["radio"].add<JsonObject>(); o["n"] = r.title; o["s"] = r.sub; o["u"] = r.url; }
    bsp_display_unlock();
    String s;
    serializeJson(d, s);
    Preferences p;
    p.begin("sidedeck", false);
    p.putBytes("conf", s.c_str(), s.length());
    p.end();
}

void saveForecast(bool now)
{
    bsp_display_lock(0);
    const core::Forecast f = model::get().forecast;
    bsp_display_unlock();
    if (!f.start || f.made == forecastInFlash || (!now && f.made - forecastInFlash < 3 * 3600)) return;
    forecastInFlash = f.made;
    Preferences p;
    p.begin("sidedeck", false);
    p.putBytes("sky", &f, sizeof f);
    p.end();
}

void saveBattery()
{
    bsp_display_lock(0);
    const core::BatteryMemory c = model::get().cell;
    bsp_display_unlock();
    Preferences p;
    p.begin("sidedeck", false);
    p.putBytes("cell", &c, sizeof c);
    p.end();
}

void measureCard() { measure = true; }

void poll()
{
    if (due && static_cast<int32_t>(millis() - due) > 0) flush();
    static uint32_t next = 0;
    if (!measure) return;
    measure = false;
    if (!model::get().sd || millis() < next) return;
    const uint32_t total = SD_MMC.totalBytes() >> 20, used = SD_MMC.usedBytes() >> 20;  // slow on a big card
    next = millis() + 60000;
    bsp_display_lock(0);
    model::get().cardTotal = total;
    model::get().cardUsed = used;
    bsp_display_unlock();
}
}  // namespace storage
