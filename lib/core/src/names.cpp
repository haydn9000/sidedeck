#include "names.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "airwaves.h"

namespace core {
namespace {
constexpr int PTR = 12, TXT = 16, SRV = 33;
constexpr size_t LONGEST = 40;
constexpr const char* SERVICES[] = {"_googlecast", "_airplay", "_companion-link", "_ipp", "_sonos", "_hap", "_smb", "_home-assistant", "_workstation",
                                    "_esphomelib", "_wled", "_shelly", "_matter", "_http"};

struct Writer {
    uint8_t* p;
    size_t n = 0;
    void two(int v) { p[n++] = v >> 8; p[n++] = v; }
    void label(const char* s) { const size_t k = strlen(s); p[n++] = k; memcpy(p + n, s, k); n += k; }
};

struct Reader {
    const uint8_t* p;
    size_t n, at = 0;
    bool good = true;
    int one() { if (at >= n) { good = false; return 0; } return p[at++]; }
    int two() { const int a = one(); return a << 8 | one(); }
    void skip(size_t k) { if (k > n - at) { good = false; at = n; } else at += k; }
    // Reads a name, and returns its first two parts. It may jump back to an earlier one; a few jumps are enough for anyone.
    void name(std::string& first, std::string& second)
    {
        first.clear();
        second.clear();
        size_t from = at, after = 0;
        for (int part = 0, jumps = 0; good && part < 40;) {
            if (from >= n) break;
            const int k = p[from++];
            if (!k) { at = after ? after : from; return; }
            if ((k & 0xC0) == 0xC0) {
                if (from >= n || ++jumps > 8) break;
                if (!after) after = from + 1;
                from = (k & 0x3F) << 8 | p[from];
                continue;
            }
            if (k > 63 || from + k > n) break;
            if (part < 2) (part ? second : first) = cleanText(p + from, k);
            from += k;
            ++part;
        }
        good = false;
    }
};
bool isService(const std::string& s) { return std::any_of(std::begin(SERVICES), std::end(SERVICES), [&](const char* k) { return s == k; }); }
}  // namespace

void Named::offer(std::string n, int r)
{
    while (!n.empty() && n.back() == ' ') n.pop_back();
    n.erase(0, n.find_first_not_of(' '));
    if (r <= rank || n.empty() || n == "localhost" || n[0] == '_') return;
    if (n.find_first_not_of("0123456789.-") == std::string::npos) return;  // only its number again
    if (n.size() == 12 && n.find_first_not_of("0123456789ABCDEFabcdef") == std::string::npos) return;  // or its hardware address
    size_t k = LONGEST;
    if (n.size() > k) { while (k && (n[k] & 0xC0) == 0x80) --k; n.resize(k); }
    name = std::move(n);
    rank = r;
}

size_t askName(uint8_t* out, uint32_t ip, uint16_t id)
{
    Writer w{out};
    w.two(id); w.two(0x0100); w.two(1); w.two(0); w.two(0); w.two(0);
    for (int i = 3; i >= 0; --i) { char b[4]; snprintf(b, sizeof b, "%u", static_cast<unsigned>(ip >> i * 8 & 255)); w.label(b); }
    w.label("in-addr"); w.label("arpa"); w.label("");
    w.two(PTR); w.two(1);
    return w.n;
}

size_t askServices(uint8_t* out)
{
    Writer w{out};
    w.two(0); w.two(0); w.two(std::size(SERVICES)); w.two(0); w.two(0); w.two(0);
    for (const char* s : SERVICES) { w.label(s); w.label("_tcp"); w.label("local"); w.label(""); w.two(PTR); w.two(0x8001); }  // answer only me
    return w.n;
}

size_t askNetbios(uint8_t* out, uint16_t id)
{
    Writer w{out};
    w.two(id); w.two(0); w.two(1); w.two(0); w.two(0); w.two(0);
    w.label("CKAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"); w.label("");  // "*": any name
    w.two(0x21); w.two(1);
    return w.n;
}

void readDns(const uint8_t* p, size_t n, Named& to)
{
    Reader r{p, n};
    r.two();
    const int flags = r.two(), asked = r.two();
    int answers = r.two();
    answers += r.two();
    answers += r.two();
    if (!r.good || !(flags & 0x8000) || flags & 15) return;
    std::string a, b, c, d;
    for (int i = 0; i < asked && r.good; ++i) { r.name(a, b); r.skip(4); }
    for (int i = 0; i < answers && i < 100 && r.good; ++i) {
        r.name(a, b);
        const int type = r.two();
        r.skip(6);
        const size_t size = r.two();
        if (!r.good || size > n - r.at) return;
        const size_t end = r.at + size;
        Reader in{p, n, r.at};
        if (type == PTR) {
            in.name(c, d);
            if (in.good && !isService(a)) to.offer(c, 2);                    // 5.1.168.192.in-addr.arpa -> its name
            else if (in.good && a != "_googlecast" && a != "_matter") {  // those two carry a number here
                if (const size_t at = c.find('@'); a == "_sonos" && at != std::string::npos) c.erase(0, at + 1);
                if (const size_t at = c.find(" ["); a == "_workstation" && at != std::string::npos) c.resize(at);
                to.offer(c, a == "_http" ? 2 : 3);
            }
        } else if (type == SRV) {
            in.skip(6);
            in.name(c, d);
            if (in.good) to.offer(c, 1);
        } else if (type == TXT && b == "_googlecast") {
            while (in.at < end) {
                const size_t k = in.one();
                if (k > end - in.at) break;
                if (k > 3 && !memcmp(p + in.at, "fn=", 3)) to.offer(cleanText(p + in.at + 3, k - 3), 4);  // "Kitchen speaker"
                in.at += k;
            }
        }
        r.at = end;
    }
}

void readNetbios(const uint8_t* p, size_t n, Named& to)
{
    // Header 12, the name asked for 34, type to length 10, then a count and 18 bytes for each name
    if (n < 57 || !(p[2] & 0x80) || p[12] != 32 || p[46] != 0 || p[47] != 0x21) return;
    for (size_t i = 0, at = 57; i < p[56] && at + 18 <= n; ++i, at += 18)
        if (p[at + 15] == 0 && !(p[at + 16] & 0x80)) { to.offer(cleanText(p + at, 15), 2); return; }  // the computer itself, not its group
}
}  // namespace core
