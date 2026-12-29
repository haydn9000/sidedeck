#include "radar.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_bsp.h>
#include <esp_bt.h>
#include <esp_netif_net_stack.h>
#include <esp_wifi.h>
#include <lwip/etharp.h>
#include <lwip/sockets.h>
#include <SD_MMC.h>
#include <freertos/message_buffer.h>
#include <sys/time.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <strings.h>

#include "house.h"
#include "model.h"
#include "services.h"

bool btInUse() { return true; }  // or Arduino gives the Bluetooth memory away at startup

namespace radar {
namespace {
struct Lock { Lock() { bsp_display_lock(0); } ~Lock() { bsp_display_unlock(); } };
struct Heard { uint8_t id[6]; int8_t rssi; uint8_t size, data[31]; };

State st;
std::atomic<Mode> wanted{Mode::Off};
std::atomic<uint32_t> portTarget{0};
Mode current = Mode::Off;
QueueHandle_t heard;  // from the radio's own tasks, which must never wait for the screen
uint32_t next = 0;

// ---- Wi-Fi networks ----
Safety safetyOf(wifi_auth_mode_t a)
{
    switch (a) {
        case WIFI_AUTH_OPEN: case WIFI_AUTH_OWE: return Safety::Open;
        case WIFI_AUTH_WEP: return Safety::Wep;
        case WIFI_AUTH_WPA_PSK: return Safety::Wpa;
        case WIFI_AUTH_WPA2_PSK: case WIFI_AUTH_WPA_WPA2_PSK: return Safety::Wpa2;
        case WIFI_AUTH_WPA3_PSK: case WIFI_AUTH_WPA2_WPA3_PSK: return Safety::Wpa3;
        default: return Safety::Work;
    }
}

void scanWifi()
{
    const int n = WiFi.scanNetworks(false, true, true, 110);  // passive: waits for networks to announce themselves
    if (n < 0) { Lock l; st.error = "The Wi-Fi scan did not start"; return; }
    std::vector<Ap> list;
    list.reserve(100);  // over 4 KB, so it goes in PSRAM
    core::Channels ch;
    for (int i = 0; i < n && list.size() < 60; ++i) {
        const auto* r = static_cast<wifi_ap_record_t*>(WiFi.getScanInfoByIndex(i));
        if (!r) continue;
        Ap a;
        a.name = core::cleanText(r->ssid, strnlen(reinterpret_cast<const char*>(r->ssid), 32));
        memcpy(a.id, r->bssid, 6);
        a.rssi = r->rssi;
        a.channel = r->primary;
        a.safety = safetyOf(r->authmode);
        a.twin = false;
        ch.add(a.channel, a.rssi);
        list.push_back(a);
    }
    WiFi.scanDelete();
    for (Ap& a : list)  // an open copy of a protected network is how people get lured onto a fake one
        for (const Ap& b : list) a.twin |= !a.name.empty() && a.name == b.name && a.safety == Safety::Open && b.safety != Safety::Open;
    std::sort(list.begin(), list.end(), [](const Ap& a, const Ap& b) { return a.rssi > b.rssi; });
    Lock l;
    st.aps = std::move(list);
    st.channels = ch;
    st.error.clear();
    st.ready = true;
}

// ---- Bluetooth: straight to the radio, because listening needs no Bluetooth stack ----
void onSendable() {}
int onBluetooth(uint8_t* p, uint16_t n)
{
    // Event packet, LE meta event, advertising report, one device: type, address type, address, size, data, strength
    if (n < 15 || p[0] != 0x04 || p[1] != 0x3E || p[3] != 0x02 || p[4] != 1) return 0;
    const uint8_t size = p[13];
    if (size > 31 || n < 15 + size) return 0;
    Heard h;
    for (int i = 0; i < 6; ++i) h.id[i] = p[12 - i];
    h.size = size;
    memcpy(h.data, p + 14, size);
    h.rssi = static_cast<int8_t>(p[14 + size]);
    xQueueSend(heard, &h, 0);
    return 0;
}

bool command(std::initializer_list<uint8_t> bytes)
{
    uint8_t b[16];
    std::copy(bytes.begin(), bytes.end(), b);
    for (int i = 0; i < 50 && !esp_vhci_host_check_send_available(); ++i) delay(2);
    if (!esp_vhci_host_check_send_available()) return false;
    esp_vhci_host_send_packet(b, bytes.size());
    delay(20);
    return true;
}

constexpr size_t BLUETOOTH_NEEDS = 45000;  // measured: starts with 43.6 KB, hangs with 42.5 KB
bool startBluetooth()
{
    static const esp_vhci_host_callback_t calls = {onSendable, onBluetooth};
    esp_bt_controller_config_t c = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    return esp_bt_controller_init(&c) == ESP_OK && esp_bt_controller_enable(ESP_BT_MODE_BLE) == ESP_OK &&
           esp_vhci_host_register_callback(&calls) == ESP_OK && command({1, 0x03, 0x0C, 0}) &&             // reset
           command({1, 0x01, 0x0C, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x3F}) &&                  // report everything
           command({1, 0x0B, 0x20, 7, 0, 0xA0, 0, 0x90, 0, 0, 0}) && command({1, 0x0C, 0x20, 2, 1, 0});    // passive, start
}

void stopBluetooth()
{
    if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED) { command({1, 0x0C, 0x20, 2, 0, 0}); esp_bt_controller_disable(); }
    if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_INITED) esp_bt_controller_deinit();
}

