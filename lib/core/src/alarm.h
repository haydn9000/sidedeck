#pragma once
#include <cstdint>

namespace core {
// Rings once when the clock passes the alarm minute, however irregularly it is checked.
class Alarm {
public:
    // day: any number that changes at midnight. minute: 0..1439.
    bool due(bool on, int alarmMinute, int day, int minute)
    {
        if (!on) { armed_ = false; return false; }
        const long now = day * 1440L + minute;
        if (!armed_ || alarmMinute != set_) { armed_ = true; set_ = alarmMinute; last_ = now; return false; }
        long next = day * 1440L + alarmMinute;
        if (next > now) next -= 1440;
        const bool ring = next > last_ && now - next < 10;  // not hours late after a clock change
        last_ = now;
        return ring;
    }
    static int minutesUntil(int alarmMinute, int minute) { const int d = alarmMinute - minute; return d > 0 ? d : d + 1440; }

private:
    bool armed_ = false;
    int set_ = -1;
    long last_ = 0;
};
}  // namespace core
