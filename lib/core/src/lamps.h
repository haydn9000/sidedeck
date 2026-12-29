#pragma once
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

// The lights of a Home Assistant server. What it and the setup page send is checked here first.
namespace core {
struct Light { std::string id, name; bool on = false, there = false; int want = -1; uint32_t quiet = 0; };  // want: 0 or 1 = asked for, not done yet

inline bool lightId(const std::string& s)  // goes into an address, so nothing but plain letters
{
    return s.size() > 6 && s.size() <= 120 && s.rfind("light.", 0) == 0 && std::all_of(s.begin() + 6, s.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

inline std::string lightName(std::string s, const std::string& id)
{
    for (char& c : s) if (static_cast<unsigned char>(c) < 32 || c == 127) c = ' ';
    s.erase(0, s.find_first_not_of(' '));
    if (s.empty()) { s = id.substr(6); std::replace(s.begin(), s.end(), '_', ' '); }
    size_t n = 96;
    if (s.size() > n) { while (n && (s[n] & 0xC0) == 0x80) --n; s.resize(n); }  // not through the middle of a letter
    return s;
}

// "homeassistant.local", "192.168.1.5:8123/lovelace" or "https://name.example" -> scheme, host and port only. Empty = no good
inline std::string homeAddress(std::string s)
{
    s.erase(0, s.find_first_not_of(' '));
    s.erase(s.find_last_not_of(' ') + 1);
    std::string low = s;
    for (char& c : low) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    const bool safe = low.rfind("https://", 0) == 0;
    std::string host = low.substr(safe ? 8 : low.rfind("http://", 0) == 0 ? 7 : 0);
    host = host.substr(0, host.find_first_of("/?#"));
    std::string port;
    if (const size_t p = host.find(':'); p != std::string::npos) {
        port = host.substr(p + 1);
        host.resize(p);
        if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos || atoi(port.c_str()) < 1 || atoi(port.c_str()) > 65535) return "";
    } else if (!safe) port = "8123";
    if (host.empty() || host.size() > 100 || !isalnum(static_cast<unsigned char>(host[0])) || host.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") != std::string::npos) return "";
    return (safe ? "https://" : "http://") + host + (port.empty() ? "" : ":" + port);
}

inline bool homeKey(const std::string& s)  // it goes into a header line
{
    return s.size() >= 20 && s.size() <= 600 && std::all_of(s.begin(), s.end(), [](char c) { return isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_'; });
}

enum class LightSort { Name, NameDown, OnFirst };
constexpr int LIGHT_SORTS = 3;
template <class Favorite> void arrange(std::vector<Light>& all, LightSort how, Favorite favorite)  // favorites are always first
{
    auto before = [](const std::string& a, const std::string& b) {
        return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) { return tolower(x) < tolower(y); });
    };
    std::sort(all.begin(), all.end(), [&](const Light& a, const Light& b) {
        if (const bool f = favorite(a), g = favorite(b); f != g) return f;
        const int x = a.on * 2 + a.there, y = b.on * 2 + b.there;
        if (how == LightSort::OnFirst && x != y) return x > y;
        return how == LightSort::NameDown ? before(b.name, a.name) : before(a.name, b.name);
    });
}
}  // namespace core
