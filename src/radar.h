#pragma once
#include <airwaves.h>
#include <names.h>

#include <cstdint>
#include <string>
#include <vector>

// Looks at the radio signals around you. It only listens, except on Lan, which asks the devices on the network you joined.
namespace radar {
enum class Mode { Off, Wifi, Bluetooth, Attacks, Lan, Sniff };
enum class Safety { Open, Wep, Wpa, Wpa2, Wpa3, Work };

struct Ap { std::string name; uint8_t id[6]; int rssi, channel; Safety safety; bool twin; };
struct Device { uint8_t id[6]; std::string name; const char *maker, *tracker; float rssi; uint32_t first, last; };
struct Host { uint32_t ip; uint8_t mac[6]; core::Named called; bool router = false; };
struct Port { int number; const char *name, *risk; };  // risk: "" if it's normal to be open
struct Open { int number; const char *name, *risk; std::string banner; };  // an open port, and the first thing it said back

// Hold the display lock to use it
struct State {
    Mode mode = Mode::Off;
    bool ready = false;     // the first results are in
    std::string error;
    std::vector<Ap> aps;    // strongest first; stays after a scan, so Attacks can name networks
    core::Channels channels;
    std::vector<Device> devices;
    bool popups = false;    // somebody floods phones with pairing windows
    int kicks[48] = {};     // per second, newest last
    int kicksTotal = 0, channel = 1;
    bool attack = false;
    uint8_t target[6] = {}; // the network in the last kick
    std::vector<Host> hosts;
    int done = 0;           // percent of the search
    uint32_t portsOf = 0;
    bool portsReady = false;
    std::vector<Open> ports;
    // Sniff: capturing Wi-Fi frames to a .pcap on the SD card
    bool capturing = false;
    int capChannel = 1;
    uint32_t packets = 0, capBytes = 0, dropped = 0, eapol = 0;  // eapol: handshake frames seen
    std::string capFile;
    struct Capped { std::string name; uint32_t kb; };
    std::vector<Capped> saved;  // the .pcap files already on the card, newest first
    bool savedReady = false;
};
State& state();

void want(Mode m);
void checkPorts(uint32_t ip);
void sniffChannel(int ch);   // 1..13, which channel to listen on
void sniffCapture(bool on);  // start or stop writing the file
void dropCapture(const char* name);  // delete one saved .pcap by name (call while holding the display lock)
bool run(bool online);  // called over and over by the net task. True while the radio is busy with this
}  // namespace radar
