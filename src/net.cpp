#include <Arduino.h>
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_bsp.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_sntp.h>
#include <mbedtls/platform.h>

#include <algorithm>
#include <atomic>
#include <cmath>

#include "house.h"
#include "model.h"
#include "page.h"
#include "radar.h"
#include "services.h"
#include "ui.h"

// One task does everything here: joining Wi-Fi, the setup page, the clock and the weather.
namespace net {
namespace {
constexpr uint32_t SETUP_MS = 10 * 60 * 1000, WEATHER_MS = 15 * 60 * 1000, UNSEEN_MS = 3 * 60 * 60 * 1000, RETRY_MS = 60 * 1000, REST_MS = 10 * 60 * 1000;

struct Lock { Lock() { bsp_display_lock(0); } ~Lock() { bsp_display_unlock(); } };

WebServer server(80);
DNSServer dns;
String ssid, pass, token;
std::vector<String> nearby;
std::atomic<bool> wantSetup{false}, weatherNow{false};
bool serving = false, apOn = false, joining = false, failed = false, wasUp = false;
int wrong = 0;
uint32_t retryAfter = RETRY_MS;  // longer each time, because away from home looking for it only costs battery
uint32_t lastUse = 0, joinedAt = 0, triedAt = 0;
uint32_t weatherAt = 0, weatherWait = 0;  // the last try, and how long to wait after a failed one; 0 = it worked

// ---- Clock ----
// The weather service says how far local time is from UTC, daylight saving included. Fetching it regularly keeps it right.
void setZone(int offset)
{
    char z[24];
    const int a = abs(offset) / 60;
    snprintf(z, sizeof z, "LOC%c%d:%02d", offset >= 0 ? '-' : '+', a / 60, a % 60);  // POSIX counts the other way
    setenv("TZ", z, 1);
    tzset();
}

void onTime(timeval*) { model::get().timeValid = true; }

// ---- Requests to the internet ----
std::atomic<bool> working{false};

bool fetch(const String& url, JsonDocument& out)
{
    // Checking certificates is two seconds of hard work. The screen leaves only scraps of this core, which would make it
    // minutes, and the server hangs up. So the screen slows down a little until this is done
    working = true;
    struct Done { ~Done() { working = false; } } done;
    esp_http_client_config_t c = {};
    c.url = url.c_str();
    c.user_agent = "Sidedeck/1.0";
    c.timeout_ms = 8000;
    c.buffer_size = 1024;
    c.crt_bundle_attach = esp_crt_bundle_attach;
    esp_http_client_handle_t h = esp_http_client_init(&c);
    if (!h) return false;
    std::string body;
    if (esp_http_client_open(h, 0) == ESP_OK) {
        esp_http_client_fetch_headers(h);
        if (esp_http_client_get_status_code(h) == 200) {
            char b[512];
            for (int n; body.size() < 32768 && (n = esp_http_client_read(h, b, sizeof b)) > 0;) body.append(b, n);
        }
    }
    esp_http_client_cleanup(h);
    return !body.empty() && !deserializeJson(out, body);
}

String escape(const String& s)
{
    String o;
    for (const char c : s) {
        if (isalnum(static_cast<unsigned char>(c))) { o += c; continue; }
        char h[4];
        snprintf(h, sizeof h, "%%%02X", static_cast<unsigned char>(c));
        o += h;
    }
    return o;
}

bool findCity(const String& q, int count, JsonDocument& d)
{
    return fetch("https://geocoding-api.open-meteo.com/v1/search?name=" + escape(q) + "&count=" + count, d);
}

// A week of weather is too much for the fast memory
struct : ArduinoJson::Allocator {
    void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
    void deallocate(void* p) override { free(p); }
    void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM); }
} roomy;

