#include "calc.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace core {
static std::string number(double v)
{
    char b[32];
    snprintf(b, sizeof b, "%.10g", v == 0 ? 0 : v);  // no "-0"
    return b;
}
static const char* sign(char op) { return op == '*' ? " \xC3\x97 " : op == '/' ? " \xC3\xB7 " : op == '+' ? " + " : " - "; }

double Calc::value() const { return answer ? exact : atof(entry.c_str()); }
std::string Calc::shown() const { return wrong ? "Can't do that" : !entry.empty() ? entry : nums.empty() ? "0" : number(nums.back()); }

double Calc::work(size_t n) const
{
    double total = 0, part = nums[0];
    char add = '+';
    for (size_t i = 1; i < n; ++i) {
        const char op = ops[i - 1];
        if (op == '*') part *= nums[i];
        else if (op == '/') part /= nums[i];
        else { total += add == '+' ? part : -part; add = op; part = nums[i]; }
    }
    return total + (add == '+' ? part : -part);
}

void Calc::show(double v)
{
    wrong = !std::isfinite(v);
    exact = v;
    entry = number(v);
    answer = true;
}

void Calc::key(char k)
{
    if (k == 'C' || (wrong && k != '=')) { *this = Calc(); if (k == 'C') return; }
    if (wrong) return;
    if ((k >= '0' && k <= '9') || k == '.') {
        if (answer) { entry.clear(); answer = false; if (nums.empty()) sum.clear(); }
        if (entry.size() >= 12 || (k == '.' && entry.find('.') != std::string::npos)) return;
        if (k == '.' && entry.empty()) entry = "0";
        if (entry == "0" && k != '.') entry.clear();
        entry += k;
    } else if (k == '<') {
        if (answer) { entry.clear(); answer = false; if (nums.empty()) sum.clear(); }
        else if (!entry.empty()) entry.pop_back();
        if (entry == "-") entry.clear();
    } else if (k == '~') {
        if (!entry.empty() && value() != 0) show(-value());
    } else if (k == '%') {
        if (entry.empty()) return;
        // 80 + 10 % means ten percent of the 80, like on any pocket calculator
        const bool part = !ops.empty() && (ops.back() == '+' || ops.back() == '-');
        show(value() / 100 * (part ? work(nums.size()) : 1));
    } else if (k == '=') {
        if (nums.empty()) return;
        if (entry.empty()) ops.pop_back();  // "5 + =" is 5
        else nums.push_back(value());
        const double v = work(nums.size());
        sum = number(nums[0]);
        for (size_t i = 0; i < ops.size(); ++i) sum += sign(ops[i]) + number(nums[i + 1]);
        sum += " =";
        nums.clear();
        ops.clear();
        show(v);
    } else if (k == '+' || k == '-' || k == '*' || k == '/') {
        if (nums.size() >= 20) return;
        if (!entry.empty()) { nums.push_back(value()); ops.push_back(k); }
        else if (!nums.empty()) ops.back() = k;  // changed your mind
        else { nums.push_back(0); ops.push_back(k); }
        entry.clear();
        answer = false;
        sum.clear();
        for (size_t i = 0; i < nums.size(); ++i) sum += number(nums[i]) + sign(ops[i]);
    }
}
}  // namespace core
