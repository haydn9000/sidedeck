#pragma once
#include "rng.h"

// Sky Raid: your ship fires by itself, you steer. Units are pixels on a field of 320 by 446.
namespace core {
class Raid {
public:
    static constexpr int W = 320, H = 446, FOES = 16, SHOTS = 28, BOLTS = 20;
    enum Kind { Scout, Weaver, Gunner, Tank };
    struct Foe { int kind = -1, life = 0; float x = 0, y = 0, x0 = 0, t = 0, hurt = 0; };
    struct Shot { bool on = false; float x = 0, y = 0, dx = 0, dy = 0; };
    struct Events { int blown = 0; bool hit = false, fired = false, gift = false, wave = false; float x = 0, y = 0; };  // x, y: of the last one blown up

    explicit Raid(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed);
    void aim(float x, float y);
    Events step(float dt);
    bool over() const { return lives_ <= 0; }
    int score() const { return score_; }
    int lives() const { return lives_; }
    int wave() const { return wave_; }
    int power() const { return power_; }  // 1..3 guns
    bool safe() const { return safe_ > 0; }  // just hit
    float x() const { return x_; }
    float y() const { return y_; }
    static int size(int kind) { return kind == Tank ? 24 : kind == Gunner ? 17 : 14; }
    const Foe& foe(int i) const { return foes_[i]; }
    const Shot& shot(int i) const { return shots_[i]; }
    const Shot& bolt(int i) const { return bolts_[i]; }
    const Shot& gift() const { return gift_; }

private:
    void send();
    static bool shoot(Shot* list, int n, float x, float y, float dx, float dy);
    Rng rng_;
    Foe foes_[FOES];
    Shot shots_[SHOTS], bolts_[BOLTS], gift_;
    float x_ = 0, y_ = 0, wx_ = 0, wy_ = 0, reload_ = 0, safe_ = 0, wait_ = 0;
    int score_ = 0, lives_ = 3, wave_ = 0, power_ = 1, left_ = 0, kind_ = 0, lane_ = 0, blown_ = 0;
};
}  // namespace core
