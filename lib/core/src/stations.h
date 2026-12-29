#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// Lines of /radio.txt on the SD card: "Name | what it plays | http://address". Someone else may have written them.
namespace core {
inline uint32_t markOf(const std::string& url)  // to remember a favorite in four bytes
{
    uint32_t h = 2166136261u;
    for (const char c : url) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
    return h;
}

struct Station { std::string name, about, url; };

inline bool readStation(std::string line, Station& out)
{
    if (line.size() > 400) return false;
    if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);  // Notepad may put this at the start of a file
    for (char& c : line) if (static_cast<unsigned char>(c) < 32) c = ' ';
    auto field = [](const std::string& s, size_t most) {
        const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
        std::string o = a == std::string::npos ? "" : s.substr(a, b - a + 1);
        if (o.size() > most) { while (most && (o[most] & 0xC0) == 0x80) --most; o.resize(most); }  // not through the middle of a letter
        return o;
    };
    const size_t a = line.find('|'), b = line.rfind('|');
    if (a == std::string::npos || line[line.find_first_not_of(' ')] == '#') return false;
    out = {field(line.substr(0, a), 40), a < b ? field(line.substr(a + 1, b - a - 1), 60) : "", field(line.substr(b + 1), 201)};
    const size_t host = out.url.rfind("http://", 0) == 0 ? 7 : out.url.rfind("https://", 0) == 0 ? 8 : 0;
    return !out.name.empty() && host && out.url.size() > host && out.url.size() <= 200 && out.url.find(' ') == std::string::npos;
}
// What a station says it plays. Some wrap it: Artist - text="Song" song_spot="M" ... Without an artist it is a commercial
inline std::string songOf(std::string s)
{
    for (char& c : s) if (static_cast<unsigned char>(c) < 32) c = ' ';
    const size_t a = s.find("text=\"");
    if (a == std::string::npos) return s;
    const size_t from = a + 6, to = s.find('"', from);
    const std::string by = s.substr(0, a), song = to == std::string::npos ? s.substr(from) : s.substr(from, to - from);
    return by.find_first_not_of(" -") == std::string::npos ? "" : by + song;
}
}  // namespace core
