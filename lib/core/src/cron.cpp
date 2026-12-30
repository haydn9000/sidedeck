#include "cron.h"

#include <algorithm>
#include <cstdio>
#include <vector>

#include "timing.h"

namespace core {
namespace {
const char* const MONTHS[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
const char* const DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
constexpr uint64_t WEEK = 0x3E, WEEKEND = 0x41;

char low(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

// A number, or the first three letters of a month or day. -1 if it is neither
int value(const char*& s, Cron::Part p)
{
    if (*s >= '0' && *s <= '9') {
        int v = 0, n = 0;
        for (; *s >= '0' && *s <= '9' && n < 3; ++s, ++n) v = v * 10 + *s - '0';
        return v;
    }
    const int count = p == Cron::Month ? 12 : p == Cron::Weekday ? 7 : 0;
    for (int i = 0; i < count; ++i) {
        const char* name = p == Cron::Month ? MONTHS[i] : DAYS[i];
        if (low(s[0]) == low(name[0]) && low(s[1]) == name[1] && low(s[2]) == name[2]) { s += 3; return i + Cron::least(p); }
    }
    return -1;
}

bool readPart(const std::string& text, Cron::Part p, uint64_t& out)
{
    const int least = Cron::least(p), most = p == Cron::Weekday ? 7 : Cron::most(p);  // Sunday is 0 and 7
    const char* s = text.c_str();
    out = 0;
    for (;;) {
        int from = least, to = Cron::most(p), step = 1;
        bool many = true;
        if (*s == '*') ++s;
        else {
            from = to = value(s, p);
            many = *s == '-';
            if (many) to = value(++s, p);
            if (from < least || to > most || to < from) return false;
        }
        if (*s == '/') {
            if (!many) return false;  // "5/10": every cron reads that differently
            ++s;
            if (*s < '0' || *s > '9' || (step = value(s, Cron::Minute)) < 1) return false;
        }
        for (int v = from; v <= to; v += step) out |= uint64_t{1} << (p == Cron::Weekday ? v % 7 : v);
        if (!*s) return true;
        if (*s++ != ',') return false;
    }
}

std::vector<int> listOf(uint64_t values)
{
    std::vector<int> v;
    for (int i = 0; i < 64; ++i) if (values >> i & 1) v.push_back(i);
    return v;
}

int stepOf(const std::vector<int>& v)  // the same distance between all of them, or 0
{
    if (v.size() < 2) return 0;
    for (size_t i = 2; i < v.size(); ++i) if (v[i] - v[i - 1] != v[1] - v[0]) return 0;
    return v[1] - v[0];
}

// */15 only comes out even when it divides the hour: */40 is at 0 and 40, not every 40 minutes
bool even(Cron::Part p, uint64_t values, int step) { return step > 1 && (Cron::most(p) - Cron::least(p) + 1) % step == 0 && values == Cron::every(p, step); }

std::string name(Cron::Part p, int v)
{
    char b[8];
    snprintf(b, sizeof b, p == Cron::Hour ? "%02d:00" : "%d", v);
    return p == Cron::Month ? MONTHS[v - 1] : p == Cron::Weekday ? DAYS[v] : b;
}

std::string join(const std::vector<std::string>& v)
{
    std::string s;
    for (size_t i = 0; i < v.size(); ++i) s += (i ? i + 1 == v.size() ? " and " : ", " : "") + v[i];
    return s;
}

std::string names(Cron::Part p, uint64_t values)  // "1, 5 to 9 and 20"
{
    const auto v = listOf(values);
    if (const int step = stepOf(v); step > 1 && v.size() > 3) return name(p, v.front()) + " to " + name(p, v.back()) + " in steps of " + std::to_string(step);
    std::vector<std::string> out;
    for (size_t i = 0, j; i < v.size(); i = j) {
        for (j = i + 1; j < v.size() && v[j] == v[j - 1] + 1;) ++j;
        if (j - i > 2) out.push_back(name(p, v[i]) + " to " + name(p, v[j - 1]));
        else for (size_t k = i; k < j; ++k) out.push_back(name(p, v[k]));
    }
    return join(out);
}
}  // namespace

uint64_t Cron::every(Part p, int step)
{
    uint64_t v = 0;
    for (int i = least(p); i <= most(p); i += step) v |= uint64_t{1} << i;
    return v;
}

int Cron::read(const std::string& line)
{
    std::vector<std::string> part;
    for (size_t i = 0; (i = line.find_first_not_of(" \t", i)) != std::string::npos;) {
        const size_t end = std::min(line.find_first_of(" \t", i), line.size());
        part.push_back(line.substr(i, end - i));
        i = end;
    }
    if (part.size() != PARTS) return PARTS;
    uint64_t v[PARTS];
    for (int i = 0; i < PARTS; ++i) if (!readPart(part[i], static_cast<Part>(i), v[i])) return i;
    for (int i = 0; i < PARTS; ++i) { text_[i] = part[i]; values_[i] = v[i]; }
    return -1;
}

std::string Cron::line() const
{
    std::string s = text_[0];
    for (int i = 1; i < PARTS; ++i) s += ' ' + text_[i];
    return s;
}

void Cron::set(Part p, uint64_t values)
{
    values &= all(p);
    if (!values) values = all(p);
    values_[p] = values;
    auto& s = text_[p];
    const auto v = listOf(values);
    const int step = stepOf(v);
    const bool days = p == Day || p == Weekday;  // a star there would change how the two go together
    if (values == all(p)) s = "*";
    else if (!days && (even(p, values, step) || (v.size() > 3 && step > 1 && values == every(p, step)))) s = "*/" + std::to_string(step);
    else if (step > 1 && v.size() > 3) s = std::to_string(v.front()) + '-' + std::to_string(v.back()) + '/' + std::to_string(step);
    else {
        s.clear();
        for (size_t i = 0, j; i < v.size(); i = j) {
            for (j = i + 1; j < v.size() && v[j] == v[j - 1] + 1;) ++j;
            if (j - i < 3) j = i + 1;
            if (i) s += ',';
            s += std::to_string(v[i]);
            if (j - i > 2) s += '-' + std::to_string(v[j - 1]);
        }
    }
}

std::string Cron::words() const
{
    const auto minutes = listOf(values_[Minute]), hours = listOf(values_[Hour]);
    const bool anyHour = values_[Hour] == all(Hour);
    const int minuteStep = stepOf(minutes), hourStep = stepOf(hours);
    char b[48];
    std::string s;
    if (minutes.size() == 1 && !anyHour && hours.size() <= 4) {  // plain times of day
        std::vector<std::string> at;
        for (const int h : hours) { snprintf(b, sizeof b, "%02d:%02d", h, minutes[0]); at.push_back(b); }
        s = "At " + join(at);
    } else {
        if (values_[Minute] == all(Minute)) s = "Every minute";
        else if (even(Minute, values_[Minute], minuteStep)) s = "Every " + std::to_string(minuteStep) + " minutes";
        else if (minutes.size() == 1 && !minutes[0]) s = anyHour ? "Every hour, on the hour" : "On the hour";
        else s = "At minute " + names(Minute, values_[Minute]);
        if (anyHour) { if (minutes.size() < 60 && !(minutes.size() == 1 && !minutes[0]) && !even(Minute, values_[Minute], minuteStep)) s += " of every hour"; }
        else if (even(Hour, values_[Hour], hourStep)) s += ", every " + std::to_string(hourStep) + " hours";
        else if (hourStep == 1 && hours.size() > 2) {  // up to the last time it really runs
            snprintf(b, sizeof b, ", from %02d:%02d to %02d:%02d", hours.front(), minutes.front(), hours.back(), minutes.back());
            s += b;
        } else s += ", in the hours " + names(Hour, values_[Hour]);
    }
    const uint64_t week = values_[Weekday];
    const bool anyDay = values_[Day] == all(Day), anyWeekday = week == all(Weekday);
    const std::string on = week == WEEK ? "Monday to Friday" : week == WEEKEND ? "Saturday and Sunday" : names(Weekday, week);
    if (either() && (anyDay || anyWeekday)) s += ", every day";  // "1-31" with a weekday: one is enough, so always
    else if (anyDay && anyWeekday) s += ", every day";
    else {
        if (!anyDay) s += ", on day " + names(Day, values_[Day]) + " of the month";
        if (!anyWeekday) s += anyDay ? ", " + on : (either() ? ", and also every " : ", but only on ") + on;
    }
    if (values_[Month] != all(Month)) s += ", in " + names(Month, values_[Month]);
    return s;
}

bool Cron::runsOn(int year, int month, int day) const
{
    if (!(values_[Month] >> month & 1)) return false;
    const bool a = values_[Day] >> day & 1, b = values_[Weekday] >> (dayNumber(year, month, day) + 4) % 7 & 1;  // 1 January 1970 was a Thursday
    return either() ? a || b : a && b;
}

bool Cron::next(Moment& t) const
{
    Moment n = t;
    ++n.minute;
    // A 29 February on one weekday comes back within 40 years, also across 2100
    for (int i = 0; i < 366 * 40; ++i) {
        if (runsOn(n.year, n.month, n.day))
            for (; n.hour < 24; ++n.hour, n.minute = 0)
                if (values_[Hour] >> n.hour & 1)
                    for (; n.minute < 60; ++n.minute) if (values_[Minute] >> n.minute & 1) { t = n; return true; }
        n.hour = n.minute = 0;
        if (++n.day > daysIn(n.year, n.month)) { n.day = 1; if (++n.month > 12) { n.month = 1; ++n.year; } }
    }
    return false;
}
}  // namespace core