bool updateWeather()
{
    String city;
    float lat, lon;
    { Lock l; const Model& m = model::get(); city = m.city.c_str(); lat = m.lat; lon = m.lon; }
    if (!city.length()) return true;
    if (std::isnan(lat)) {
        JsonDocument d;
        if (!findCity(city, 1, d)) return false;
        const JsonObject r = d["results"][0];
        Lock l;
        Model& m = model::get();
        if (city != m.city.c_str()) return false;  // changed meanwhile
        if (r.isNull()) { m.weatherError = "Could not find " + m.city; return false; }
        m.city = r["name"] | m.city.c_str();
        m.lat = lat = r["latitude"];
        m.lon = lon = r["longitude"];
        storage::saveSettings();
    }
    JsonDocument d(&roomy);
    if (!fetch("https://api.open-meteo.com/v1/forecast?latitude=" + String(lat, 3) + "&longitude=" + String(lon, 3) +
                   "&current=temperature_2m,weather_code,wind_speed_10m&hourly=temperature_2m,weather_code,wind_speed_10m"
                   "&daily=temperature_2m_max,temperature_2m_min,sunrise,sunset&forecast_days=7&timezone=auto&timeformat=unixtime", d) || d["current"].isNull()) return false;
    core::Forecast f;
    const JsonObject h = d["hourly"], y = d["daily"];
    f.start = h["time"][0] | 0;
    f.made = time(nullptr);
    f.lat = lat;
    f.lon = lon;
    f.offset = d["utc_offset_seconds"] | 0;
    if (h["temperature_2m"].size() < f.HOURS || y["sunset"].size() < f.DAYS || abs(f.offset) > 14 * 3600) return false;
    auto within = [](float v, int lo, int hi) { return static_cast<int>(std::clamp<long>(lroundf(v), lo, hi)); };
    for (int i = 0; i < f.HOURS; ++i) {
        f.temp[i] = within(h["temperature_2m"][i] | 0.f, -99, 99);
        f.code[i] = within(h["weather_code"][i] | 0.f, 0, 99);
        f.wind[i] = within(h["wind_speed_10m"][i] | 0.f, 0, 255);
    }
    auto clock = [&](int64_t t) { return static_cast<int16_t>(((t + f.offset) % 86400 + 86400) % 86400 / 60); };
    for (int i = 0; i < f.DAYS; ++i) {
        f.high[i] = within(y["temperature_2m_max"][i] | 0.f, -99, 99);
        f.low[i] = within(y["temperature_2m_min"][i] | 0.f, -99, 99);
        f.sunrise[i] = clock(y["sunrise"][i] | 0);
        f.sunset[i] = clock(y["sunset"][i] | 0);
    }
    {
        Lock l;
        Model& m = model::get();
        if (city != m.city.c_str() && lat != m.lat) return false;  // changed meanwhile
        m.forecast = f;
        m.weather.temp = d["current"]["temperature_2m"];
        m.weather.wind = d["current"]["wind_speed_10m"];
        m.weather.code = d["current"]["weather_code"];
        m.weather.seen = f.made;
        m.weatherError.clear();
        model::lookOutside(f.made);
        if (f.offset != m.utcOffset) { m.utcOffset = f.offset; setZone(f.offset); storage::saveSettings(); }
    }
    storage::saveForecast(false);
    return true;
}

// The service has new values every 15 minutes, so asking more often is of no use. With the screen off nobody looks:
// then only often enough to leave the house with a good forecast. After a failure it waits longer each time.
bool weatherDue(uint32_t ms)
{
    if (ui::gaming()) return false;
    if (weatherNow.exchange(false)) return true;
    return ms - weatherAt >= (weatherWait ? weatherWait : power::screenOn() ? WEATHER_MS : UNSEEN_MS);
}

// ---- The page ----
bool fromAp() { return apOn && server.client().localIP() == WiFi.softAPIP(); }  // that Wi-Fi has its own password

bool allowed()
{
    lastUse = millis();
    if (fromAp() || (token.length() && server.header("Cookie").indexOf("sd=" + token) >= 0)) return true;
    server.send(401, "text/plain", "Type the code first");
    return false;
}

void reply(const JsonDocument& d) { String s; serializeJson(d, s); server.sendHeader("Cache-Control", "no-store"); server.send(200, "application/json", s); }
void ok() { server.send(200, "application/json", "{}"); }
bool body(JsonDocument& d)
{
    // Browsers only let other websites send this type after asking first, and we never say yes.
    if (server.header("Content-Type").startsWith("application/json") && server.arg("plain").length() < 16384 && !deserializeJson(d, server.arg("plain"))) return true;
    server.send(400, "text/plain", "That did not look right");
    return false;
}
std::string clip(const char* s, size_t n)
{
    std::string o = s;
    if (o.size() > n) { while (n && (o[n] & 0xC0) == 0x80) --n; o.resize(n); }  // not through the middle of a letter
    return o;
}