void readBluetooth()
{
    static core::Flood popups(25, 10000);  // that many new devices in ten seconds
    const uint32_t now = millis();
    Heard h;
    Lock l;
    for (int i = 0; i < 40 && xQueueReceive(heard, &h, 0); ++i) {
        const core::Beacon b = core::readBeacon(h.data, h.size);
        auto d = std::find_if(st.devices.begin(), st.devices.end(), [&](const Device& x) { return !memcmp(x.id, h.id, 6); });
        if (d == st.devices.end()) {
            if (b.popup) popups.add(now, 1);
            if (st.devices.size() >= 80) continue;
            Device n{};
            memcpy(n.id, h.id, 6);
            n.maker = n.tracker = "";
            n.rssi = h.rssi;
            n.first = now;
            d = st.devices.insert(st.devices.end(), n);
        }
        if (!b.name.empty()) d->name = b.name;
        if (*b.maker) d->maker = b.maker;
        if (*b.tracker) d->tracker = b.tracker;
        d->rssi += (h.rssi - d->rssi) * .25f;
        d->last = now;
    }
    st.popups = popups.on(now);
    if (now - next < 1000) return;
    next = now;
    st.devices.erase(std::remove_if(st.devices.begin(), st.devices.end(), [=](const Device& d) { return now - d.last > 60000; }), st.devices.end());
    st.ready = true;
}

// ---- Attacks: frames that throw devices off their network ----
void onFrame(void* buf, wifi_promiscuous_pkt_type_t)
{
    const auto* p = static_cast<wifi_promiscuous_pkt_t*>(buf);
    if (!core::isKick(p->payload, p->rx_ctrl.sig_len)) return;
    Heard h{};
    memcpy(h.id, p->payload + 16, 6);  // the network it is about
    xQueueSend(heard, &h, 0);
}

void watch()
{
    static core::Flood flood(10, 3000);
    static uint32_t hop = 0;
    const uint32_t now = millis();
    int n = 0;
    Heard h;
    while (xQueueReceive(heard, &h, 0)) ++n;
    Lock l;
    if (n) {
        memcpy(st.target, h.id, 6);
        flood.add(now, n);
        hop = now + 2000;  // stay and listen
    }
    st.kicks[47] += n;
    st.kicksTotal += n;
    if (const bool was = st.attack; (st.attack = flood.on(now)) && !was) { audio::tone(audio::Tone::Alert); audio::say(core::Line::Attack, .9f); }
    st.ready = true;
    if (static_cast<int32_t>(now - hop) > 0) {
        hop = now + 300;
        st.channel = st.channel % 13 + 1;
        esp_wifi_set_channel(st.channel, WIFI_SECOND_CHAN_NONE);
    }
    if (now - next >= 1000) { next = now; std::copy(st.kicks + 1, st.kicks + 48, st.kicks); st.kicks[47] = 0; }
}

