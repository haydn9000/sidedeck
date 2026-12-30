#include <subnet.h>

#include <string>

#include "gfx.h"
#include "model.h"
#include "tools_kit.h"
#include "widgets.h"

using namespace gfx;

// For people who look after networks and servers
namespace tools {
namespace {
constexpr uint32_t GREEN = 0x39FF88;

// ---- Subnets ----
core::Subnet net{0xC0A8010A, 24};
bool badAddress = false;
}  // namespace

void openSubnet() { badAddress = false; }

void drawSubnet()
{
    const Model& m = model::get();
    const bool up = tall();
    const int w = width();
    char a[16], b[40];
    core::addressText(a, net.ip);
    snprintf(b, sizeof b, "%s/%d", a, net.prefix);
    // The address
    const int aw = up ? w - 24 : w - 150;
    cutBox(12, 38, aw, 44, 0x03050C, 190);
    frame(12, 38, aw, 44, badAddress ? RED : CYAN);
    const int size = badAddress ? 20 : textWidth(b, 28) > aw - 24 ? 24 : 28;
    text(badAddress ? "Like 192.168.1.10/24" : b, 24, 58 - size / 2, size, badAddress ? RED : TEXT, Align::Left, aw - 24);
    ui::hit(12, 38, aw, 44, [typed = std::string(b)] {
        badAddress = false;
        ui::type("ADDRESS", CYAN, typed, 18, [](const std::string& s) { badAddress = !core::readSubnet(s.c_str(), net); }, nullptr, true);
    });
    const int by = up ? 88 : 38;
    ui::button(up ? 12 : w - 132, by, up ? w - 24 : 120, up ? 40 : 44, "My Wi-Fi", GREEN, [&m] { badAddress = !core::readSubnet((m.ip + '/' + std::to_string(m.prefix)).c_str(), net); }, m.wifi && !m.ip.empty());
    // Its 32 bits: the network's in one color, those of the devices in the other. A tap puts the border there
    const int y = up ? 138 : 92, each = up ? 9 : 14, x0 = (w - 32 * each - 3 * 2) / 2;
    for (int i = 0; i < 32; ++i) {
        const int x = x0 + i * each + i / 8 * 2;
        const uint32_t c = i < net.prefix ? CYAN : MAGENTA;
        box(x, y, each - 2, 26, mix(DARK, c, net.ip >> (31 - i) & 1 ? 1 : .25f));
        ui::hit(x, y - 4, each, 36, [i] { net.prefix = i + 1; });
    }
    const int ky = y + 36;
    snprintf(b, sizeof b, "/%d", net.prefix);
    ui::button(12, ky, 80, 44, LV_SYMBOL_MINUS, TEXT, [] { if (net.prefix > 0) --net.prefix; }, net.prefix > 0);
    ui::repeats();
    title(b, w / 2, ky + 11, 22, YELLOW, Align::Center);
    ui::button(w - 92, ky, 80, 44, LV_SYMBOL_PLUS, TEXT, [] { if (net.prefix < 32) ++net.prefix; }, net.prefix < 32);
    ui::repeats();
    // What follows from it
    int row = 0;
    const int ry = ky + 56, cw = up ? w - 28 : (w - 48) / 2, step = up ? 30 : 32;
    auto line = [&](const char* name, const char* value, uint32_t c) {
        const int x = up ? 14 : 14 + row % 2 * (cw + 20), at = ry + (up ? row : row / 2) * step;
        text(name, x, at + 2, 18, DIM);
        text(value, x + cw, at, 20, c, Align::Right);
        ++row;
    };
    auto address = [&](const char* name, uint32_t v, uint32_t c) { core::addressText(a, v); line(name, a, c); };
    address("Network", net.network(), CYAN);
    address("Mask", net.mask(), TEXT);
    address("First", net.from(), GREEN);
    address("Wildcard", ~net.mask(), TEXT);
    address("Last", net.to(), GREEN);
    if (net.broadcasts()) address("Broadcast", net.last(), MAGENTA);
    else line("Broadcast", "none", DIM);
    snprintf(b, sizeof b, "%lu", static_cast<unsigned long>(net.hosts()));
    line("Devices", b, YELLOW);
}
}  // namespace tools
