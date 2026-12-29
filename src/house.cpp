#include "house.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_bsp.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <vector>

#include "model.h"

// The key opens the whole house: it stays in here, goes only to the address it was given for, and is never printed.
namespace house {
namespace {
constexpr uint32_t SEEN = 1500, STEP = 200, AGAIN = 10 * 60 * 1000, RETRY = 8000, QUIET = 2500;
constexpr size_t MOST = 60;

struct Lock { Lock() { bsp_display_lock(0); } ~Lock() { bsp_display_unlock(); } };

std::string server, key;
esp_http_client_handle_t line = nullptr;  // kept open, so a tap is quick
std::atomic<bool> reading{false};
bool fresh = false;  // just set up: read the list even with nobody looking
uint32_t readAt = 0, wait = 0, stepAt = 0;
size_t turn = 0;

void hangUp() { if (line) esp_http_client_cleanup(line); line = nullptr; }

esp_err_t onData(esp_http_client_event_t* e)
{
    auto* body = static_cast<std::string*>(e->user_data);
    if (e->event_id == HTTP_EVENT_ON_DATA && body && body->size() + e->data_len <= 16384) body->append(static_cast<const char*>(e->data), e->data_len);
    return ESP_OK;
}

esp_http_client_handle_t dial(const std::string& url, int timeout)
{
    esp_http_client_config_t c = {};
    c.url = url.c_str();
    c.user_agent = "Sidedeck/1.0";
    c.timeout_ms = timeout;
    c.buffer_size = c.buffer_size_tx = 1024;
    c.crt_bundle_attach = esp_crt_bundle_attach;
    c.disable_auto_redirect = true;  // the key is for this address only
    c.keep_alive_enable = true;
    c.event_handler = onData;
    esp_http_client_handle_t h = esp_http_client_init(&c);
    if (h) esp_http_client_set_header(h, "Authorization", ("Bearer " + key).c_str());
    return h;
}

// Returns the status, 0 = no answer
int ask(const std::string& path, const char* post = nullptr, std::string* body = nullptr)
{
    const std::string url = server + path;
    for (int go = 0; go < 2; ++go) {  // the server may have closed the line since the last time
        const bool old = line;
        if (!line) line = dial(url, 6000);
        if (!line) return 0;
        if (body) body->clear();
        esp_http_client_set_user_data(line, body);
        esp_http_client_set_url(line, url.c_str());
        esp_http_client_set_method(line, post ? HTTP_METHOD_POST : HTTP_METHOD_GET);
        esp_http_client_set_post_field(line, post, post ? strlen(post) : 0);
        if (post) esp_http_client_set_header(line, "Content-Type", "application/json");
        else esp_http_client_delete_header(line, "Content-Length");  // the library leaves the one of the last post: then the server eats the next question
        const esp_err_t e = esp_http_client_perform(line);
        const int status = esp_http_client_get_status_code(line);
        esp_http_client_set_user_data(line, nullptr);
        if (e == ESP_OK) return status;
        hangUp();
        if (!old) break;
    }
    return 0;
}

const char* trouble(int status)
{
    if (status == 401 || status == 403) return "Home Assistant did not accept the access key.";
    if (!status && server.find(".local") != std::string::npos) return "Home Assistant did not answer. Is it on? If so, try its number as the address, like 192.168.1.5:8123.";
    if (!status) return "Home Assistant did not answer. Is it on, and is the address right?";
    return "Home Assistant gave an answer the Sidedeck does not understand.";
}

struct Stream {  // for ArduinoJson: the list can be a megabyte, so it is read piece by piece
    explicit Stream(esp_http_client_handle_t c) : h(c), start(millis()), last(start) {}
    esp_http_client_handle_t h;
    char buf[1024];
    int n = 0, at = 0;
    uint32_t start, last;  // with the radio on it can take half a minute. That is fine while something keeps coming
    bool more()
    {
        if (at < n) return true;
        at = 0;
        n = millis() - last < 8000 && millis() - start < 90000 ? esp_http_client_read(h, buf, sizeof buf) : 0;
        if (n > 0) last = millis();
        return n > 0;
    }
    int read() { return more() ? static_cast<unsigned char>(buf[at++]) : -1; }
    size_t readBytes(char* out, size_t want)
    {
        size_t k = 0;
        while (k < want && more()) out[k++] = buf[at++];
        return k;
    }
    int next() { int c; do c = read(); while (c == ' ' || c == '\n' || c == '\r' || c == '\t'); return c; }
};

int readAll(std::vector<core::Light>& out)
{
    reading = true;
    struct Done { ~Done() { reading = false; } } done;
    esp_http_client_handle_t h = dial(server + "/api/states", 8000);
    if (!h) return 0;
    int status = 0;
    if (esp_http_client_open(h, 0) == ESP_OK && esp_http_client_fetch_headers(h) >= 0) status = esp_http_client_get_status_code(h);
    if (status == 200) {
        JsonDocument want, d;
        want["entity_id"] = want["state"] = want["attributes"]["friendly_name"] = true;
        auto s = std::make_unique<Stream>(h);
        int c = s->next();
        if (c != '[') status = -1;
        while (status == 200 && c != ']') {
            if (deserializeJson(d, *s, DeserializationOption::Filter(want), DeserializationOption::NestingLimit(20))) { status = -1; break; }
            core::Light l;
            l.id = d["entity_id"] | "";
            if (core::lightId(l.id) && out.size() < MOST) {
                l.name = core::lightName(d["attributes"]["friendly_name"] | "", l.id);
                const std::string state = d["state"] | "";
                l.on = state == "on";
                l.there = l.on || state == "off";
                out.push_back(std::move(l));
            }
            c = s->next();
            if (c != ',' && c != ']') status = -1;
        }
    }
    esp_http_client_cleanup(h);
    return status;
}

void refresh()
{
    std::vector<core::Light> all;
    const int status = readAll(all);
    readAt = millis();
    Lock l;
    Model& m = model::get();
    wait = AGAIN;
    if (status < 0 && !m.lights.empty()) return;  // the list from before still works
    if (status != 200) { m.homeError = trouble(status); wait = RETRY; return; }
    fresh = false;
    for (core::Light& n : all) for (const core::Light& o : m.lights) if (o.id == n.id) { n.want = o.want; if (o.quiet) { n.quiet = o.quiet; n.on = o.on; } }
    m.lights = std::move(all);
    m.homeError.clear();
    m.lightsRead = m.lightsMoved = true;
}

// Never "toggle": asking twice must not undo it
bool send(int want)
{
    JsonDocument d;
    std::vector<std::string> ids;
    { Lock l; for (const core::Light& k : model::get().lights) if (k.want == want) ids.push_back(k.id); }
    if (ids.empty()) return false;
    for (const std::string& s : ids) d["entity_id"].add(s);
    std::string body;
    serializeJson(d, body);
    const int status = ask(want ? "/api/services/light/turn_on" : "/api/services/light/turn_off", body.c_str());
    Lock l;
    Model& m = model::get();
    for (core::Light& k : m.lights)
        if (k.want == want && std::find(ids.begin(), ids.end(), k.id) != ids.end()) {  // or it was tapped again meanwhile
            k.want = -1;
            if (status == 200) { k.on = want; k.quiet = (millis() + QUIET) | 1; }  // some lights take a while to say so
        }
    m.homeError = status == 200 ? "" : status == 400 || status >= 500 ? "Home Assistant could not switch that. Does it work there?" : trouble(status);
    if (status == 401 || status == 403) hangUp();
    return true;
}

void lookAtNext()
{
    std::string id, body;
    {
        Lock l;
        auto& all = model::get().lights;
        if (all.empty()) return;
        core::Light& k = all[++turn % all.size()];
        if (k.quiet && static_cast<int32_t>(millis() - k.quiet) < 0) return;
        k.quiet = 0;
        id = k.id;
    }
    const int status = ask("/api/states/" + id, nullptr, &body);
    JsonDocument want, d;
    want["state"] = true;
    const bool good = status == 200 && !deserializeJson(d, body, DeserializationOption::Filter(want), DeserializationOption::NestingLimit(20));
    Lock l;
    Model& m = model::get();
    if (!good && status != 404) { m.homeError = trouble(status); wait = RETRY; readAt = millis(); return; }
    const std::string state = d["state"] | "";
    for (core::Light& k : m.lights) if (k.id == id && !k.quiet) { k.on = state == "on"; k.there = k.on || state == "off"; }
}
}  // namespace

void begin()
{
    Preferences p;
    p.begin("sidedeck", true);
    server = p.getString("haurl", "").c_str();
    key = p.getString("hakey", "").c_str();
    p.end();
    Lock l;
    model::get().home = !server.empty();
}

bool set(const std::string& address, const std::string& k)
{
    const std::string to = core::homeAddress(address);
    if (!address.empty()) {
        if (to.empty() || (k.empty() ? to != server || key.empty() : !core::homeKey(k))) return false;
        if (!k.empty()) key = k;
    } else key.clear();
    server = to;
    hangUp();
    Preferences p;
    p.begin("sidedeck", false);
    if (server.empty()) { p.remove("haurl"); p.remove("hakey"); }
    else { p.putString("haurl", server.c_str()); p.putString("hakey", key.c_str()); }
    p.end();
    readAt = wait = 0;
    fresh = !server.empty();
    Lock l;
    Model& m = model::get();
    m.home = fresh;
    m.lights.clear();
    m.lightsRead = false;
    m.homeError.clear();
    return true;
}

std::string address() { return server; }
bool busy() { return reading; }

bool run(bool up)
{
    if (server.empty()) return false;
    bool seen, any = false;
    {
        Lock l;
        const Model& m = model::get();
        seen = m.lightsSeen && millis() - m.lightsSeen < SEEN;
        for (const core::Light& k : m.lights) any |= k.want >= 0;
    }
    if (!up || (!seen && !fresh && !any)) { hangUp(); return false; }
    if (any) { send(1); send(0); return true; }
    const uint32_t ms = millis();
    if (!readAt || ms - readAt >= wait) { refresh(); return true; }
    if (wait == AGAIN && ms - stepAt >= STEP) { stepAt = ms; lookAtNext(); }
    return seen;
}
}  // namespace house