// ---- Capture: Wi-Fi frames written to a .pcap on the SD card, for Wireshark ----
constexpr int SNAP = 400;  // bytes kept of each frame: enough for management frames and the WPA handshake
MessageBufferHandle_t frames = nullptr;
std::atomic<bool> capOn{false};
std::atomic<int> capChan{1}, capCmd{0};  // capCmd: 1 start, 2 stop
std::atomic<uint32_t> dropCount{0};
File capFh;
uint32_t pktCount = 0, byteCount = 0, eapolCount = 0;
constexpr size_t BLK = 8 * 1024;  // frames are gathered into this and written to the card in one big go
uint8_t* capBlk = nullptr;        // must be DMA-capable internal RAM: the SD peripheral's DMA cannot read PSRAM. Taken only while capturing, which never runs beside Bluetooth, and freed on the way out

void put32(uint8_t* o, uint32_t v) { o[0] = v; o[1] = v >> 8; o[2] = v >> 16; o[3] = v >> 24; }

void onSniff(void* buf, wifi_promiscuous_pkt_type_t)  // runs in the Wi-Fi task: copy and leave
{
    if (!capOn.load() || !frames) return;
    const auto* p = static_cast<wifi_promiscuous_pkt_t*>(buf);
    const uint16_t orig = p->rx_ctrl.sig_len;
    if (!orig) return;
    const uint16_t cap = orig < SNAP ? orig : SNAP;
    uint8_t rec[2 + SNAP];
    rec[0] = orig & 0xFF;
    rec[1] = orig >> 8;
    memcpy(rec + 2, p->payload, cap);
    if (!xMessageBufferSend(frames, rec, 2 + cap, 0)) dropCount.fetch_add(1);  // the card could not keep up
}

bool openCapFile()
{
    if (!model::get().sd) { Lock l; st.error = "Put in an SD card to capture to"; return false; }
    if (!capBlk) capBlk = static_cast<uint8_t*>(heap_caps_malloc(BLK, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));  // DMA-capable, only while recording
    if (!capBlk) { Lock l; st.error = "Not enough memory to capture"; return false; }
    SD_MMC.mkdir("/capture");
    char path[48];
    const time_t now = time(nullptr);
    if (now > 1700000000) { tm t; localtime_r(&now, &t); snprintf(path, sizeof path, "/capture/%02d%02d%02d-%02d%02d%02d.pcap", t.tm_year % 100, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec); }
    else snprintf(path, sizeof path, "/capture/cap-%lu.pcap", static_cast<unsigned long>(millis()));
    capFh = SD_MMC.open(path, FILE_WRITE);
    if (!capFh) { Lock l; st.error = "The SD card could not be written"; return false; }
    uint8_t gh[24] = {};
    put32(gh, 0xA1B2C3D4);  // pcap magic, little-endian
    gh[4] = 2;              // version 2.4
    gh[6] = 4;
    put32(gh + 16, SNAP);
    put32(gh + 20, 105);    // LINKTYPE_IEEE802_11
    capFh.write(gh, 24);
    pktCount = byteCount = eapolCount = 0;
    dropCount = 0;
    Lock l;
    st.capFile = path;
    st.error.clear();
    return true;
}

void drainSniff()
{
    static uint32_t lastFlush = 0;
    if (!capBlk || !capFh) return;
    uint8_t rec[2 + SNAP];
    size_t used = 0;
    for (int i = 0; i < 1024; ++i) {  // bounded so the net task still breathes
        if (capCmd.load() == 2) break;  // Stop pressed: write what we have and let the loop stop us, rather than drain a slow card's backlog
        const size_t n = xMessageBufferReceive(frames, rec, sizeof rec, 0);
        if (n < 2) break;
        const uint16_t orig = rec[0] | rec[1] << 8;
        const uint32_t incl = n - 2;
        if (used + 16 + incl > BLK) { capFh.write(capBlk, used); used = 0; }
        timeval tv;
        gettimeofday(&tv, nullptr);
        put32(capBlk + used, tv.tv_sec);
        put32(capBlk + used + 4, tv.tv_usec);
        put32(capBlk + used + 8, incl);
        put32(capBlk + used + 12, orig);
        memcpy(capBlk + used + 16, rec + 2, incl);
        used += 16 + incl;
        byteCount += 16 + incl;
        ++pktCount;
        if (core::isEapol(rec + 2, incl)) ++eapolCount;  // a WPA handshake frame went by
    }
    if (used) capFh.write(capBlk, used);  // one big write amortizes the card's overhead
    const uint32_t now = millis();
    if (now - lastFlush >= 5000) { capFh.flush(); lastFlush = now; }  // syncing the FAT stalls the card: do it rarely, and always on Stop
    Lock l;
    st.packets = pktCount;
    st.capBytes = byteCount;
    st.dropped = dropCount.load();
    st.eapol = eapolCount;
}

