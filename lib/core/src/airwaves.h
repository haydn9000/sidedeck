#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// Makes sense of what the radios hear. Everything here comes from strangers, so nothing is trusted.
namespace core {
// Text that is safe to show: valid UTF-8 without control characters.
std::string cleanText(const uint8_t* p, size_t n);

struct Beacon {
    std::string name;
    const char* maker = "";    // "" = unknown
    const char* tracker = "";  // what kind of tracker it is, "" = not one
    bool popup = false;        // makes phones show a pairing window
};
Beacon readBeacon(const uint8_t* p, size_t n);  // the payload of a Bluetooth LE advertisement

// Is this Wi-Fi frame one that throws devices off a network?
bool isKick(const uint8_t* frame, size_t n);

// Is this an unencrypted EAPOL frame, i.e. a part of a WPA handshake? (for a capture)
bool isEapol(const uint8_t* frame, size_t n);

// Which of channels 1, 6 and 11 is the least busy. Neighbours disturb each other.
class Channels {
public:
    void add(int channel, int rssi);
    float load(int channel) const { return channel >= 1 && channel <= 13 ? load_[channel] : 0; }
    int best() const;

private:
    float load_[14] = {};
};

// Counts events and says when there are far more than normal.
class Flood {
public:
    Flood(int limit, uint32_t windowMs) : limit_(limit), window_(windowMs) {}
    void add(uint32_t now, int n);
    bool on(uint32_t now) const { return hot_ && now - lastHot_ < 10000; }  // stays on a while

private:
    int limit_, count_ = 0;
    uint32_t window_, start_ = 0, lastHot_ = 0;
    bool hot_ = false;
};
}  // namespace core
