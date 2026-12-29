#pragma once
#include "rng.h"

// Code Breaker: find four hidden signs out of six. Each guess tells how many are right, and how many are elsewhere.
namespace core {
class Code {
public:
    static constexpr int LENGTH = 4, SIGNS = 6, TRIES = 8;
    struct Guess { int sign[LENGTH], right, elsewhere; };

    explicit Code(uint32_t seed = 1) { reset(seed); }
    void reset(uint32_t seed)
    {
        Rng rng(seed);
        for (int& s : secret_) s = rng.below(SIGNS);
        count_ = 0;
        won_ = false;
    }
    static Guess compare(const int (&secret)[LENGTH], const int (&sign)[LENGTH])
    {
        Guess g{{sign[0], sign[1], sign[2], sign[3]}, 0, 0};
        int here[SIGNS] = {}, there[SIGNS] = {};
        for (int i = 0; i < LENGTH; ++i) {
            if (secret[i] == sign[i]) ++g.right;
            else { ++here[secret[i]]; ++there[sign[i]]; }
        }
        for (int i = 0; i < SIGNS; ++i) g.elsewhere += here[i] < there[i] ? here[i] : there[i];
        return g;
    }
    bool guess(const int (&sign)[LENGTH])  // false if it isn't complete, or the game is over
    {
        if (over()) return false;
        for (const int s : sign) if (s < 0 || s >= SIGNS) return false;
        guess_[count_] = compare(secret_, sign);
        won_ = guess_[count_++].right == LENGTH;
        return true;
    }
    bool won() const { return won_; }
    bool over() const { return won_ || count_ == TRIES; }
    int count() const { return count_; }
    const Guess& at(int i) const { return guess_[i]; }
    int secret(int i) const { return secret_[i]; }

private:
    int secret_[LENGTH] = {}, count_ = 0;
    Guess guess_[TRIES] = {};
    bool won_ = false;
};
}  // namespace core
