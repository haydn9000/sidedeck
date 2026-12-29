#pragma once
#include <string>
#include <vector>

// A pocket calculator: feed it keys, show what it says. Times and divide go before plus and minus.
namespace core {
class Calc {
public:
    // 0-9 . + - * / % = and: C clear, < take back a digit, ~ change sign
    void key(char k);
    std::string shown() const;  // the number on the display, or what is wrong
    const std::string& line() const { return sum; }  // the sum so far

private:
    double value() const;
    double work(size_t n) const;  // the first n numbers
    void show(double v);
    std::vector<double> nums;
    std::vector<char> ops;
    std::string entry, sum;
    double exact = 0;            // the last answer, with all its digits
    bool answer = false, wrong = false;
};
}  // namespace core
