#include "airwaves.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace core {
std::string cleanText(const uint8_t* p, size_t n)
{
    std::string o;
    for (size_t i = 0; i < n;) {
        const uint8_t c = p[i];
        const size_t len = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        bool good = len && i + len <= n && c >= 0x20 && c != 0x7F && !(c == 0xC2 && i + 1 < n && p[i + 1] < 0xA0);
        for (size_t k = 1; good && k < len; ++k) good = (p[i + k] & 0xC0) == 0x80;
        if (!good) { o += '?'; ++i; continue; }
        o.append(reinterpret_cast<const char*>(p + i), len);
        i += len;
    }
    return o;
}

namespace {
const char* makerOf(int id)
{
    switch (id) {
        case 0x0006: return "Microsoft";
        case 0x004C: return "Apple";
        case 0x0057: return "Harman";
        case 0x0059: return "Nordic";
        case 0x0075: return "Samsung";
        case 0x0087: return "Garmin";
        case 0x009E: return "Bose";
        case 0x00E0: return "Google";
        case 0x012D: return "Sony";
        case 0x02E5: return "Espressif";
        case 0x038F: return "Xiaomi";
        default: return "";
    }
}

void service(int id, const uint8_t* data, size_t n, Beacon& b)
{
    if (id == 0xFD5A) { b.tracker = "Samsung SmartTag"; b.maker = "Samsung"; }
    else if (id == 0xFEED || id == 0xFEEC) { b.tracker = "Tile"; b.maker = "Tile"; }
    else if (id == 0xFEAA && n && (data[0] == 0x40 || data[0] == 0x41)) { b.tracker = "Google Find Hub tag"; b.maker = "Google"; }
    else if (id == 0xFCB2) b.tracker = "Tracking tag";  // the shared format for tags away from their owner
    else if (id == 0xFE2C) b.popup = true;              // Google Fast Pair
}
}  // namespace

Beacon readBeacon(const uint8_t* p, size_t n)
{
    Beacon b;
    for (size_t i = 0; i < n;) {
        const size_t len = p[i];
        if (!len || i + 1 + len > n) break;  // the end, or cut off
        const int type = p[i + 1];
        const uint8_t* d = p + i + 2;
        const size_t k = len - 1;
        i += len + 1;
        if (type == 0x08 || type == 0x09) { if (b.name.empty() || type == 0x09) b.name = cleanText(d, k); }
        else if (type == 0x02 || type == 0x03) for (size_t j = 0; j + 1 < k; j += 2) service(d[j] | d[j + 1] << 8, nullptr, 0, b);
        else if (type == 0x16 && k >= 2) service(d[0] | d[1] << 8, d + 2, k - 2, b);
        else if (type == 0xFF && k >= 2) {
            const int id = d[0] | d[1] << 8;
            if (!*b.maker) b.maker = makerOf(id);
            if (id == 0x004C && k >= 4) {
                if (d[2] == 0x12 && d[3] == 0x19) b.tracker = "AirTag or Find My";  // the long form: away from its owner
                if (d[2] == 0x07 || d[2] == 0x0F) b.popup = true;
            }
        }
    }
    return b;
}

bool isKick(const uint8_t* f, size_t n) { return n >= 26 && (f[0] == 0xC0 || f[0] == 0xA0); }

bool isEapol(const uint8_t* f, size_t n)
{
    if (n < 32) return false;
    if ((f[0] & 0x0C) != 0x08) return false;       // not a data frame
    if (f[1] & 0x40) return false;                  // Protected: the body is encrypted, so no readable header
    size_t h = 24;                                  // 802.11 MAC header: 3 addresses
    if ((f[1] & 0x03) == 0x03) h += 6;              // both ToDS and FromDS: a 4th address
    if (f[0] & 0x80) h += 2;                         // QoS data subtype: a QoS control field
    if (n < h + 8) return false;
    static const uint8_t snap[6] = {0xAA, 0xAA, 0x03, 0x00, 0x00, 0x00};  // LLC/SNAP
    return memcmp(f + h, snap, 6) == 0 && f[h + 6] == 0x88 && f[h + 7] == 0x8E;  // EAPOL EtherType
}

void Channels::add(int channel, int rssi)
{
    const float strong = std::clamp((rssi + 95) / 60.f, .05f, 1.f);
    for (int c = 1; c <= 13; ++c) load_[c] += strong * std::max(0.f, 1 - std::abs(c - channel) / 5.f);
}

int Channels::best() const
{
    int b = 1;
    for (const int c : {6, 11}) if (load_[c] < load_[b] - .01f) b = c;
    return b;
}

void Flood::add(uint32_t now, int n)
{
    if (now - start_ > window_) { start_ = now; count_ = 0; }
    count_ += n;
    if (count_ >= limit_) { hot_ = true; lastHot_ = now; }
}
}  // namespace core
