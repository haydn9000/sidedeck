#pragma once
#include <cstdint>
#include <vector>

#include "klondike.h"

// Looks for a way to win a game of solitaire, knowing all cards. Used to deal only games that can be won, and for hints.
namespace core {
class Patience {
public:
    enum class Answer { Yes, No, Unsure };  // Unsure: gave up looking
    struct Step { int from, index, to; };   // as for Klondike::move(). from == Klondike::STOCK: turn over the next card

    // steps: how many positions to look at. Needs about 1.5 KB for each while it runs
    Answer look(const Klondike& game, int steps);
    // What to do now. It keeps to its plan while the game follows it, so that hints never run in circles
    Answer hint(const Klondike& game, int steps, Step& step);
    int left() const { return static_cast<int>(plan_.size()); }  // steps of the plan
    static bool deal(Klondike& game, uint32_t seed);  // a game that can be won. False if none was found: it dealt the last one tried

private:
    struct Table {
        uint8_t home[4], down[7], count[7], card[7][19];
        uint64_t talon;  // a bit for each card in the stock and the waste: with one card at a time all of them can be reached
        int parent;
        uint8_t from, index, to, what;  // the move that led here. what: the card
    };
    static uint64_t hashOf(const Table& t);
    static int promise(const Table& t);
    void add(Table& t);
    static Table tableOf(const Klondike& game);
    static bool same(const Table& a, const Table& b);
    Step stepOf(const Klondike& game, const Table& t) const;
    std::vector<Table> all_;
    struct Open { int promise, at; bool operator<(const Open& o) const { return promise < o.promise; } };
    std::vector<Open> open_;
    std::vector<uint64_t> seen_;
    std::vector<Table> plan_;  // from the start to the win
    size_t most_ = 0;
    bool full_ = false;
};
}  // namespace core
