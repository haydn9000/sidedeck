#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// What the devices on your own network call themselves. Asks in three ways: the router's DNS, multicast DNS and NetBIOS.
// The answers come from strangers: every length, jump and count is checked.
namespace core {
struct Named {
    std::string name;
    int rank = 0;  // a name somebody gave it beats the one from the factory
    void offer(std::string n, int r);
};

constexpr size_t ASK = 480;                                        // room a question needs at most
size_t askName(uint8_t* out, uint32_t ip, uint16_t id);            // "who is 192.168.1.5?" ip: first number in the lowest byte
size_t askServices(uint8_t* out);                                  // "who has a screen, a speaker, a printer...?"
size_t askNetbios(uint8_t* out, uint16_t id);
void readDns(const uint8_t* p, size_t n, Named& to);               // an answer to one of the first two
void readNetbios(const uint8_t* p, size_t n, Named& to);
}  // namespace core
