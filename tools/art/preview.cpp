// Draws the home screen or a sheet of the poses on a PC, to judge them without the board.
// g++ -O2 -std=gnu++17 -I lib/city/src tools/art/preview.cpp lib/city/src/*.cpp -o preview
// preview OUT.ppm PICTURE.ppm(480x434) WAY PAN SECONDS WEATHER   or   preview OUT.ppm poses [courier]   or   preview OUT.ppm coin|dice|cards
#include <city.h>
#include <buddy.h>
#include <cards.h>
#include <coin.h>
#include <die.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace city;
static std::vector<uint8_t> file(const char* name)
{
    std::vector<uint8_t> v;
    if (FILE* f = fopen(name, "rb")) { uint8_t b[4096]; for (size_t n; (n = fread(b, 1, sizeof b, f));) v.insert(v.end(), b, b + n); fclose(f); }
    if (v.empty()) { fprintf(stderr, "cannot read %s\n", name); exit(1); }
    return v;
}

int main(int argc, char** argv)
{
    if (argc < 3) return 1;
    std::vector<uint16_t> panel(480 * 320);
    const auto cast = file("art/sprites.bin");
    if (argc == 4) Buddy::kind = Buddy::Kind::Courier;
    if (!strcmp(argv[2], "coin")) {
        std::fill(panel.begin(), panel.end(), __builtin_bswap16(0x1085));
        std::vector<int8_t> memory(Coin::BYTES);
        Coin coin(memory.data());
        coin.engrave(Coin::SIZE * 2);
        coin.draw(panel.data(), 0, 85, 85, 76, true, .3f, 0, 0, .6f);
        coin.draw(panel.data(), 0, 245, 85, 76, false, .3f, 0, .4f, .6f);
        for (int i = 0; i < 7; ++i) coin.draw(panel.data(), 0, i < 1 ? 400 : 44 + (i - 1) * 78, i < 1 ? 85 : 235, i < 1 ? 60 : 38, i % 2, .5f + i * .42f, .3f, 0, .5f);
    } else if (!strcmp(argv[2], "dice")) {
        std::fill(panel.begin(), panel.end(), __builtin_bswap16(0x1085));
        std::vector<uint8_t> memory(Die::BYTES);
        Die die(memory.data());
        die.engrave(Die::SIZE * 6);
        for (int i = 0; i < 6; ++i) { Throw t; t.start(i + 1, i * 9, 0); while (t.moving()) t.step(.02f); die.draw(panel.data(), 0, 75 + i % 3 * 120, 65 + i / 3 * 110, 40, t.pose(), i % 2 ? 0xFF2E88 : 0x00E5FF, 0); }
        for (int i = 0; i < 7; ++i) { Throw t; t.start(5, 77, 0); for (int k = 0; k < i * 4; ++k) t.step(.02f); die.draw(panel.data(), 0, 40 + i * 66, 275, 22, t.pose(), 0x00E5FF, 0); }
    } else if (!strcmp(argv[2], "cards")) {
        std::fill(panel.begin(), panel.end(), __builtin_bswap16(0x1085));
        std::vector<uint16_t> card(CARD_W * CARD_H);
        static constexpr int RANK[] = {0, 6, 10, 11, 12, 1, -1};
        for (int i = 0; i < 28; ++i) {
            paintCard(card.data(), i / 7, RANK[i % 7]);
            for (int y = 0; y < CARD_H; ++y) std::copy_n(&card[y * CARD_W], CARD_W, &panel[(8 + i / 7 * 62 + y) * 480 + 8 + i % 7 * 67]);
        }
    } else if (!strcmp(argv[2], "poses")) {
        for (int i = 0; i < 480 * 320; ++i) panel[i] = __builtin_bswap16(i / 480 % 80 == 78 ? 0x4A69 : 0x18E6);
        using A = Buddy::Act;
        for (int row = 0; row < 4; ++row) {
            Buddy c;
            for (int k = 0; k < 8; ++k) {
                float h = 0;
                for (int i = 0; i < (k ? 3 : 60); ++i) {
                    const float dt = 1 / 60.f, f = (k * 3 + i) / 22.f, vy = -430 + 860 * f;
                    if (row == 0) c.step(dt, A::Run, 1, 0, 4);
                    if (row == 1) { if (k < 1) c.step(dt, A::Run, 1, 0, 4); else if (f < 1) { c.step(dt, A::Air, 1, vy); h = 4 * f * (1 - f) * 34; } else c.step(dt, A::Run, 1, 0, 4); }
                    if (row == 2) c.step(dt, A::Walk, k ? 1 : -1, 0, .8f);  // turns around
                    if (row == 3) c.step(dt * 4, k < 1 ? A::Idle : k < 2 ? A::Cheer : k < 4 ? A::Dance : k < 5 ? A::Sad : k < 7 ? A::Sleep : A::Alert);
                }
                c.draw(panel.data(), 0, 32 + k * 59, 77 + row * 80 - h, 46, cast.data());
            }
        }
    } else {
        const auto ppm = file(argv[2]), packed = file("art/depth.bin");
        const int way = atoi(argv[3]), left = way ? 80 : 0;
        std::vector<uint16_t> pic(W * H), turned(W * H);
        const uint8_t* q = ppm.data() + ppm.size() - W * H * 3;
        for (auto& c : pic) { c = (q[0] & 0xF8) << 8 | (q[1] & 0xFC) << 3 | q[2] >> 3; q += 3; }
        turnPicture(turned.data(), pic.data());
        std::vector<uint8_t> depth(W * STREET);
        unpackDepth(depth.data(), packed.data(), way);
        const float pan = atof(argv[4]);
        std::vector<uint16_t> city(480 * W);
        compose(city.data(), way, pan, way ? turned.data() : pic.data(), depth.data(), 0, way ? W : 320);
        std::copy_n(city.begin() + lineOf(way, left) * 480, panel.size(), panel.begin());
        Look k;
        k.t = atof(argv[5]); k.weather = static_cast<Weather>(atoi(argv[6])); k.clock = true; k.minutes = 1290; k.top = "HELLO!"; k.bottom = "tap robot";
        for (int i = 60; i >= 0; --i) { Look j = k; j.t -= i / 30.f; if (i) { auto copy = panel; draw(copy.data(), way, left, pan, cast.data(), j); } else draw(panel.data(), way, left, pan, cast.data(), k); }
    }
    FILE* f = fopen(argv[1], "wb");
    if (!f) return 1;
    fprintf(f, "P6 480 320 255\n");
    for (uint16_t v : panel) { v = __builtin_bswap16(v); const uint8_t c[] = {uint8_t((v >> 11) * 255 / 31), uint8_t((v >> 5 & 63) * 255 / 63), uint8_t((v & 31) * 255 / 31)}; fwrite(c, 3, 1, f); }
    fclose(f);
}