void apiState()
{
    if (!allowed()) return;
    JsonDocument d;
    {
        Lock l;
        const Model& m = model::get();
        d["city"] = m.city; d["metric"] = m.metric; d["alarm"] = m.alarmOn; d["at"] = m.alarmMin; d["wifi"] = m.wifi;
        d["board"].to<JsonArray>(); d["radio"].to<JsonArray>();
        for (const Todo& b : m.board) { JsonObject o = d["board"].add<JsonObject>(); o["t"] = b.text; o["d"] = b.done; }
        for (const Track& r : m.stations) if (!r.card) { JsonObject o = d["radio"].add<JsonObject>(); o["n"] = r.title; o["s"] = r.sub; o["u"] = r.url; }
    }
    d["home"] = house::address();  // never the key
    {
        Lock l;
        const Model& m = model::get();
        d["homeSay"] = !m.home ? std::string() : !m.homeError.empty() ? m.homeError : m.lightsRead ? "Connected. Lights found: " + std::to_string(m.lights.size()) + "." : m.wifi ? std::string() : "Saved. It connects once the Sidedeck is on Wi-Fi.";
    }
    d["ssid"] = ssid;
    d["failed"] = failed;
    d["nets"].to<JsonArray>();
    for (const String& n : nearby) d["nets"].add(n);
    reply(d);
}

void apiLogin()
{
    JsonDocument d;
    if (!body(d)) return;
    lastUse = millis();
    String code;
    { Lock l; code = model::get().setupPass.c_str(); }
    if (code.length() && code == (d["code"] | "")) {
        char t[33];
        for (int i = 0; i < 4; ++i) snprintf(t + i * 8, 9, "%08lx", static_cast<unsigned long>(esp_random()));
        token = t;
        wrong = 0;
        server.sendHeader("Set-Cookie", "sd=" + token + "; HttpOnly; SameSite=Strict; Path=/");
        ok();
        return;
    }
    if (++wrong >= 5) { wantSetup = false; server.send(403, "text/plain", "Too many tries. Open Phone setup again on the device."); return; }
    server.send(403, "text/plain", "That is not the code on the screen");
}

void apiSave()
{
    JsonDocument d;
    if (!allowed() || !body(d)) return;
    {
        Lock l;
        Model& m = model::get();
        const std::string city = clip(d["city"] | "", 60);
        const bool picked = d["lat"].is<float>() && d["lon"].is<float>();
        if (city != m.city || picked) {
            m.city = city;
            m.lat = picked ? d["lat"].as<float>() : NAN;
            m.lon = picked ? d["lon"].as<float>() : NAN;
            m.weather = {};
            m.forecast = {};
            m.weatherError.clear();
            weatherNow = true;
        }
        m.metric = d["metric"] | true;
        m.alarmOn = d["alarm"] | false;
        m.alarmMin = std::clamp(d["at"] | 420, 0, 1439);
        m.board.clear();
        for (JsonObject b : d["board"].as<JsonArray>())
            if (m.board.size() < 40) m.board.push_back({clip(b["t"] | "", 160), b["d"] | false});
        std::vector<Track> list;
        for (JsonObject r : d["radio"].as<JsonArray>()) {
            const std::string u = clip(r["u"] | "", 200), n = clip(r["n"] | "", 60);
            if (list.size() < 20 && (!u.rfind("http://", 0) || !u.rfind("https://", 0))) list.push_back({n.empty() ? u : n, clip(r["s"] | "", 60), u});
        }
        for (const Track& t : m.stations) if (t.card) list.push_back(t);  // not on the page, and not its to remove
        if (!m.fromSd && (list.size() != m.stations.size() || !std::equal(list.begin(), list.end(), m.stations.begin(), [](const Track& a, const Track& b) { return a.url == b.url; }))) {
            audio::stop();
            m.track = 0;
        }
        m.stations = std::move(list);
        storage::saveSettings();
    }
    ok();
}

void join(const String& s, const String& p)
{
    failed = false;
    joining = true;
    triedAt = millis();
    WiFi.disconnect();
    WiFi.begin(s.c_str(), p.length() ? p.c_str() : nullptr);
}

