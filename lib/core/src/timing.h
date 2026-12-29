#pragma once
#include <cstdint>
#include <string>

// Stopwatch, work and rest rounds, days until a date, breathing, and typing. Times are milliseconds of a clock that only goes up.
namespace core {
class Stopwatch {
public:
    static constexpr int LAPS = 50;
    bool running() const { return running_; }
    uint64_t elapsed(uint64_t now) const { return before_ + (running_ ? now - since_ : 0); }
    void start(uint64_t now) { if (!running_) { running_ = true; since_ = now; } }
    void stop(uint64_t now) { before_ = elapsed(now); running_ = false; }
    void reset() { *this = {}; }
    void lap(uint64_t now);                           // when it is full, the oldest one goes
    int laps() const { return count_; }               // how many were taken
    int kept() const { return count_ < LAPS ? count_ : LAPS; }
    uint32_t took(int back) const;                    // back: 0 is the newest lap

private:
    bool running_ = false;
    int count_ = 0;
    uint64_t since_ = 0, before_ = 0, marked_ = 0;
    uint32_t lap_[LAPS] = {};
};

// Work, rest, work, rest... For studying and for training
class Intervals {
public:
    struct Plan { int work = 0, rest = 0, rounds = 0, ready = 0; };  // seconds. ready: before the first round
    enum class Phase { Off, Ready, Work, Rest };
    enum class Event { None, Work, Rest, Done, Count };  // Count: three, two, one
    void start(const Plan& p, uint64_t now);
    void stop() { phase_ = Phase::Off; paused_ = false; }
    void pause(uint64_t now);
    void resume(uint64_t now);
    Event step(uint64_t now);
    Phase phase() const { return phase_; }
    bool running() const { return phase_ != Phase::Off && !paused_; }
    bool paused() const { return paused_; }
    int round() const { return round_; }  // from 1
    const Plan& plan() const { return plan_; }
    float left(uint64_t now) const;       // seconds of this phase
    float part(uint64_t now) const;       // 0..1, how much of it is over

private:
    int length() const { return phase_ == Phase::Ready ? plan_.ready : phase_ == Phase::Work ? plan_.work : plan_.rest; }
    Plan plan_;
    Phase phase_ = Phase::Off;
    bool paused_ = false;
    int round_ = 0, said_ = 0;
    uint64_t ends_ = 0, held_ = 0;  // held: what was left when it was paused
};

long dayNumber(int year, int month, int day);  // days since 1 January 1970
int daysIn(int year, int month);

struct Breath { int phase; float left, size; };  // phase: 0 in, 1 hold, 2 out, 3 hold. left: seconds of it. size: 0..1 of the lungs
Breath breathe(const float (&pattern)[4], float seconds);

void dropLetter(std::string& s);  // the last one, also when it takes more than one byte
}  // namespace core
