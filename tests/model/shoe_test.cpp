#include "model/shoe.h"

#include <gtest/gtest.h>

#include <map>
#include <utility>

#include "model/card.h"

namespace {

TEST(Shoe, StartsFull) {
    Shoe shoe(6);
    EXPECT_EQ(shoe.capacity(), 6 * 52);
    EXPECT_EQ(shoe.remaining(), 6 * 52);
}

TEST(Shoe, ContainsEachCardOncePerDeck) {
    Shoe shoe(6);
    std::map<std::pair<int, int>, int> seen;  // (rank, suit) -> count
    for (int i = 0; i < 6 * 52; ++i) {
        Card c = shoe.draw();
        ASSERT_GE(c.rank, 1);
        ASSERT_LE(c.rank, 13);
        ASSERT_GE(c.suit, 0);
        ASSERT_LE(c.suit, 3);
        ++seen[{c.rank, c.suit}];
    }
    EXPECT_EQ(seen.size(), 52u);
    for (const auto& [card, count] : seen) EXPECT_EQ(count, 6);
    EXPECT_EQ(shoe.remaining(), 0);
}

TEST(Shoe, DrawingRemovesCards) {
    Shoe shoe(1);
    shoe.draw();
    shoe.draw();
    EXPECT_EQ(shoe.remaining(), 50);
}

TEST(Shoe, DrawFromEmptyShoeRefills) {
    Shoe shoe(1);
    for (int i = 0; i < 52; ++i) shoe.draw();
    ASSERT_EQ(shoe.remaining(), 0);
    shoe.draw();
    EXPECT_EQ(shoe.remaining(), 51);
}

TEST(Shoe, NeedsShuffleAfterThreeQuarters) {
    Shoe shoe(6);
    const int cut = 6 * 52 / 4;  // 78 cards left triggers a reshuffle
    EXPECT_FALSE(shoe.needs_shuffle());
    while (shoe.remaining() > cut) shoe.draw();
    EXPECT_FALSE(shoe.needs_shuffle());  // exactly at the cut card: not yet
    shoe.draw();
    EXPECT_TRUE(shoe.needs_shuffle());
}

TEST(Shoe, RefillRestoresFullShoe) {
    Shoe shoe(2);
    for (int i = 0; i < 40; ++i) shoe.draw();
    shoe.refill();
    EXPECT_EQ(shoe.remaining(), 2 * 52);
}

}  // namespace
