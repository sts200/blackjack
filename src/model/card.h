#pragma once
// Cards, hands and hand values.

#include <vector>

struct Card {
    int rank;  // 1 = Ace ... 13 = King
    int suit;  // 0 spades, 1 hearts, 2 diamonds, 3 clubs
};

using Hand = std::vector<Card>;

struct HandValue {
    int total;
    bool soft;  // an ace is currently counted as 11
};

// Best total for a hand, counting one ace as 11 when that doesn't bust.
HandValue evaluate(const Hand& hand);

// A two-card 21.
bool is_blackjack(const Hand& hand);
