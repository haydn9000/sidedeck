#pragma once
#include <cstdint>

// Is the battery charging? The board has no wire that says so. A computer on the USB port is certain;
// a plain charger only shows in the battery voltage, which jumps when it is plugged in and then keeps climbing.
// Tuned for about 3000 mAh, which gains or loses roughly a thousandth of a volt a minute.
namespace core {
class Charge {
public:
    // Every few seconds: the cell's voltage and whether a computer is on the USB port. Returns true when
    // something was plugged in or pulled out just now.
    bool update(float volts, bool computer, uint32_t ms)
    {
        const bool was = on_;
        if (slow_ == 0) slow_ = start_ = volts;
        const float step = volts - slow_;
        slow_ += step * .1f;
        if (computer) { on_ = computer_ = true; restart(ms); return !was; }
        if (computer_) { on_ = computer_ = false; restart(ms); return was; }
        jumps_ = step > JUMP ? (jumps_ > 0 ? jumps_ + 1 : 1) : step < -JUMP ? (jumps_ < 0 ? jumps_ - 1 : -1) : 0;
        if (jumps_ == 2 || jumps_ == -2) {  // twice, so one bad reading is not enough
            on_ = jumps_ > 0;
            slow_ = volts;
            restart(ms);
            return on_ != was;
        }
        if (ms - at_ >= WINDOW) {
            const float change = slow_ - start_;
            climbs_ = change >= .0035f ? climbs_ + 1 : 0;
            if (climbs_ >= 2) on_ = true;
            if (change <= -.0025f) on_ = false;
            start_ = slow_;
            at_ = ms;
        }
        return false;
    }
    bool on() const { return on_; }

private:
    static constexpr float JUMP = .045f;
    static constexpr uint32_t WINDOW = 300000;
    void restart(uint32_t ms) { jumps_ = climbs_ = 0; start_ = slow_; at_ = ms; }
    float slow_ = 0, start_ = 0;
    int jumps_ = 0, climbs_ = 0;
    uint32_t at_ = 0;
    bool on_ = false, computer_ = false;
};
}  // namespace core
