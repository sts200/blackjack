#include "model/strategy.h"

#include <gtest/gtest.h>

#include <initializer_list>
#include <string>

#include "model/card.h"
#include "model/game.h"

namespace {

using strategy::Action;
using strategy::advice;
using strategy::Allowed;
using strategy::best_action;
using strategy::Cell;
using strategy::chart;
using strategy::locate;

// Ranks: 1 = Ace ... 13 = King; suits don't matter.
Hand hand(std::initializer_list<int> ranks) {
    Hand h;
    for (int r : ranks) h.push_back({r, 0});
    return h;
}
Card up(int rank) { return {rank, 0}; }

TEST(StrategyChart, RowCounts) {
    EXPECT_EQ(chart(SurrenderRule::Off).hard.size(), 10u);
    EXPECT_EQ(chart(SurrenderRule::Late).hard.size(), 10u);
    EXPECT_EQ(chart(SurrenderRule::Early).hard.size(), 12u);  // 17 / 18+ and 8 / 5–7 split
    for (SurrenderRule r : {SurrenderRule::Off, SurrenderRule::Late, SurrenderRule::Early}) {
        EXPECT_EQ(chart(r).soft.size(), 8u);
        EXPECT_EQ(chart(r).pairs.size(), 10u);
    }
}

TEST(StrategyChart, UpcardColumns) {
    EXPECT_EQ(strategy::upcard_column(up(2)), 0);
    EXPECT_EQ(strategy::upcard_column(up(9)), 7);
    EXPECT_EQ(strategy::upcard_column(up(10)), 8);
    EXPECT_EQ(strategy::upcard_column(up(13)), 8);  // King counts as 10
    EXPECT_EQ(strategy::upcard_column(up(1)), 9);
}

TEST(StrategyLocate, PairsGoToThePairsTable) {
    auto ch = chart(SurrenderRule::Late);
    Cell c = locate(ch, hand({8, 8}), up(6));
    EXPECT_EQ(c.table, Cell::Table::Pairs);
    EXPECT_EQ(ch.pairs[c.row].label, "8,8");
    EXPECT_EQ(locate(ch, hand({13, 12}), up(6)).row, 1);  // any two tens: "10,10"
    EXPECT_EQ(locate(ch, hand({1, 1}), up(6)).row, 0);
}

TEST(StrategyLocate, SoftTotals) {
    auto ch = chart(SurrenderRule::Late);
    Cell c = locate(ch, hand({1, 7}), up(3));
    EXPECT_EQ(c.table, Cell::Table::Soft);
    EXPECT_EQ(ch.soft[c.row].label, "A,7");
    EXPECT_EQ(ch.soft[locate(ch, hand({1, 2, 4}), up(3)).row].label, "A,6");  // soft 17, 3 cards
}

TEST(StrategyLocate, HardTotals) {
    auto ch = chart(SurrenderRule::Late);
    EXPECT_EQ(ch.hard[locate(ch, hand({10, 6}), up(9)).row].label, "16");
    EXPECT_EQ(ch.hard[locate(ch, hand({3, 4}), up(9)).row].label, "5–8");
    EXPECT_EQ(ch.hard[locate(ch, hand({10, 9}), up(9)).row].label, "17+");
    EXPECT_EQ(ch.hard[locate(ch, hand({10, 1, 5}), up(9)).row].label, "16");  // ace counts 1
}

TEST(StrategyLocate, BustHandIsNotInTheChart) {
    Cell c = locate(chart(SurrenderRule::Late), hand({10, 6, 9}), up(9));
    EXPECT_EQ(c.table, Cell::Table::None);
}

TEST(StrategyAdvice, BasicPlays) {
    auto ch = chart(SurrenderRule::Off);
    EXPECT_EQ(advice(ch, hand({6, 5}), up(10)), "D");   // 11 v 10
    EXPECT_EQ(advice(ch, hand({6, 5}), up(1)), "H");    // 11 v A
    EXPECT_EQ(advice(ch, hand({10, 2}), up(4)), "S");   // 12 v 4
    EXPECT_EQ(advice(ch, hand({10, 2}), up(2)), "H");   // 12 v 2
    EXPECT_EQ(advice(ch, hand({1, 7}), up(3)), "Ds");   // soft 18 v 3
    EXPECT_EQ(advice(ch, hand({9, 9}), up(7)), "S");    // 9,9 v 7
    EXPECT_EQ(advice(ch, hand({5, 5}), up(9)), "D");    // 5,5 plays as 10
    EXPECT_EQ(advice(ch, hand({10, 6, 9}), up(9)), "");  // bust
}

TEST(StrategyAdvice, NoSurrenderWhenOff) {
    auto ch = chart(SurrenderRule::Off);
    EXPECT_EQ(advice(ch, hand({10, 6}), up(10)), "H");
    EXPECT_EQ(advice(ch, hand({10, 5}), up(10)), "H");
}

TEST(StrategyAdvice, LateSurrender) {
    auto ch = chart(SurrenderRule::Late);
    EXPECT_EQ(advice(ch, hand({10, 6}), up(9)), "Rh");
    EXPECT_EQ(advice(ch, hand({10, 6}), up(10)), "Rh");
    EXPECT_EQ(advice(ch, hand({10, 6}), up(1)), "Rh");
    EXPECT_EQ(advice(ch, hand({10, 5}), up(10)), "Rh");
    EXPECT_EQ(advice(ch, hand({10, 5}), up(9)), "H");
    EXPECT_EQ(advice(ch, hand({8, 8}), up(10)), "P");  // no surrendering 8,8 late
}

TEST(StrategyAdvice, EarlySurrender) {
    auto ch = chart(SurrenderRule::Early);
    EXPECT_EQ(advice(ch, hand({10, 4}), up(10)), "Rh");
    EXPECT_EQ(advice(ch, hand({10, 2}), up(1)), "Rh");
    EXPECT_EQ(advice(ch, hand({10, 7}), up(1)), "Rs");  // 17 v A
    EXPECT_EQ(advice(ch, hand({10, 8}), up(1)), "S");   // 18 v A
    EXPECT_EQ(advice(ch, hand({2, 3}), up(1)), "Rh");   // 5 v A
    EXPECT_EQ(advice(ch, hand({3, 5}), up(1)), "H");    // 8 v A
    EXPECT_EQ(advice(ch, hand({8, 8}), up(1)), "Rp");
    EXPECT_EQ(advice(ch, hand({7, 7}), up(10)), "Rh");
}

// ---------------------------------------------------------------- judging decisions

constexpr Allowed kAll{true, true, true};

TEST(StrategyBestAction, FollowsTheChartWhenEverythingIsAllowed) {
    auto ch = chart(SurrenderRule::Late);
    EXPECT_EQ(best_action(ch, hand({6, 5}), up(10), kAll), Action::Double);
    EXPECT_EQ(best_action(ch, hand({10, 2}), up(4), kAll), Action::Stand);
    EXPECT_EQ(best_action(ch, hand({10, 2}), up(2), kAll), Action::Hit);
    EXPECT_EQ(best_action(ch, hand({8, 8}), up(10), kAll), Action::Split);
    EXPECT_EQ(best_action(ch, hand({10, 6}), up(10), kAll), Action::Surrender);
}

TEST(StrategyBestAction, DoubleFallsBack) {
    auto ch = chart(SurrenderRule::Late);
    Allowed no_double{false, true, true};
    EXPECT_EQ(best_action(ch, hand({6, 5}), up(10), no_double), Action::Hit);   // D
    EXPECT_EQ(best_action(ch, hand({1, 7}), up(3), no_double), Action::Stand);  // Ds
    EXPECT_EQ(best_action(ch, hand({2, 4, 1, 1}), up(3), no_double), Action::Stand);  // soft 18
}

TEST(StrategyBestAction, SurrenderFallsBack) {
    Allowed no_surrender{true, true, false};
    auto late = chart(SurrenderRule::Late);
    EXPECT_EQ(best_action(late, hand({10, 6}), up(10), no_surrender), Action::Hit);  // Rh
    auto early = chart(SurrenderRule::Early);
    EXPECT_EQ(best_action(early, hand({10, 7}), up(1), no_surrender), Action::Stand);  // Rs
    EXPECT_EQ(best_action(early, hand({8, 8}), up(1), no_surrender), Action::Split);   // Rp
    EXPECT_EQ(best_action(early, hand({8, 8}), up(1), kAll), Action::Surrender);
}

TEST(StrategyBestAction, UnsplittablePairPlaysByItsTotal) {
    auto ch = chart(SurrenderRule::Late);
    Allowed no_split{true, false, true};
    EXPECT_EQ(best_action(ch, hand({8, 8}), up(6), no_split), Action::Stand);    // hard 16 v 6
    EXPECT_EQ(best_action(ch, hand({8, 8}), up(10), no_split), Action::Surrender);  // 16 v 10
    EXPECT_EQ(best_action(ch, hand({2, 2}), up(5), no_split), Action::Hit);      // hard 4
    EXPECT_EQ(best_action(ch, hand({1, 1}), up(6), no_split), Action::Hit);      // soft 12
    Allowed nothing{false, false, false};
    EXPECT_EQ(best_action(ch, hand({8, 8}), up(10), nothing), Action::Hit);
}

TEST(StrategyNames, HandNames) {
    EXPECT_EQ(strategy::hand_name(hand({10, 6})), "Hard 16");
    EXPECT_EQ(strategy::hand_name(hand({1, 7})), "Soft 18");
    EXPECT_EQ(strategy::hand_name(hand({8, 8})), "8,8");
    EXPECT_EQ(strategy::hand_name(hand({13, 10})), "10,10");
    EXPECT_EQ(strategy::hand_name(hand({1, 1})), "A,A");
    EXPECT_EQ(strategy::hand_name(hand({1, 5, 10})), "Hard 16");
    EXPECT_EQ(std::string(strategy::upcard_name(up(12))), "10");
    EXPECT_EQ(std::string(strategy::upcard_name(up(1))), "A");
    EXPECT_EQ(std::string(strategy::action_name(Action::Double)), "Double");
}

}  // namespace
