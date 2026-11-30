#include "model/count.h"

#include <algorithm>

int hi_lo(const Card& card) {
    if (card.rank == 1 || card.rank >= 10) return -1;
    if (card.rank <= 6) return 1;
    return 0;
}

void Counter::reset() {
    running_ = 0;
    seen_ = 0;
}

void Counter::see(const Card& card) {
    running_ += hi_lo(card);
    ++seen_;
}

double Counter::decks_left(int shoe_cards) const {
    return std::max(0.5, (shoe_cards - seen_) / 52.0);
}
