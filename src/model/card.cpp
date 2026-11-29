#include "model/card.h"

#include <algorithm>

HandValue evaluate(const Hand &hand) {
  int total = 0;
  int aces = 0;
  for (const Card &c : hand) {
    if (c.rank == 1) {
      ++aces;
      total += 1;
    } else {
      total += std::min(c.rank, 10);
    }
  }
  bool soft = false;
  if (aces > 0 && total + 10 <= 21) {
    total += 10;
    soft = true;
  }
  return {total, soft};
}

bool is_blackjack(const Hand &hand) {
  return hand.size() == 2 && evaluate(hand).total == 21;
}
