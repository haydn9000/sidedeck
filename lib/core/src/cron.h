#pragma once
#include <cstdint>
#include <string>

// A cron line: read, written, put into words, and when it runs next. It runs nothing.
namespace core {
class Cron {
public:
    enum Part { Minute, Hour, Day, Month, Weekday, PARTS };
    struct Moment { int year, month, day, hour, minute; };  // month and day from 1

    static int least(Part p) { return p == Day || p == Month; }
    static int most(Part p) { constexpr int M[] = {59, 23, 31, 12, 6}; return M[p]; }
    static uint64_t all(Part p) { return (uint64_t{2} << most(p)) - (uint64_t{1} << least(p)); }
    static uint64_t every(Part p, int step);  // from the lowest on

    int read(const std::string& line);        // -1 if it is good, else the part that is not, or PARTS if there aren't five. Then nothing changed
    std::string line() const;
    const std::string& text(Part p) const { return text_[p]; }
    uint64_t values(Part p) const { return values_[p]; }  // a bit for each. Sunday is 0
    void set(Part p, uint64_t values);        // none is the same as all
    std::string words() const;
    bool next(Moment& t) const;               // the first one after t. False: never

private:
    bool star(Part p) const { return text_[p][0] == '*'; }
    bool either() const { return !star(Day) && !star(Weekday); }  // cron's odd rule: with both given, one of them is enough
    bool runsOn(int year, int month, int day) const;
    std::string text_[PARTS] = {"*", "*", "*", "*", "*"};
    uint64_t values_[PARTS] = {all(Minute), all(Hour), all(Day), all(Month), all(Weekday)};
};
}  // namespace core
