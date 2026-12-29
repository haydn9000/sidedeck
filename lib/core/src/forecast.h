#pragma once
#include <algorithm>
#include <cstdint>

// The weather of the next seven days, hour by hour. Kept in flash, so there is weather without internet.
namespace core {
struct Forecast {
    static constexpr int DAYS = 7, HOURS = DAYS * 24, NEXT = 8;
    int64_t start = 0, made = 0;  // both in seconds since 1970. start: midnight of the first day where it is for. 0 = none
    float lat = 0, lon = 0;
    int32_t offset = 0;  // of local time, seconds
    int8_t temp[HOURS] = {};  // Celsius
    uint8_t code[HOURS] = {}, wind[HOURS] = {};  // WMO weather code, km/h
    int8_t high[DAYS] = {}, low[DAYS] = {};
    int16_t sunrise[DAYS] = {}, sunset[DAYS] = {};  // minutes after midnight

    struct View { int hour, day, hour0; int next[NEXT]; };  // hour and day: places in the lists above
    bool at(int64_t now, View& v) const  // false if it says nothing about this moment
    {
        const int64_t s = now - start;
        if (!start || s < 0 || s >= HOURS * 3600) return false;
        v.hour = static_cast<int>(s / 3600);
        v.day = v.hour / 24;
        v.hour0 = v.hour % 24;
        for (int i = 0; i < NEXT; ++i) v.next[i] = temp[std::min(v.hour + i, HOURS - 1)];
        return true;
    }
    bool isFor(float la, float lo) const { return start && la - lat < .01f && lat - la < .01f && lo - lon < .01f && lon - lo < .01f; }
};
}  // namespace core
