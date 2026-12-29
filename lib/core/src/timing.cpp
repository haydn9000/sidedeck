#include "timing.h"

#include <algorithm>
#include <cmath>

namespace core {
void Stopwatch::lap(uint64_t now)
{
    const uint64_t at = elapsed(now);
    lap_[count_++ % LAPS] = at - marked_;
    marked_ = at;
}

uint32_t Stopwatch::took(int back) const { return back < 0 || back >= kept() ? 0 : lap_[(count_ - 1 - back) % LAPS]; }

void Intervals::start(const Plan& p, uint64_t now)
{
    plan_ = {std::max(1, p.work), std::max(0, p.rest), std::max(1, p.rounds), std::max(0, p.ready)};
    phase_ = plan_.ready ? Phase::Ready : Phase::Work;
    paused_ = false;
    round_ = 1;
    said_ = 0;
    ends_ = now + length() * 1000ULL;
}

void Intervals::pause(uint64_t now) { if (running()) { held_ = ends_ > now ? ends_ - now : 0; paused_ = true; } }
void Intervals::resume(uint64_t now) { if (paused_) { ends_ = now + held_; paused_ = false; } }

float Intervals::left(uint64_t now) const
{
    if (phase_ == Phase::Off) return 0;
    return (paused_ ? held_ : ends_ > now ? ends_ - now : 0) / 1000.f;
}

float Intervals::part(uint64_t now) const { return phase_ == Phase::Off || !length() ? 0 : std::clamp(1 - left(now) / length(), 0.f, 1.f); }

Intervals::Event Intervals::step(uint64_t now)
{
    if (!running()) return Event::None;
    if (now < ends_) {
        const int s = (ends_ - now + 999) / 1000;
        if (s > 3) { said_ = 0; return Event::None; }
        if (s == said_ || length() < 5) return Event::None;
        said_ = s;
        return Event::Count;
    }
    // The next phase begins where this one should have ended, so nothing is lost when a step comes late
    said_ = 0;
    if (phase_ == Phase::Work && round_ >= plan_.rounds) { stop(); return Event::Done; }
    if (phase_ == Phase::Work && plan_.rest) phase_ = Phase::Rest;
    else { if (phase_ != Phase::Ready) ++round_; phase_ = Phase::Work; }
    ends_ += length() * 1000ULL;
    return phase_ == Phase::Work ? Event::Work : Event::Rest;
}

// Howard Hinnant's published way to count days: years begin in March, so a leap day comes last
long dayNumber(int year, int month, int day)
{
    year -= month <= 2;
    const long era = (year >= 0 ? year : year - 399) / 400;
    const long y = year - era * 400, d = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    return era * 146097 + y * 365 + y / 4 - y / 100 + d - 719468;
}

int daysIn(int year, int month) { return month == 12 ? 31 : dayNumber(year, month + 1, 1) - dayNumber(year, month, 1); }

Breath breathe(const float (&pattern)[4], float seconds)
{
    const float all = pattern[0] + pattern[1] + pattern[2] + pattern[3];
    float at = all > 0 ? std::fmod(std::max(0.f, seconds), all) : 0;
    int i = 0;
    while (i < 3 && at >= pattern[i]) at -= pattern[i++];
    const float k = pattern[i] > 0 ? std::min(1.f, at / pattern[i]) : 1, soft = k * k * (3 - 2 * k);
    return {i, std::max(0.f, pattern[i] - at), i == 0 ? soft : i == 1 ? 1 : i == 2 ? 1 - soft : 0};
}

void dropLetter(std::string& s)
{
    while (!s.empty()) {
        const unsigned char c = s.back();
        s.pop_back();
        if ((c & 0xC0) != 0x80) break;  // the first byte of the letter
    }
}
}  // namespace core
