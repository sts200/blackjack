#include "model/shoe.h"

#include <algorithm>
#include <random>

#include "model/card.h"

Shoe::Shoe(int decks) {
  decks_ = decks;
  std::random_device rd;
  rng_.seed(rd());
  refill();
}

Card Shoe::draw() {
  if (cards_.empty()) {
    refill();
  }
  Card c = cards_.back();
  cards_.pop_back();
  return c;
}

void Shoe::refill() {
  cards_.clear();
  for (int d = 0; d < decks_; ++d)
    for (int s = 0; s < 4; ++s)
      for (int r = 1; r <= 13; ++r)
        cards_.push_back({r, s});
  std::shuffle(cards_.begin(), cards_.end(), rng_);
}

void Shoe::put_on_top(const std::vector<Card> &cards) {
  // draw() takes from the back
  cards_.insert(cards_.end(), cards.rbegin(), cards.rend());
}
