#pragma once
#include <Arduino.h>
#include <esp_heap_caps.h>

#include <algorithm>
#include <cmath>
#include <new>

#include "game_art.h"
#include "gfx.h"
#include "model.h"
#include "services.h"
#include "widgets.h"

// What the games share.
namespace games {
constexpr uint32_t SIDE[] = {gfx::CYAN, gfx::MAGENTA}, GREEN = 0x39FF88, ORANGE = 0xFF9A3C, VIOLET = 0xA855FF;

// Something that lives in the big memory, made when it is first used: fast memory is scarce
template <class T> class Big {
public:
    T* operator->() { return &**this; }
    T& operator*() { if (!p_) p_ = new (heap_caps_malloc(sizeof(T), MALLOC_CAP_SPIRAM)) T(); return *p_; }

private:
    T* p_ = nullptr;
};
constexpr int TOP = 34, MID = (TOP + gfx::H) / 2;

enum Id { HOPPER, WORM, BREAKER, SOLITAIRE, MINES, MERGE, RALLY, TRAILS, QUICK, FOUR, CHECKERS, DOTS, DROP, DRIVE, RAID, ECHOES, CODE, REVERSI, PUCK, SUDOKU, PIXELS, CIRCUIT, BLACKOUT, COUNT };

struct Touch { bool down = false, pressed = false; int x = 0, y = 0; };
extern Touch one, half[2];  // any finger, and the finger on each player's half
extern float over;          // seconds since the game ended

bool again();  // a new touch after a short pause, so the last tap of a game doesn't start the next one
void begin(int id);     // a new game, or for some the one that was left
extern bool computer;   // it plays the other side
bool solo();            // the same, in a game that can do so
void toast(const char* s);  // a few words at the bottom, for a moment
void header(const char* right = nullptr);
void ended(int score, int& best);
bool faster(int value, int& best);  // the same where less is better. 0: doesn't count
void tally(bool won);               // one more game played to its end; saves
const char* clock(float seconds);   // 3:05
void soloOver(const char* headline, const char* line);
void soloOver(int score, int best);

void duelOver(int winner, int a, int b);  // both ends of the table can read who won
void scores(int a, int b, int cap = 44);
using ui::paragraph;

// Board games with a panel at each end, in x 6 to 72 and 408 to 474
struct Match { int wins[2] = {}, first = 0; };
extern Match matches[COUNT];
void sidePanels(const int (&number)[2], int turn, int winner, bool draw);  // turn and winner: a side, or -1

void startTable(int id);  // the card and board games
void renewTable();        // throw away what was left
void renewPuzzle(int id);
void playSolitaire(float dt);
void playMines(float dt);
void playMerge(float dt);
void playCheckers(float dt);
void playDots(float dt);

void startNew(int id);  // the newer ones
void startPuzzle(int id);
void playSudoku(float dt);
void playPixels(float dt);
void playCircuit(float dt);
void playBlackout(float dt);
void playDrop(float dt);
void playDrive(float dt);
void playRaid(float dt);
void playEcho(float dt);
void playCode(float dt);
void playReversi(float dt);
void playPuck(float dt);
}  // namespace games