void scanSaved();  // defined below

void stopCapture()
{
    capOn = false;
    // What still waits in the buffer is dropped, so that Stop is quick. The file ends on a whole frame.
    if (capFh) { capFh.flush(); capFh.close(); }
    if (capBlk) { heap_caps_free(capBlk); capBlk = nullptr; }  // give the fast memory back for browsing and scanning
    { Lock l; st.capturing = false; }
    scanSaved();  // a new file is there now: list it again, right away
}

std::atomic<bool> dropReq{false};
std::string dropName;  // the file the screen asked to delete; written under the display lock, read in the net task

void scanSaved()  // read /capture into st.saved. In the net task, only while not recording
{
    std::vector<State::Capped> list;
    File dir = SD_MMC.open("/capture");
    if (dir && dir.isDirectory()) {
        for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
            if (f.isDirectory()) continue;
            std::string name = f.name();
            const size_t slash = name.find_last_of('/');  // some cores give the whole path
            if (slash != std::string::npos) name = name.substr(slash + 1);
            if (name.size() > 5 && name.compare(name.size() - 5, 5, ".pcap") == 0)
                list.push_back({name, static_cast<uint32_t>((f.size() + 1023) / 1024)});
        }
    }
    std::sort(list.begin(), list.end(), [](const State::Capped& a, const State::Capped& b) { return a.name > b.name; });  // the names are timestamps, so newest first
    Lock l;
    st.saved = std::move(list);
    st.savedReady = true;
}

void removeSaved()  // the screen already took it off the list; just delete the file
{
    std::string name;
    { Lock l; name = dropName; dropName.clear(); }
    dropReq = false;
    if (!name.empty()) SD_MMC.remove(("/capture/" + name).c_str());
}

// ---- Devices on the network you joined ----
struct Batch { netif* via; uint32_t ip[8]; int count; Host found[8]; int hits; };

esp_err_t ask(void* p)  // both of these run inside the network stack
{
    auto* b = static_cast<Batch*>(p);
    for (int i = 0; i < b->count; ++i) { const ip4_addr_t a{b->ip[i]}; etharp_request(b->via, &a); }
    return ESP_OK;
}
esp_err_t collect(void* p)
{
    auto* b = static_cast<Batch*>(p);
    for (int i = 0; i < b->count; ++i) {
        const ip4_addr_t a{b->ip[i]};
        eth_addr* mac;
        const ip4_addr_t* ip;
        if (etharp_find_addr(b->via, &a, &mac, &ip) < 0) continue;
        b->found[b->hits].ip = b->ip[i];
        memcpy(b->found[b->hits++].mac, mac->addr, 6);
    }
    return ESP_OK;
}

int at = 0;  // next address, 1 to 254; after that the names; DONE = done
constexpr int NAMES = 255, DONE = 1000;

