#include "model.h"

#include <algorithm>

namespace model {
Model& get()
{
    static Model m;
    return m;
}

void lookOutside(time_t now)
{
    Model& m = get();
    Weather& w = m.weather;
    const core::Forecast& f = m.forecast;
    core::Forecast::View v;
    w.valid = m.timeValid && f.at(now, v);
    if (!w.valid) return;
    w.at = f.made;
    w.high = f.high[v.day];
    w.low = f.low[v.day];
    w.sunrise = f.sunrise[v.day];
    w.sunset = f.sunset[v.day];
    w.hour0 = v.hour0;
    std::copy_n(v.next, 8, w.hourTemp);
    if (w.seen && now - w.seen < 3600) return;
    w.temp = f.temp[v.hour];
    w.wind = f.wind[v.hour];
    w.code = f.code[v.hour];
}

Sky sky(const Weather& w)
{
    if (!w.valid || w.code <= 1) return Sky::Clear;
    if (w.code <= 48) return Sky::Cloud;
    if ((w.code >= 71 && w.code <= 77) || w.code == 85 || w.code == 86) return Sky::Snow;
    return Sky::Rain;
}

const char* describe(int code)
{
    switch (code) {
        case 0: return "Clear";
        case 1: return "Mostly clear";
        case 2: return "Some cloud";
        case 3: return "Cloudy";
        case 45: case 48: return "Fog";
        case 51: case 53: case 55: return "Drizzle";
        case 56: case 57: case 66: case 67: return "Freezing rain";
        case 61: case 80: return "Light rain";
        case 63: case 81: return "Rain";
        case 65: case 82: return "Heavy rain";
        case 71: case 85: return "Light snow";
        case 73: return "Snow";
        case 75: case 86: return "Heavy snow";
        case 77: return "Snow grains";
        default: return code >= 95 ? "Thunderstorm" : "Changeable";
    }
}
}  // namespace model
