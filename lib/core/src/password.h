#pragma once
#include <cstdint>
#include <cstring>
#include <string>

// Passwords nobody can guess. They are made, shown and forgotten; nothing is stored.
namespace core {
enum class Secret : uint8_t { Strong, Easy, Pin };  // Easy: without signs, and without letters that look alike

// random: 32 truly random bits with each call
template <class Random> std::string makeSecret(Secret kind, int length, Random random)
{
    static const char* SETS[][4] = {{"abcdefghijkmnopqrstuvwxyz", "ABCDEFGHJKLMNPQRSTUVWXYZ", "23456789", "!#$%&*+-=?@_"}, {"abcdefghijkmnpqrstuvwxyz", "ABCDEFGHJKLMNPQRSTUVWXYZ", "23456789", nullptr}, {"0123456789", nullptr, nullptr, nullptr}};
    const auto& sets = SETS[static_cast<int>(kind)];
    std::string all;
    int count = 0;
    for (; count < 4 && sets[count]; ++count) all += sets[count];
    auto below = [&](uint32_t n) { uint32_t v; do v = random(); while (v >= UINT32_MAX - UINT32_MAX % n); return v % n; };  // every one is equally likely
    std::string s;
    for (;;) {  // until each kind of letter is in it, which websites ask for; trying again keeps it fair
        s.clear();
        for (int i = 0; i < length; ++i) s += all[below(all.size())];
        int have = 0;
        for (int k = 0; k < count; ++k) have += s.find_first_of(sets[k]) != std::string::npos;
        if (have == count || length < count) return s;
    }
}

int secretBits(Secret kind, int length);  // how hard it is to guess: 2 to the power of this many tries
inline int secretBits(Secret kind, int length) { return length * (kind == Secret::Strong ? 6.109f : kind == Secret::Easy ? 5.807f : 3.322f); }
}  // namespace core