// Asks each device for its name, and the router for the names it handed out. All of it stays inside this network.
void askNames()
{
    constexpr int GROUP = 4;
    std::vector<Host> all;
    { Lock l; all = st.hosts; }
    const uint32_t router = WiFi.gatewayIP();
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) { at = DONE; return; }
    fcntl(s, F_SETFL, O_NONBLOCK);
    uint8_t out[core::ASK];
    auto send = [&](uint32_t ip, int port, size_t n) {
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_addr.s_addr = ip;
        to.sin_port = htons(port);
        sendto(s, out, n, 0, reinterpret_cast<sockaddr*>(&to), sizeof to);
    };
    const int first = (at - NAMES) * GROUP, count = all.size();
    const bool last = first >= count;  // everyone was asked: now one call to all at once
    if (last) for (int i = 0; i < 2; ++i) { send(inet_addr("224.0.0.251"), 5353, core::askServices(out)); delay(150); }
    else {
        Batch b{};
        b.via = static_cast<netif*>(esp_netif_get_netif_impl(WiFi.STA.netif()));
        if (!b.via) { close(s); at = DONE; return; }
        const int end = std::min(count, first + GROUP);
        for (int i = first; i < end; ++i) b.ip[b.count++] = all[i].ip;  // their hardware addresses may be forgotten again
        esp_netif_tcpip_exec(ask, &b);
        delay(60);
        for (int i = first; i < end; ++i) {
            const uint32_t ip = all[i].ip;
            send(router, 53, core::askName(out, ip, 0x5A00 | i));
            send(ip, 5353, core::askName(out, ip, 0x5A00 | i));
            send(ip, 137, core::askNetbios(out, 0x5A00 | i));
        }
    }
    std::vector<uint8_t> in(4096);  // from this size on it lies in PSRAM
    for (const uint32_t t = millis(); millis() - t < (last ? 1500 : 220);) {
        sockaddr_in from{};
        socklen_t k = sizeof from;
        const int n = recvfrom(s, in.data(), in.size(), 0, reinterpret_cast<sockaddr*>(&from), &k);
        if (n <= 0) { delay(10); continue; }
        const int port = ntohs(from.sin_port);
        const uint32_t who = from.sin_addr.s_addr;
        const size_t i = n > 1 && in[0] == 0x5A ? in[1] : all.size();
        if (port == 53) { if (who == router && i < all.size()) core::readDns(in.data(), n, all[i].called); continue; }
        for (Host& h : all) {
            if (h.ip != who) continue;  // each one speaks for itself only
            if (port == 5353) core::readDns(in.data(), n, h.called);
            if (port == 137) core::readNetbios(in.data(), n, h.called);
        }
    }
    close(s);
    at = last ? DONE : at + 1;
    Lock l;
    if (st.mode != Mode::Lan || st.hosts.size() != all.size()) return;
    st.hosts = std::move(all);
    st.done = last ? 100 : 80 + 19 * std::min(count, first + GROUP) / std::max(1, count);
}

void searchLan()
{
    if (at == DONE) return;
    if (at > 254) { askNames(); return; }
    Batch b{};
    b.via = static_cast<netif*>(esp_netif_get_netif_impl(WiFi.STA.netif()));
    if (!b.via) return;
    const uint32_t me = WiFi.localIP(), net = me & 0x00FFFFFF;  // the 254 addresses around ours
    for (; at <= 254 && b.count < 8; ++at) if (const uint32_t ip = net | static_cast<uint32_t>(at) << 24; ip != me) b.ip[b.count++] = ip;
    for (int i = 0; i < 2; ++i) { esp_netif_tcpip_exec(ask, &b); delay(110); }
    esp_netif_tcpip_exec(collect, &b);
    for (int i = 0; i < b.hits; ++i) b.found[i].router = b.found[i].ip == static_cast<uint32_t>(WiFi.gatewayIP());
    Lock l;
    st.hosts.insert(st.hosts.end(), b.found, b.found + b.hits);
    st.done = at * 80 / 255;
    st.ready = true;
}

constexpr Port PORTS[] = {
    {21, "FTP files", "sends passwords in the clear"}, {22, "SSH login", ""}, {23, "Telnet login", "sends passwords in the clear"},
    {25, "Email (SMTP)", ""}, {53, "DNS", ""}, {80, "Web page", ""}, {110, "Email (POP3)", "sends passwords in the clear"},
    {111, "Remote calls (RPC)", "should not face the internet"}, {135, "Windows RPC", "should not face the internet"},
    {139, "Windows sharing", "should never face the internet"}, {143, "Email (IMAP)", ""},
    {443, "Secure web page", ""}, {445, "File sharing", "should never face the internet"}, {515, "Printer", ""},
    {554, "Camera stream", "check that it has a password"}, {587, "Email (SMTP)", ""}, {631, "Printer (IPP)", ""},
    {993, "Secure email (IMAP)", ""}, {995, "Secure email (POP3)", ""}, {1883, "Smart home (MQTT)", "often has no password"},
    {3389, "Remote desktop", "a favourite target"}, {5900, "Screen sharing", "a favourite target"}, {7547, "Router management", "a favourite target"},
    {8080, "Web page", ""}, {8443, "Secure web page", ""}, {9100, "Printer (raw)", "often has no password"}};

