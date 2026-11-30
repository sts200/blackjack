#pragma once
// A multi-deck shoe of shuffled cards.

#include <cstddef>
#include <random>
#include <vector>

#include "model/card.h"

class Shoe {
public:
    explicit Shoe(int decks);

    Card draw();

    // Reshuffle between rounds once three quarters of the shoe has been used.
    bool needs_shuffle() const { return cards_.size() < static_cast<size_t>(decks_ * 52 / 4); }

    int remaining() const { return static_cast<int>(cards_.size()); }
    int capacity() const { return decks_ * 52; }

    void refill();

    // Make `cards` the next ones drawn, in order (cards[0] first). For tests.
    void put_on_top(const std::vector<Card>& cards);

private:
    int decks_;
    std::mt19937 rng_;
    std::vector<Card> cards_;
};
