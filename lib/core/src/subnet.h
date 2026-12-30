#pragma once
#include <cstdint>
#include <cstdio>

// An IPv4 address and the part of the network it is in. Addresses are numbers, the first of the four on top.
namespace core {
struct Subnet {
    uint32_t ip = 0;
    int prefix = 24;  // 0..32

    uint32_t mask() const { return prefix ? ~uint32_t{0} << (32 - prefix) : 0; }
    uint32_t network() const { return ip & mask(); }
    uint32_t last() const { return network() | ~mask(); }  // the broadcast address, up to /30
    bool broadcasts() const { return prefix < 31; }        // a /31 joins two devices (RFC 3021), a /32 is one
    uint32_t from() const { return network() + broadcasts(); }
    uint32_t to() const { return last() - broadcasts(); }
    uint32_t hosts() const { return to() - from() + 1; }
};

inline void addressText(char (&out)[16], uint32_t a) { snprintf(out, sizeof out, "%u.%u.%u.%u", unsigned(a >> 24), unsigned(a >> 16 & 255), unsigned(a >> 8 & 255), unsigned(a & 255)); }

// "10.0.0.1/8". Without the last part the prefix stays as it was. False, and nothing changed, if it is anything else
inline bool readSubnet(const char* s, Subnet& out)
{
    Subnet r{0, out.prefix};
    auto number = [&s](int most) {
        int v = 0, n = 0;
        for (; *s >= '0' && *s <= '9' && n < 3; ++s, ++n) v = v * 10 + *s - '0';
        return n && v <= most ? v : -1;
    };
    for (int i = 0; i < 4; ++i) {
        if (i && *s++ != '.') return false;
        const int v = number(255);
        if (v < 0) return false;
        r.ip = r.ip << 8 | static_cast<uint32_t>(v);
    }
    if (*s == '/') { ++s; if ((r.prefix = number(32)) < 0) return false; }
    if (*s) return false;
    out = r;
    return true;
}
}  // namespace core