// What an open service says back is attacker-controlled, so keep only printable bytes and cap the length
std::string tidyBanner(const char* buf, int n, int port)
{
    const char* line = buf;
    int len = 0;
    while (len < n && buf[len] != '\r' && buf[len] != '\n') ++len;  // the greeting's first line
    if ((port == 80 || port == 8080) && n > 5 && !strncmp(buf, "HTTP/", 5))  // for a web server the Server: header is the useful part
        for (int i = 0; i + 7 < n; ++i)
            if (!strncasecmp(buf + i, "Server:", 7)) {
                i += 7;
                while (i < n && buf[i] == ' ') ++i;
                line = buf + i;
                for (len = 0; i + len < n && buf[i + len] != '\r' && buf[i + len] != '\n'; ++len) {}
                break;
            }
    std::string s;
    for (int i = 0; i < len && s.size() < 48; ++i)
        if (const unsigned char c = line[i]; c >= 0x20 && c < 0x7F) s += static_cast<char>(c);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

std::string grabBanner(int fd, int port)
{
    if (port == 80 || port == 8080) {  // a web server says nothing until asked
        static const char req[] = "HEAD / HTTP/1.0\r\nUser-Agent: Sidedeck\r\n\r\n";
        send(fd, req, sizeof req - 1, 0);
    }
    fd_set r;
    FD_ZERO(&r);
    FD_SET(fd, &r);
    timeval tv{0, 400000};
    if (select(fd + 1, &r, nullptr, nullptr, &tv) <= 0) return "";
    char buf[256];
    const int n = recv(fd, buf, sizeof buf, 0);
    return n > 0 ? tidyBanner(buf, n, port) : "";
}

void lookAtPorts(uint32_t ip)
{
    std::vector<Open> open;
    constexpr int COUNT = std::size(PORTS), STEP = 4;
    for (int from = 0; from < COUNT; from += STEP) {
        int s[STEP];
        for (int i = 0; i < STEP && from + i < COUNT; ++i) {
            s[i] = socket(AF_INET, SOCK_STREAM, 0);
            if (s[i] < 0) continue;
            fcntl(s[i], F_SETFL, O_NONBLOCK);
            sockaddr_in to{};
            to.sin_family = AF_INET;
            to.sin_addr.s_addr = ip;
            to.sin_port = htons(PORTS[from + i].number);
            connect(s[i], reinterpret_cast<sockaddr*>(&to), sizeof to);
        }
        delay(500);
        for (int i = 0; i < STEP && from + i < COUNT; ++i) {
            if (s[i] < 0) continue;
            fd_set w;
            FD_ZERO(&w);
            FD_SET(s[i], &w);
            timeval none{};
            int err = 1;
            socklen_t n = sizeof err;
            if (select(s[i] + 1, nullptr, &w, nullptr, &none) > 0 && !getsockopt(s[i], SOL_SOCKET, SO_ERROR, &err, &n) && !err) {
                const Port& p = PORTS[from + i];
                open.push_back({p.number, p.name, p.risk, grabBanner(s[i], p.number)});
            }
            close(s[i]);
        }
    }
    Lock l;
    if (st.portsOf == ip) { st.ports = std::move(open); st.portsReady = true; }
}

// ---- Switching ----
bool failed = false;  // it could not start listening: the page tells why
void leave()
{
    if (current == Mode::Attacks) esp_wifi_set_promiscuous(false);
    if (current == Mode::Sniff) { stopCapture(); esp_wifi_set_promiscuous(false); if (capBlk) { heap_caps_free(capBlk); capBlk = nullptr; } }
    if (current == Mode::Bluetooth) { stopBluetooth(); WiFi.mode(WIFI_STA); }
    current = Mode::Off;
}

void enter(Mode m, bool online)
{
    if (!heard) heard = xQueueCreateWithCaps(64, sizeof(Heard), MALLOC_CAP_INTERNAL);
    xQueueReset(heard);
    current = m;
    next = millis();
    std::string error;
    if (m == Mode::Wifi && !online) WiFi.disconnect();  // a join in progress blocks scanning
    if (m == Mode::Lan) at = 1;
    if (m == Mode::Bluetooth) {
        house::run(false);  // its open connection holds 3 KB
        WiFi.mode(WIFI_OFF);  // there isn't enough fast memory for both
        // The controller does not check whether it gets its memory: with too little it hangs, and the device restarts
        const size_t room = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (room < BLUETOOTH_NEEDS) error = "Not enough free memory. Restart me and try again";
        else if (!startBluetooth()) error = "Bluetooth did not start";
    }
    if (m == Mode::Attacks) {
        WiFi.disconnect();
        const wifi_promiscuous_filter_t f = {WIFI_PROMIS_FILTER_MASK_MGMT};
        esp_wifi_set_promiscuous_filter(&f);
        esp_wifi_set_promiscuous_rx_cb(onFrame);
        if (esp_wifi_set_promiscuous(true) != ESP_OK) error = "Listening did not start";
    }
    if (m == Mode::Sniff) {
        uint8_t primary = 0;
        wifi_second_chan_t sec;
        if (esp_wifi_get_channel(&primary, &sec) == ESP_OK && primary >= 1 && primary <= 13) capChan = primary;  // start on your network's channel
        WiFi.disconnect();
        if (!frames) frames = xMessageBufferCreateWithCaps(256 * 1024, MALLOC_CAP_SPIRAM);  // big buffer stays out of fast memory, absorbs bursts while the card is flushing
        if (!frames) error = "Not enough memory to capture";  // capBlk is taken only while recording, so browsing files has the fast memory back
        else {
            xMessageBufferReset(frames);
            capOn = false;
            capCmd = 0;
            const wifi_promiscuous_filter_t f = {WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA};
            esp_wifi_set_promiscuous_filter(&f);
            esp_wifi_set_promiscuous_rx_cb(onSniff);
            if (esp_wifi_set_promiscuous(true) != ESP_OK) error = "Listening did not start";
            else esp_wifi_set_channel(capChan.load(), WIFI_SECOND_CHAN_NONE);
        }
        scanSaved();  // list what's already on the card now, before any recording can start
    }
    failed = !error.empty();
    Lock l;
    st.error = error;
}
}  // namespace

