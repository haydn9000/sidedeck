#pragma once
#include <cstdint>
#include <vector>

// Klondike solitaire, one card at a time.
namespace core {
class Klondike {
public:
    static constexpr int STOCK = 0, WASTE = 1, HOME = 2, TABLE = 6, PILES = 13;  // 4 homes, 7 columns
    struct Pile { uint8_t count = 0, down = 0, card[24] = {}; };                 // the first `down` cards are face down

    explicit Klondike(uint32_t seed = 1) { deal(seed); }
    void deal(uint32_t seed);  // can be undone, so a new game by accident costs nothing
    void redeal(const Klondike& other);  // the cards of another game; can be undone
    const Pile& pile(int p) const { return now_[p]; }
    static int suit(int card) { return card / 13; }  // spade, heart, club, diamond
    static int rank(int card) { return card % 13; }  // 0 = ace
    static bool red(int card) { return suit(card) & 1; }
    void draw();  // turn over the next card, or start the pile again
    bool can(int from, int index, int to) const;
    bool move(int from, int index, int to);
    bool send(int from, int index);  // wherever it fits best
    bool collect();                  // once nothing is hidden: bring one card home
    bool undo();
    bool won() const;

private:
    struct State { Pile p[PILES]; };
    void keep();
    Pile now_[PILES];
    std::vector<State> past_;
};
}  // namespace core