void apiWifi()
{
    JsonDocument d;
    if (!allowed() || !body(d)) return;
    const String s = d["ssid"] | "", p = d["pass"] | "";
    if (!s.length() || s.length() > 32 || (p.length() && p.length() < 8) || p.length() > 63) { server.send(400, "text/plain", "A Wi-Fi password has at least 8 characters"); return; }
    ok();
    ssid = s;
    pass = p;
    { Lock l; model::get().wifiName = ssid.c_str(); }
    delay(200);  // let the answer out before the radio changes channel
    join(ssid, pass);
}

void apiHome()
{
    JsonDocument d;
    if (!allowed() || !body(d)) return;
    if (!house::set(d["url"] | "", d["key"] | "")) { server.send(400, "text/plain", "Check the address, and paste the whole access key"); return; }
    ok();
}

void apiCities()
{
    JsonDocument d, r, out;
    if (!allowed() || !body(d)) return;
    if (WiFi.status() != WL_CONNECTED) { server.send(503, "text/plain", "No internet yet. Just press Save: it is looked up after joining Wi-Fi."); return; }
    if (!findCity(d["q"] | "", 6, r)) { server.send(503, "text/plain", "The search did not answer. Try again."); return; }
    out.to<JsonArray>();
    for (JsonObject c : r["results"].as<JsonArray>()) {
        JsonObject o = out.add<JsonObject>();
        o["name"] = c["name"]; o["lat"] = c["latitude"]; o["lon"] = c["longitude"];
        o["where"] = String(c["admin1"] | "") + (c["admin1"].isNull() ? "" : ", ") + (c["country"] | "");
    }
    reply(out);
}

void apiTime()  // the phone knows the time, even with no internet
{
    JsonDocument d;
    if (!allowed() || !body(d)) return;
    const time_t now = d["now"] | 0;
    const int off = d["off"] | 0;
    if (now > 1700000000 && abs(off) <= 14 * 3600) {
        Lock l;
        Model& m = model::get();
        if (!m.wifi || !m.timeValid) { const timeval tv{now, 0}; settimeofday(&tv, nullptr); m.timeValid = true; }  // the internet knows better
        if (!m.weather.valid) { m.utcOffset = off; setZone(off); storage::saveSettings(); }
    }
    ok();
}

void home() { server.sendHeader("Cache-Control", "no-store"); server.send_P(200, "text/html", PAGE); lastUse = millis(); }

void scan()
{
    const int n = WiFi.scanNetworks();
    nearby.clear();
    for (int i = 0; i < n && nearby.size() < 15; ++i)
        if (const String s = WiFi.SSID(i); s.length() && std::find(nearby.begin(), nearby.end(), s) == nearby.end()) nearby.push_back(s);
    WiFi.scanDelete();
}

void openAp()
{
    String code;
    { Lock l; code = model::get().setupPass.c_str(); }
    joining = false;
    WiFi.disconnect();  // looking for a network would keep pulling the access point off its channel
    WiFi.mode(WIFI_AP_STA);
    scan();
    WiFi.softAP("Sidedeck", code.c_str(), 1, 0, 3);
    dns.start(53, "*", WiFi.softAPIP());  // makes phones open the page by themselves
    apOn = true;
}

void closeAp()
{
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apOn = false;
}

void setupTick(bool up)
{
    const uint32_t ms = millis();
    if (wantSetup && !serving) {
        serving = true;
        token = "";
        wrong = 0;
        lastUse = ms;
        if (up) scan();
        server.begin();
    }
    if (serving && !up && !apOn && !joining) openAp();
    // Once the phone has seen that it worked, only the home network is needed.
    if (apOn && up && ms - joinedAt > 20000) closeAp();
    if (serving && ms - lastUse > SETUP_MS) wantSetup = false;
    if (serving && !wantSetup) {
        server.stop();
        serving = false;
        token = "";
        if (apOn) closeAp();
        { Lock l; model::get().setup = wantSetup = false; model::get().setupPass.clear(); }
        if (!up && ssid.length()) join(ssid, pass);
    }
    if (apOn) dns.processNextRequest();
    if (serving) server.handleClient();
}

