#include "signals.h"

#include <Arduino.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "gfx.h"
#include "model.h"
#include "services.h"
#include "widgets.h"

using namespace gfx;
using radar::Mode;
using radar::Safety;

namespace signals {
namespace {
constexpr uint32_t GREEN = 0x39FF88, ORANGE = 0xFF9A3C;

radar::State& r = radar::state();
bool trackers = false, channels = false, picked = false, browsing = false;
int armed = -1;  // a saved file tapped once, waiting for a second tap to delete
Mode view = Mode::Off;  // the tool that is open, which draw() shows
uint8_t chosen[6];  // the one shown on its own

struct Grade { const char *name, *advice; uint32_t color; };
const Grade& grade(Safety s)
{
    static constexpr Grade G[] = {{"Open", "No password. Anyone nearby can read what isn't encrypted. Use a VPN, or your phone's data.", RED},
                                  {"WEP", "Broken since 2001: it can be cracked in minutes. Treat it as open.", RED},
                                  {"WPA", "Old and weak. If it is yours, switch the router to WPA2 or WPA3.", ORANGE},
                                  {"WPA2", "Good with a long password that isn't in a dictionary.", GREEN},
                                  {"WPA3", "The best there is today.", CYAN},
                                  {"Login", "Company or school network: everyone has their own login.", GREEN}};
    return G[static_cast<int>(s)];
}

void address(char* out, const uint8_t* id) { snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", id[0], id[1], id[2], id[3], id[4], id[5]); }

uint32_t heat(float rssi) { return rssi > -60 ? GREEN : rssi > -78 ? YELLOW : ORANGE; }
void bars(int x, int y, float rssi)
{
    const int n = rssi > -55 ? 4 : rssi > -67 ? 3 : rssi > -79 ? 2 : 1;
    for (int i = 0; i < 4; ++i) box(x + i * 7, y + 15 - i * 5, 5, 5 + i * 5, i < n ? heat(rssi) : 0x26304F);
}

void row(int y, float rssi, const char* name, const char* sub, const char* tag, uint32_t color, const uint8_t* id)
{
    const int w = width(), x = rssi < 0 ? 62 : 24, room = w - x - 34 - textWidth(tag, 18);
    box(12, y, w - 24, 37, PANEL);
    if (rssi < 0) bars(22, y + 9, rssi);
    text(name, x, y + 1, 18, TEXT, Align::Left, room);
    text(sub, x, y + 18, 16, DIM, Align::Left, room);
    text(tag, w - 22, y + 9, 18, color, Align::Right, 130);
    uint8_t k[6];
    memcpy(k, id, 6);
    ui::hit(12, y, w - 24, 37, [k] { memcpy(chosen, k, 6); picked = true; });
}

void waiting(const char* what)
{
    const int x = width() / 2, y = height() / 2 - 30;
    ui::paragraph(r.error.empty() ? what : r.error.c_str(), x, y, 24, r.error.empty() ? TEXT : CORAL, width() - 30, Align::Center);
    if (!r.error.empty()) return;
    for (int i = 0; i < 12; ++i) box(x - 90 + i * 15, y + 42, 11, 6, i == static_cast<int>(ui::seconds() * 12) % 12 ? CYAN : 0x1B2138);
}

void closeButton() { ui::button(width() - 150, height() - 54, 138, 44, "Back", TEXT, [] { picked = false; r.portsOf = 0; }); }

// One signal, as big as possible: walk around with it to find where it comes from.
void meter(float rssi)
{
    const int y = height() - 112 - (tall() ? 60 : 0);
    const float step = (width() - 48) / 30.f;
    const int n = std::clamp(static_cast<int>((rssi + 100) * 30 / 65), 1, 30);
    for (int i = 0; i < 30; ++i) box(24 + i * step, y - i, step - 3, 16 + i, i < n ? mix(MAGENTA, GREEN, i / 29.f) : 0x1B2138);
    char b[16];
    snprintf(b, sizeof b, "%d dBm", static_cast<int>(lroundf(rssi)));
    text(b, 24, y + 28, 20, heat(rssi), Align::Left);
    text(rssi > -50 ? "Very close" : rssi > -65 ? "Close" : rssi > -80 ? "Same area" : "Far away", 120, y + 28, 20, TEXT);
}

// ---- Wi-Fi ----
void wifi()
{
    char b[96];
    if (!r.ready) { waiting("Listening for networks..."); return; }
    if (picked) {
        const auto a = std::find_if(r.aps.begin(), r.aps.end(), [](const radar::Ap& x) { return !memcmp(x.id, chosen, 6); });
        closeButton();
        if (a == r.aps.end()) { text("Out of range right now", 24, 120, 24, DIM); return; }
        const Grade& g = grade(a->safety);
        text(a->name.empty() ? "Hidden network" : a->name.c_str(), 24, 42, 28, TEXT, Align::Left, width() - 60 - textWidth(g.name, 24));
        text(g.name, width() - 24, 44, 24, g.color, Align::Right);
        char id[18];
        address(id, a->id);
        snprintf(b, sizeof b, "Channel %d   %s", a->channel, id);
        text(b, 24, 76, 18, DIM);
        ui::paragraph(a->twin ? "Careful: a protected network has the same name. This open one may be a fake." : g.advice, 24, 108, 18, a->twin ? RED : TEXT, width() - 48);
        meter(a->rssi);
        return;
    }
    // One line on top: what was found, and a key to the other view, in the same place in both. The rest of the page is for the view
    constexpr int TOP = 66;
    const int left = width() - 126;
    ui::button(left, 34, 114, 29, channels ? "List" : "Channels", CYAN, [] { channels = !channels; });
    if (channels) {
        snprintf(b, sizeof b, tall() ? "Best channel: %d" : "Best for your router: %d", r.channels.best());
        text(b, 12, 39, 18, CYAN, Align::Left, left - 16);
        for (int c = 1; c <= 13; ++c) {
            const float v = std::min(1.f, r.channels.load(c) / 5);
            const int step = (width() - 24) / 13, base = height() - 28, x = 14 + (c - 1) * step, h = 4 + v * (base - TOP - 12);
            box(x, base - h, step - 6, h, mix(GREEN, MAGENTA, v));
            snprintf(b, sizeof b, "%d", c);
            text(b, x + step / 2 - 3, base + 4, 18, c == r.channels.best() ? CYAN : DIM, Align::Center);
        }
        return;
    }
    const int open = std::count_if(r.aps.begin(), r.aps.end(), [](const radar::Ap& a) { return a.safety < Safety::Wpa; });
    snprintf(b, sizeof b, tall() ? "%d found, %d unsafe" : "%d networks, %d unsafe", static_cast<int>(r.aps.size()), open);
    text(b, 12, 39, 18, open ? YELLOW : DIM, Align::Left, left - 16);
    ui::list(TOP, height() - 2, r.aps.size(), 41, [&](int i, int y) {
        const radar::Ap& a = r.aps[i];
        snprintf(b, sizeof b, "Channel %d%s", a.channel, a.twin ? ", may be a fake" : "");
        row(y, a.rssi, a.name.empty() ? "Hidden network" : a.name.c_str(), b, grade(a.safety).name, a.twin ? RED : grade(a.safety).color, a.id);
    });
}

// ---- Bluetooth ----
std::string nameOf(const radar::Device& d)
{
    if (!d.name.empty()) return d.name;
    if (*d.tracker) return d.tracker;
    return *d.maker ? std::string(d.maker) + " device" : "Unknown device";
}

void ago(char* out, size_t n, uint32_t since)
{
    const int s = (millis() - since) / 1000;
    snprintf(out, n, s < 60 ? "Here for %d s" : "Here for %d min", s < 60 ? s : s / 60);
}

void bluetooth()
{
    char b[64];
    if (!r.ready) { waiting("Listening for devices..."); return; }
    if (picked) {
        const auto d = std::find_if(r.devices.begin(), r.devices.end(), [](const radar::Device& x) { return !memcmp(x.id, chosen, 6); });
        closeButton();
        if (d == r.devices.end()) { text("It went quiet", 24, 120, 24, DIM); return; }
        text(nameOf(*d).c_str(), 24, 42, 28, TEXT, Align::Left, width() - 48);
        char id[18], when[32];
        address(id, d->id);
        ago(when, sizeof when, d->first);
        text(id, 24, 76, 18, DIM);
        text(when, tall() ? 24 : width() - 24, tall() ? 98 : 76, 18, DIM, tall() ? Align::Left : Align::Right);
        ui::paragraph(*d->tracker ? "Not yours, and still here after you moved? Look for it. Bags, coats and cars are common places." : "Walk around: the bar grows as you get closer.", 24, tall() ? 130 : 108, 18, *d->tracker ? ORANGE : TEXT, width() - 48);
        meter(d->rssi);
        return;
    }
    std::vector<const radar::Device*> list;
    for (const auto& d : r.devices) if (!trackers || *d.tracker) list.push_back(&d);
    const int found = std::count_if(r.devices.begin(), r.devices.end(), [](const radar::Device& d) { return *d.tracker; });
    if (r.popups) text("Someone is flooding phones with pairing pop-ups", 12, 38, 18, RED, Align::Left, width() - 24);
    else if (trackers) text(found ? tall() ? "Tags away from their owner" : "Tags away from their owner, or not saying" : tall() ? "Looking for AirTags and others" : "Looking for AirTags, SmartTags, Tiles and others", 12, 38, 18, found ? ORANGE : DIM, Align::Left, width() - 24);
    else {
        snprintf(b, sizeof b, found == 1 ? "%d devices, %d tracker" : "%d devices, %d trackers", static_cast<int>(list.size()), found);
        text(b, 12, 38, 18, found ? ORANGE : DIM);
    }
    if (trackers && list.empty()) { text("No trackers heard", width() / 2, 130, 24, GREEN, Align::Center); ui::paragraph("Some only call every few minutes, so give it time.", width() / 2, 164, 18, DIM, width() - 40, Align::Center); }
    // In steps, so rows don't swap places all the time
    std::stable_sort(list.begin(), list.end(), [](const radar::Device* a, const radar::Device* z) { return static_cast<int>(a->rssi) / 12 > static_cast<int>(z->rssi) / 12; });
    ui::list(62, height() - 2, list.size(), 41, [&](int i, int y) {
        const radar::Device& d = *list[i];
        ago(b, sizeof b, d.first);
        row(y, d.rssi, nameOf(d).c_str(), b, *d.tracker ? "Tracker" : d.maker, *d.tracker ? ORANGE : DIM, d.id);
    });
    if (!trackers && !r.popups && !tall()) text("Only listens, never connects", 468, 39, 16, DIM, Align::Right);
}

// ---- Attacks ----
void attacks()
{
    char b[80];
    if (!r.ready) { waiting("Starting to listen..."); return; }
    const int x = width() / 2, w = width() - 30;
    glitch(r.attack ? "ATTACK NEARBY" : "ALL QUIET", x, 52, 22, r.attack ? RED : GREEN, Align::Center);
    if (r.attack) {
        const auto a = std::find_if(r.aps.begin(), r.aps.end(), [](const radar::Ap& x) { return !memcmp(x.id, r.target, 6); });
        char id[18];
        address(id, r.target);
        snprintf(b, sizeof b, "Devices are being thrown off %s", a != r.aps.end() && !a->name.empty() ? a->name.c_str() : id);
        const int y = ui::paragraph(b, x, 86, 18, TEXT, w, Align::Center);
        ui::paragraph("Don't type passwords into any Wi-Fi page now.", x, y, 18, YELLOW, w, Align::Center);
        ui::ambience().look = core::Glow::Look::Siren;
    } else {
        const int y = ui::paragraph("Listening for signals that throw devices off Wi-Fi.", x, 86, 18, DIM, w, Align::Center);
        ui::paragraph("A few are normal. Dozens at once are not.", x, y, 18, DIM, w, Align::Center);
    }
    const int top = std::max(10, *std::max_element(r.kicks, r.kicks + 48));
    for (int i = 0; i < 48; ++i) {
        const int h = 2 + r.kicks[i] * 110 / top;
        box(12 + i * (width() - 24) / 48.f, height() - 58 - h, tall() ? 4 : 7, h, r.kicks[i] >= 4 ? RED : CYAN);
    }
    snprintf(b, sizeof b, "Last minute. %d in all", r.kicksTotal);
    text(b, 12, height() - 42, 18, DIM);
    snprintf(b, sizeof b, "Channel %d", r.channel);
    text(b, width() - 12, height() - 42, 18, DIM, Align::Right);
}

// ---- Network ----
void network()
{
    char b[64];
    if (!r.ready || !r.error.empty()) { waiting("Looking for devices..."); return; }
    auto ip = [&](uint32_t v) { snprintf(b, sizeof b, "%lu.%lu.%lu.%lu", v & 255, v >> 8 & 255, v >> 16 & 255, v >> 24); };
    if (picked && !r.portsOf) {
        uint32_t v;
        memcpy(&v, chosen, 4);
        radar::checkPorts(v);
    }
    if (picked) {
        closeButton();
        ip(r.portsOf);
        const auto h = std::find_if(r.hosts.begin(), r.hosts.end(), [](const radar::Host& h) { return h.ip == r.portsOf; });
        const bool known = h != r.hosts.end() && !h->called.name.empty();
        text(known ? h->called.name.c_str() : b, 24, 42, 24, TEXT, Align::Left, width() - 96);
        if (known) text(b, 24, 68, 16, DIM);
        if (!r.portsReady) { text("Trying the doors...", 24, 96, 20, DIM); return; }
        if (r.ports.empty()) { ui::paragraph("None of the common doors is open. Good.", 24, 96, 20, GREEN, width() - 48); return; }
        ui::list(92, height() - 62, r.ports.size(), tall() ? 56 : 24, [&](int i, int y) {
            const auto& p = r.ports[i];
            snprintf(b, sizeof b, "%d  %s", p.number, p.name);
            text(b, 24, y, 18, *p.risk ? ORANGE : TEXT);
            if (tall()) {
                int yy = y + 20;
                if (!p.banner.empty()) { text(p.banner.c_str(), 24, yy, 16, CYAN, Align::Left, width() - 48); yy += 18; }
                if (*p.risk) text(p.risk, 24, yy, 16, ORANGE, Align::Left, width() - 48);
            } else
                text(!p.banner.empty() ? p.banner.c_str() : p.risk, width() - 24, y, 16, !p.banner.empty() ? CYAN : ORANGE, Align::Right, 240);
        });
        return;
    }
    if (r.done < 100) snprintf(b, sizeof b, r.done < 80 ? "%d devices so far, %d%% done" : "%d devices, asking for names, %d%%", static_cast<int>(r.hosts.size()), r.done);
    else snprintf(b, sizeof b, "%d devices. Tap one to check it", static_cast<int>(r.hosts.size()));
    text(b, 12, 38, 18, DIM);
    ui::list(62, height() - 2, r.hosts.size(), 41, [&](int i, int y) {
        const auto& h = r.hosts[i];
        char id[18];
        address(id, h.mac);
        ip(h.ip);
        uint8_t key[6] = {};
        memcpy(key, &h.ip, 4);
        const char* tag = h.router ? "Router" : h.mac[0] & 2 ? "Private" : "";  // phones make up an address, and then often hide their name
        const uint32_t c = h.router ? CYAN : DIM;
        if (h.called.name.empty()) { row(y, 0, b, id, tag, c, key); return; }
        const std::string sub = std::string(b) + "  " + id;
        row(y, 0, h.called.name.c_str(), sub.c_str(), tag, c, key);
    });
}

// ---- The .pcap files already on the card: look through them and delete some ----
void savedFiles()
{
    char b[80];
    const int w = width(), h = height(), rh = tall() ? 50 : 44;
    glitch("SAVED", w / 2, 42, 22, CYAN, Align::Center);
    if (!r.savedReady) { text("Reading the card...", 24, 82, 20, DIM); ui::button(w / 2 - 110, h - 62, 220, 50, "Back", TEXT, [] { browsing = false; }); return; }
    if (armed >= static_cast<int>(r.saved.size())) armed = -1;  // the list changed under us
    if (r.saved.empty()) {
        ui::paragraph("No recordings yet.\nTap Record to make one.", w / 2, 100, 20, DIM, w - 48, Align::Center);
        ui::button(w / 2 - 110, h - 62, 220, 50, "Back", TEXT, [] { browsing = false; });
        return;
    }
    uint32_t total = 0;
    for (const auto& s : r.saved) total += s.kb;
    const bool picked = armed >= 0;
    snprintf(b, sizeof b, picked ? "%d file%s · %lu KB" : "%d file%s · %lu KB · tap one to pick", static_cast<int>(r.saved.size()), r.saved.size() == 1 ? "" : "s", static_cast<unsigned long>(total));
    text(b, 24, 78, 16, DIM, Align::Left, w - 48);
    ui::list(102, h - 74, r.saved.size(), rh, [&](int i, int y) {
        const auto& s = r.saved[i];
        const bool sel = armed == i;
        box(12, y, w - 24, rh - 6, PANEL);
        if (sel) box(12, y, 4, rh - 6, CYAN);  // a bright edge marks the chosen one
        text(s.name.c_str(), sel ? 28 : 24, y + (rh - 6) / 2 - 9, 18, sel ? CYAN : TEXT, Align::Left, w - 150);
        snprintf(b, sizeof b, "%lu KB", static_cast<unsigned long>(s.kb));
        text(b, w - 22, y + (rh - 6) / 2 - 9, 16, DIM, Align::Right, 110);
        ui::hit(12, y, w - 24, rh - 6, [i] { armed = armed == i ? -1 : i; });  // tap to pick, tap again to unpick
    });
    // One clear action at the bottom: Delete the chosen file, or just go Back.
    if (picked) {
        ui::button(24, h - 62, w / 2 - 36, 50, "Delete", CORAL, [] {
            if (armed >= 0 && armed < static_cast<int>(r.saved.size())) {
                radar::dropCapture(r.saved[armed].name.c_str());  // the net task removes the file
                r.saved.erase(r.saved.begin() + armed);            // off the list at once, no wait
            }
            armed = -1;
        });
        ui::button(w / 2 + 12, h - 62, w / 2 - 36, 50, "Back", TEXT, [] { browsing = false; armed = -1; });
    } else {
        ui::button(w / 2 - 110, h - 62, 220, 50, "Back", TEXT, [] { browsing = false; });
    }
}

// ---- Capture to the SD card ----
void capture()
{
    char b[80];
    const int w = width(), h = height();
    if (!r.error.empty()) { waiting(""); return; }
    if (browsing) { savedFiles(); return; }
    glitch(r.capturing ? "RECORDING" : "READY", w / 2, 40, 22, r.capturing ? RED : CYAN, Align::Center);
    int y;
    if (!r.capturing) {
        text("Records this channel to a .pcap on the SD card", w / 2, 66, 15, DIM, Align::Center, w - 24);
        const int py = 100;  // the channel number sits between its - and + keys, not on its own line
        ui::button(w / 2 - 122, py, 50, 44, "-", TEXT, [] { radar::sniffChannel(r.capChannel - 1); });
        ui::button(w / 2 + 72, py, 50, 44, "+", TEXT, [] { radar::sniffChannel(r.capChannel + 1); });
        snprintf(b, sizeof b, "Channel %d", r.capChannel);
        text(b, w / 2, py + 12, 20, TEXT, Align::Center);
        y = 164;
    } else {
        snprintf(b, sizeof b, "Channel %d", r.capChannel);
        text(b, w / 2, 72, 20, TEXT, Align::Center);
        y = 108;
    }
    snprintf(b, sizeof b, "%lu frames", static_cast<unsigned long>(r.packets));
    text(b, 24, y, 20, TEXT);
    y += 24;
    snprintf(b, sizeof b, "%lu KB to the card", static_cast<unsigned long>(r.capBytes / 1024));
    text(b, 24, y, 20, DIM);
    y += 24;
    if (r.eapol) { snprintf(b, sizeof b, "%lu handshake frames caught", static_cast<unsigned long>(r.eapol)); text(b, 24, y, 18, GREEN); y += 22; }
    if (r.dropped) { snprintf(b, sizeof b, "%lu skipped on busy traffic", static_cast<unsigned long>(r.dropped)); text(b, 24, y, 18, ORANGE); y += 22; }
    if (r.capturing && !r.capFile.empty()) text(r.capFile.c_str(), 24, y, 16, DIM, Align::Left, w - 48);
    if (r.capturing)
        ui::button(w / 2 - 110, h - 66, 220, 56, "Stop", CORAL, [] { radar::sniffCapture(false); });
    else {
        ui::button(24, h - 66, w / 2 - 36, 56, "Record", GREEN, [] { radar::sniffCapture(true); });
        const int n = r.savedReady ? static_cast<int>(r.saved.size()) : 0;
        char fb[24];
        snprintf(fb, sizeof fb, n ? "Files (%d)" : "Files", n);
        ui::button(w / 2 + 12, h - 66, w / 2 - 36, 56, fb, n ? CYAN : DIM, [] { browsing = true; armed = -1; });
    }
}
}  // namespace

void open(Mode m, bool trackersOnly)
{
    trackers = trackersOnly;
    view = m;
    channels = picked = browsing = false;
    armed = -1;
    radar::want(m);
}

void draw()
{
    switch (view) {
        case Mode::Wifi: wifi(); break;
        case Mode::Bluetooth: bluetooth(); break;
        case Mode::Attacks: attacks(); break;
        case Mode::Sniff: capture(); break;
        default: network(); break;  // Lan
    }
}
}  // namespace signals
