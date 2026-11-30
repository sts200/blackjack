#include "model/count.h"

#include <gtest/gtest.h>

#include "model/card.h"

namespace {

Card card(int rank) { return {rank, 0}; }

TEST(HiLo, CardValues) {
    for (int r = 2; r <= 6; ++r) EXPECT_EQ(hi_lo(card(r)), 1) << r;
    for (int r = 7; r <= 9; ++r) EXPECT_EQ(hi_lo(card(r)), 0) << r;
    for (int r = 10; r <= 13; ++r) EXPECT_EQ(hi_lo(card(r)), -1) << r;
    EXPECT_EQ(hi_lo(card(1)), -1);
}

TEST(HiLo, FullDeckCountsToZero) {
    Counter c;
    for (int s = 0; s < 4; ++s)
        for (int r = 1; r <= 13; ++r) c.see({r, s});
    EXPECT_EQ(c.running(), 0);
    EXPECT_EQ(c.seen(), 52);
}

TEST(Counter, RunningCountAndReset) {
    Counter c;
    c.see(card(5));
    c.see(card(3));
    c.see(card(8));
    c.see(card(12));
    EXPECT_EQ(c.running(), 1);
    EXPECT_EQ(c.seen(), 4);
    c.reset();
    EXPECT_EQ(c.running(), 0);
    EXPECT_EQ(c.seen(), 0);
}

TEST(Counter, TrueCountDividesByDecksLeft) {
    Counter c;
    const int shoe = 6 * 52;
    for (int i = 0; i < 52; ++i) c.see(card(i < 30 ? 2 : 8));  // one deck seen, count +30
    EXPECT_EQ(c.running(), 30);
    EXPECT_DOUBLE_EQ(c.decks_left(shoe), 5.0);
    EXPECT_DOUBLE_EQ(c.true_count(shoe), 6.0);
}

TEST(Counter, DecksLeftNeverBelowHalf) {
    Counter c;
    for (int i = 0; i < 52; ++i) c.see(card(2));
    EXPECT_DOUBLE_EQ(c.decks_left(52), 0.5);
    EXPECT_DOUBLE_EQ(c.true_count(52), 104.0);
}

}  // namespace
