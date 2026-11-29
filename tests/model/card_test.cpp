#include "model/card.h"
#include <gtest/gtest.h>
#include <initializer_list>

namespace {

// Build a hand from ranks (1 = Ace ... 13 = King); suits don't matter here.
Hand hand(std::initializer_list<int> ranks) {
  Hand h;
  for (int r : ranks)
    h.push_back({r, 0});
  return h;
}

// ------------------------------------------------------------ evaluate()

TEST(Evaluate, EmptyHandIsZero) {
  HandValue v = evaluate({});
  EXPECT_EQ(v.total, 0);
  EXPECT_FALSE(v.soft);
}

TEST(Evaluate, NumberCardsCountAtFaceValue) {
  EXPECT_EQ(evaluate(hand({2, 3})).total, 5);
  EXPECT_EQ(evaluate(hand({9, 8})).total, 17);
}

TEST(Evaluate, FaceCardsCountAsTen) {
  EXPECT_EQ(evaluate(hand({10})).total, 10);
  EXPECT_EQ(evaluate(hand({11})).total, 10); // Jack
  EXPECT_EQ(evaluate(hand({12})).total, 10); // Queen
  EXPECT_EQ(evaluate(hand({13})).total, 10); // King
  EXPECT_EQ(evaluate(hand({13, 12})).total, 20);
}

TEST(Evaluate, AceCountsElevenWhenItFits) {
  HandValue v = evaluate(hand({1, 5}));
  EXPECT_EQ(v.total, 16);
  EXPECT_TRUE(v.soft);
}

TEST(Evaluate, AceDropsToOneToAvoidBust) {
  HandValue v = evaluate(hand({1, 5, 13}));
  EXPECT_EQ(v.total, 16);
  EXPECT_FALSE(v.soft);
}

TEST(Evaluate, PairOfAcesIsSoftTwelve) {
  HandValue v = evaluate(hand({1, 1}));
  EXPECT_EQ(v.total, 12);
  EXPECT_TRUE(v.soft);
}

TEST(Evaluate, AceAceNineIsSoftTwentyOne) {
  HandValue v = evaluate(hand({1, 1, 9}));
  EXPECT_EQ(v.total, 21);
  EXPECT_TRUE(v.soft);
}

TEST(Evaluate, AceAceKingIsHardTwelve) {
  HandValue v = evaluate(hand({1, 1, 13}));
  EXPECT_EQ(v.total, 12);
  EXPECT_FALSE(v.soft);
}

TEST(Evaluate, FourAcesIsSoftFourteen) {
  HandValue v = evaluate(hand({1, 1, 1, 1}));
  EXPECT_EQ(v.total, 14);
  EXPECT_TRUE(v.soft);
}

TEST(Evaluate, BustReportsRealTotal) {
  HandValue v = evaluate(hand({13, 12, 2}));
  EXPECT_EQ(v.total, 22);
  EXPECT_FALSE(v.soft);
}

TEST(Evaluate, BustWithAceKeepsAceLow) {
  HandValue v = evaluate(hand({13, 9, 1, 2}));
  EXPECT_EQ(v.total, 22);
  EXPECT_FALSE(v.soft);
}

// ------------------------------------------------------------ is_blackjack()

TEST(IsBlackjack, AceWithAnyTenValueCard) {
  for (int ten : {10, 11, 12, 13}) {
    EXPECT_TRUE(is_blackjack(hand({1, ten}))) << "rank " << ten;
    EXPECT_TRUE(is_blackjack(hand({ten, 1}))) << "rank " << ten;
  }
}

TEST(IsBlackjack, ThreeCardTwentyOneIsNotBlackjack) {
  EXPECT_FALSE(is_blackjack(hand({7, 7, 7})));
  EXPECT_FALSE(is_blackjack(hand({1, 1, 9})));
}

TEST(IsBlackjack, TwoCardsUnderTwentyOne) {
  EXPECT_FALSE(is_blackjack(hand({1, 1})));
  EXPECT_FALSE(is_blackjack(hand({13, 13})));
  EXPECT_FALSE(is_blackjack(hand({1, 9})));
}

} // namespace
