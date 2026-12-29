#pragma once
#include <string>

// The lights of the user's own Home Assistant server. Everything but busy() belongs to the net task.
namespace house {
void begin();
bool run(bool up);          // one small step. True while a light waits for an answer
bool set(const std::string& address, const std::string& key);  // false: one of them is no good. An empty address forgets both
std::string address();
bool busy();                // reading the long list, which needs the processor
}  // namespace house