State& state() { return st; }

void want(Mode m)
{
    if (m == st.mode) return;
    st.mode = m;
    st.ready = st.attack = st.popups = st.portsReady = false;
    st.error.clear();
    st.devices.clear();
    st.devices.reserve(100);  // over 4 KB, so it goes in PSRAM: Bluetooth needs the internal memory
    st.hosts.clear();
    st.ports.clear();
    st.portsOf = 0;
    st.capturing = false;
    st.packets = st.capBytes = st.dropped = st.eapol = 0;
    st.capFile.clear();
    st.saved.clear();
    st.savedReady = false;
    dropReq = false;
    dropName.clear();
    st.capChannel = 1;
    capChan = 1;
    capCmd = 0;
    st.done = st.kicksTotal = 0;
    std::fill_n(st.kicks, 48, 0);
    portTarget = 0;
    wanted = m;
    if (m == Mode::Off) return;
    net::stopSetup();
    if ((m == Mode::Bluetooth || m == Mode::Attacks) && model::get().playing && !model::get().fromSd) audio::stop();  // it needs the radio
}

void checkPorts(uint32_t ip)
{
    st.portsOf = ip;
    st.portsReady = false;
    st.ports.clear();
    portTarget = ip;
}

void sniffChannel(int ch) { capChan = std::clamp(ch, 1, 13); }
void sniffCapture(bool on) { capCmd = on ? 1 : 2; }
void dropCapture(const char* name) { dropName = name; dropReq = true; }  // the caller holds the display lock, so writing dropName is safe

bool run(bool online)
{
    const Mode m = wanted;
    if (m != current) { leave(); if (m != Mode::Off) enter(m, online); }
    switch (current) {
        case Mode::Wifi: scanWifi(); delay(300); break;
        case Mode::Bluetooth: if (!failed) readBluetooth(); delay(30); break;
        case Mode::Attacks: if (!failed) watch(); delay(30); break;
        case Mode::Lan:
            if (!online) { Lock l; st.error = "Join your Wi-Fi first"; }
            else if (const uint32_t ip = portTarget.exchange(0)) lookAtPorts(ip);
            else searchLan();
            delay(30);
            break;
        case Mode::Sniff:
            if (!failed) {
                if (capChan.load() != st.capChannel) { esp_wifi_set_channel(capChan.load(), WIFI_SECOND_CHAN_NONE); Lock l; st.capChannel = capChan.load(); }
                if (const int c = capCmd.exchange(0)) {
                    if (c == 1 && !capOn.load()) { if (openCapFile()) { xMessageBufferReset(frames); capOn = true; Lock l; st.capturing = true; } }
                    else if (c == 2) stopCapture();
                }
                if (capOn.load()) drainSniff();
                else if (dropReq.load()) removeSaved();  // the card is free while stopped
                else if (!st.savedReady) scanSaved();
            }
            delay(20);
            break;
        case Mode::Off: break;
    }
    return current != Mode::Off;
}
}  // namespace radar
