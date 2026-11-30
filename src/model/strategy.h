#pragma once
// Basic strategy for this game's rules: 6 decks, dealer stands on soft 17,
// double on any two cards, double after split, and the chosen surrender rule.
//
// Moves: H hit, S stand, D double (else hit), Ds double (else stand), P split,
// Rh surrender (else hit), Rs surrender (else stand), Rp surrender (else split).

#include <array>
#include <string>
#include <vector>

#include "model/card.h"
#include "model/game.h"

namespace strategy {

// Columns are the dealer's up card: 2 3 4 5 6 7 8 9 10 A.
constexpr int kColumns = 10;
extern const char* const kUpcards[kColumns];

struct ChartRow {
    std::string label;                         // e.g. "16", "A,7", "8,8"
    std::array<std::string, kColumns> moves;
    int lo = 0, hi = 0;  // hard rows: the totals the row covers
};

struct Chart {
    std::vector<ChartRow> hard;   // 17+ down to 5–8 (rows split further under early surrender)
    std::vector<ChartRow> soft;   // A,9 down to A,2
    std::vector<ChartRow> pairs;  // A,A then 10,10 down to 2,2
};

Chart chart(SurrenderRule rule);

// Where a hand sits in the chart against the dealer's up card.
struct Cell {
    enum class Table { None, Hard, Soft, Pairs } table = Table::None;
    int row = -1;
    int col = -1;
};

int upcard_column(const Card& up);
// With `pairs` false, a pair is looked up by its total instead (for a pair
// that can't be split).
Cell locate(const Chart& chart, const Hand& hand, const Card& up, bool pairs = true);

// The chart's move for this hand, or "" if it has none (a bust hand).
std::string advice(const Chart& chart, const Hand& hand, const Card& up, bool pairs = true);

// ---- judging a decision

enum class Action { Hit, Stand, Double, Split, Surrender };
const char* action_name(Action a);  // "Hit", "Stand", ...

// Which moves the player may make right now.
struct Allowed {
    bool double_down = true;
    bool split = true;
    bool surrender = true;
};

// The move basic strategy makes, given what's allowed: "double, else hit"
// becomes Hit when doubling isn't allowed, a pair that can't be split is
// played by its total, and so on.
Action best_action(const Chart& chart, const Hand& hand, const Card& up, Allowed allowed);

// "Hard 16", "Soft 18" or "8,8" (any two tens are "10,10").
std::string hand_name(const Hand& hand);
// "2" ... "10", "A" (face cards are "10").
const char* upcard_name(const Card& up);

}  // namespace strategy
