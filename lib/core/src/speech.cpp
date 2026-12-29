#include "speech.h"

namespace core {
void Speech::start(Line l)
{
    left_ = 0;
    const int count = file_ ? file_[0] | file_[1] << 8 : 0, n = static_cast<int>(l);
    if (n < 0 || n >= count) return;
    at_ = file_ + 2 + count * 4;
    for (int i = 0; i < n; ++i) at_ += (u32(file_ + 2 + i * 4) + 1) / 2;
    left_ = u32(file_ + 2 + n * 4);
    wave_ = {};
    high_ = false;
    last_ = 0;
}

float Speech::next()
{
    if (!left_) return 0;
    --left_;
    const int c = high_ ? *at_++ >> 4 : *at_ & 15;
    high_ = !high_;
    return wave_.next(c) / 32768.f;
}

void Speech::mix(float* out, int frames, float gain)
{
    for (int i = 0; i + 1 < frames && playing(); i += 2) {
        const float v = next(), half = (last_ + v) / 2;
        out[i * 2] += half * gain; out[i * 2 + 1] += half * gain;
        out[i * 2 + 2] += v * gain; out[i * 2 + 3] += v * gain;
        last_ = v;
    }
}
}  // namespace core
