#pragma once
#include <algorithm>
#include <cstdint>

namespace core {

// Resting voltage of a single LiPo cell to percent. Reads high while charging, low under load.
inline float batteryPercent(float v)
{
    constexpr float V[] = {3.30f, 3.60f, 3.70f, 3.75f, 3.79f, 3.83f, 3.87f, 3.92f, 3.98f, 4.06f, 4.15f};
    if (!(v > V[0])) return 0;
    for (int i = 1; i <= 10; ++i)
        if (v < V[i]) return (i - 1) * 10 + 10 * (v - V[i - 1]) / (V[i] - V[i - 1]);
    return 100;
}

// One reading a minute since the device was turned on: how fast the percentage moves
class BatteryLog {
public:
    static constexpr int KEEP = 120, LEARN = 20;  // two hours; minutes before the speed means anything
    void add(float percent, bool charging, bool lit)
    {
        if (charging != charging_ || lit != lit_) run_ = 0;  // another load: start again
        charging_ = charging;
        lit_ = lit;
        percent_[next_] = std::clamp(percent, 0.f, 100.f);
        next_ = (next_ + 1) % KEEP;
        run_ = std::min(run_ + 1, KEEP);
    }
    int run() const { return run_; }  // minutes with the same load
    bool speed(float& perHour) const  // percent per hour, a line through this run
    {
        const int n = run_;
        if (n < LEARN) return false;
        float sx = 0, sy = 0, sxx = 0, sxy = 0;
        for (int i = 0; i < n; ++i) { const float y = percent_[(next_ - n + i + KEEP) % KEEP]; sx += i; sy += y; sxx += float(i) * i; sxy += i * y; }
        perHour = 60 * (n * sxy - sx * sy) / (n * sxx - sx * sx);
        return true;
    }

private:
    float percent_[KEEP] = {};
    bool charging_ = false, lit_ = true;
    int next_ = 0, run_ = 0;
};

// One reading an hour for seven days. Hours it slept through stay empty.
class WeekLog {
public:
    static constexpr int KEEP = 7 * 24;
    // hour: since 1970. Returns true for the first reading of an hour.
    bool add(int32_t hour, int percent, bool charging)
    {
        const bool fresh = hour != newest_;
        if (hour < newest_ - 1 || hour - newest_ >= KEEP) clear();  // the clock was set back, or it was off for a week
        else if (hour < newest_) return false;
        else for (int32_t h = newest_ + 1; h < hour; ++h) slot_[h % KEEP] = 0;
        newest_ = hour;
        slot_[hour % KEEP] = static_cast<uint8_t>(1 + std::clamp(percent, 0, 100) + (charging ? 128 : 0));
        return fresh;
    }
    void clear() { *this = {}; }
    int at(int i) const { return (raw(i) & 127) - 1; }  // 0 = a week ago, KEEP - 1 = the newest. -1 = nothing
    bool chargingAt(int i) const { return raw(i) & 128; }

private:
    uint8_t raw(int i) const { const int32_t h = newest_ - KEEP + 1 + i; return h < 0 ? 0 : slot_[h % KEEP]; }
    int32_t newest_ = -1;
    uint8_t slot_[KEEP] = {};
};

// What one sleep used
struct Slept {
    static constexpr int32_t ENOUGH = 6 * 3600;
    static constexpr float DROP = 3;  // percent. Less is lost in the noise: in the middle of a charge it is 12 thousandths of a volt
    int32_t seconds = 0;  // 0 = none yet
    float used = 0;       // percent
    bool sure() const { return seconds >= ENOUGH && used >= DROP; }
    float perHour() const { return used * 3600 / seconds; }
};

// False if this sleep says nothing: the battery went up, or the clock makes no sense
inline bool judgeSleep(float voltsBefore, float voltsAfter, int64_t seconds, Slept& out)
{
    const float used = batteryPercent(voltsBefore) - batteryPercent(voltsAfter);
    if (seconds <= 0 || seconds > 400LL * 86400 || voltsAfter > voltsBefore) return false;
    out = {static_cast<int32_t>(seconds), used};
    return true;
}

// The board does not protect the battery, so the software has to. Time to turn off for its sake?
class EmptyBattery {
public:
    static constexpr float EMPTY = 3.40f;    // volts, in use. Below it the 3.3 V supply sags too
    static constexpr float DANGER = 3.20f;   // from here on not even an alarm wakes it
    static constexpr uint32_t SURE = 20000;  // ms: a loud sound pulls the voltage down for a moment
    // powered: a computer is on the USB port. Below 2.5 V there is no battery
    bool update(float volts, bool powered, uint32_t ms)
    {
        if (powered || volts > EMPTY || volts < 2.5f) low_ = false;
        else if (!low_) { low_ = true; since_ = ms; }
        return low_ && ms - since_ >= SURE;
    }

private:
    bool low_ = false;
    uint32_t since_ = 0;
};

// Nothing happened for so many minutes, 0 = never mind
class Idle {
public:
    bool update(bool idle, int minutes, uint32_t ms)
    {
        if (!idle) { since_ = ms; return false; }
        return minutes > 0 && ms - since_ >= minutes * 60000u;
    }

private:
    uint32_t since_ = 0;
};

// Kept in flash
struct BatteryMemory {
    WeekLog week;
    Slept last;
    float asleep = 0, lit = 0;  // percent per hour, asleep and with the screen on. 0 = not known yet
};
}  // namespace core