void task(void*)
{
    WiFi.persistent(false);
    WiFi.setHostname("sidedeck");
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    sntp_set_time_sync_notification_cb(onTime);
    {
        Preferences p;
        p.begin("sidedeck", true);
        ssid = p.getString("ssid", "");
        pass = p.getString("pass", "");
        p.end();
        Lock l;
        model::get().wifiName = ssid.c_str();
    }
    const char* wantHeaders[] = {"Cookie", "Content-Type"};
    server.collectHeaders(wantHeaders, 2);
    server.on("/", HTTP_GET, home);
    server.on("/api/state", HTTP_GET, apiState);
    server.on("/api/login", HTTP_POST, apiLogin);
    server.on("/api/save", HTTP_POST, apiSave);
    server.on("/api/wifi", HTTP_POST, apiWifi);
    server.on("/api/home", HTTP_POST, apiHome);
    server.on("/api/cities", HTTP_POST, apiCities);
    server.on("/api/time", HTTP_POST, apiTime);
    server.onNotFound([] {
        if (fromAp()) { server.sendHeader("Location", "http://192.168.4.1/"); server.send(302, "text/plain", ""); }
        else server.send(404, "text/plain", "Not found");
    });
    house::begin();
    if (ssid.length()) join(ssid, pass);

    for (;;) {
        const uint32_t ms = millis();
        const bool up = WiFi.status() == WL_CONNECTED;
        if (up != wasUp) {
            wasUp = up;
            {
                Lock l;
                Model& m = model::get();
                m.wifi = up;
                m.ip = up ? WiFi.localIP().toString().c_str() : "";
                if (up) m.prefix = __builtin_popcount(static_cast<uint32_t>(WiFi.subnetMask()));
            }
            if (up) {
                joining = failed = false;
                retryAfter = RETRY_MS;
                joinedAt = ms;
                Preferences p;
                p.begin("sidedeck", false);
                if (p.getString("ssid", "") != ssid || p.getString("pass", "") != pass) { p.putString("ssid", ssid); p.putString("pass", pass); }
                p.end();
                configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
                { Lock l; setZone(model::get().utcOffset); }  // configTime resets it
                weatherNow = true;
            }
        }
        static bool busy = false;
        if (!serving && !apOn && radar::run(up)) { busy = true; joining = false; continue; }
        if (busy) { busy = false; triedAt = millis() - REST_MS; }  // back to our own network at once
        if (!up && joining && ms - triedAt > 20000) { joining = false; failed = true; }
        if (!up && !joining && !apOn && !serving && ssid.length() && millis() - triedAt >= retryAfter) { join(ssid, pass); retryAfter = std::min(retryAfter * 2, REST_MS); }
        setupTick(up);
        if (up && weatherDue(ms)) {
            weatherWait = updateWeather() ? 0 : std::clamp(weatherWait * 2, RETRY_MS, WEATHER_MS);
            weatherAt = millis();
        }
        static uint32_t looked = 0;
        if (ms - looked > 5000 || !looked) {
            looked = ms | 1;
            const int signal = up ? WiFi.RSSI() : 0;
            Lock l;
            model::get().signal = signal;
            model::lookOutside(time(nullptr));
        }
        const bool near = house::run(up);  // its lights are on the screen: be quick
        delay(serving ? 5 : near ? 30 : 200);
    }
}
}  // namespace

bool busy() { return working || house::busy() || radar::state().capturing; }  // a capture must empty its buffer faster than the air fills it

void begin()
{
    // Secure connections need about 40 KB. Take it from the big external memory, not the small fast one.
    mbedtls_platform_set_calloc_free([](size_t n, size_t s) { return heap_caps_calloc_prefer(n, s, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_INTERNAL); }, free);
    setZone(model::get().utcOffset);
    // On the screen's own core: on the other one, "push" would keep it from ever getting the display lock.
    xTaskCreatePinnedToCore(task, "net", 10240, nullptr, 1, nullptr, 1);  // below the main loop, which has the buttons
}

void startSetup()
{
    Model& m = model::get();
    if (m.setup) return;
    if (m.setupPass.empty()) {  // still there if it was closed a moment ago and the access point is up
        char code[9];
        snprintf(code, sizeof code, "%08lu", static_cast<unsigned long>(esp_random() % 100000000));
        m.setupPass = code;
    }
    m.setup = true;
    wantSetup = true;
}

void stopSetup() { model::get().setup = false; wantSetup = false; }
}  // namespace net
