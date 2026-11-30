#pragma once
// Hi-Lo card counting: 2–6 count +1, 7–9 count 0, tens and aces count −1.

#include "model/card.h"

int hi_lo(const Card& card);

class Counter {
public:
    void reset();  // a fresh shoe
    void see(const Card& card);

    int running() const { return running_; }
    int seen() const { return seen_; }
    // Decks not yet seen in a shoe of `shoe_cards` cards (at least half a deck).
    double decks_left(int shoe_cards) const;
    // The running count per deck not yet seen.
    double true_count(int shoe_cards) const { return running_ / decks_left(shoe_cards); }

private:
    int running_ = 0;
    int seen_ = 0;
};
