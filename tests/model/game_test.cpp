#include "model/game.h"

#include <gtest/gtest.h>

#include <initializer_list>
#include <vector>

#include "model/bot.h"
#include "model/card.h"

namespace {

// Cards come off the shoe in deal order: player, dealer up card, player,
// dealer hole card, then whatever is drawn next. Ranks: 1 = Ace ... 13 = King.
void stack(Game& g, std::initializer_list<int> ranks) {
    std::vector<Card> cards;
    for (int r : ranks) cards.push_back({r, 0});
    g.shoe().put_on_top(cards);
}

// Play the dealer out and settle, as the UI does.
Settlement finish(Game& g, Next next) {
    while (next == Next::NextHand) next = g.next_hand();
    if (next == Next::Dealer)
        while (g.dealer_must_draw()) g.dealer_draw();
    return g.settle();
}

// ---------------------------------------------------------------- betting

TEST(GameBetting, StartsWithDefaultBetAndBalance) {
    Game g;
    EXPECT_EQ(g.balance(), Game::kStartBalance);
    EXPECT_EQ(g.bet(), Game::kDefaultBet);
    EXPECT_EQ(g.phase(), Phase::Betting);
    EXPECT_TRUE(g.can_deal());
}

TEST(GameBetting, SteppingDownFromMinimumTakesBetOff) {
    Game g;
    g.set_bet(Game::kMinBet);
    EXPECT_TRUE(g.change_bet(-Game::kMinBet));
    EXPECT_EQ(g.bet(), 0);
    EXPECT_FALSE(g.can_deal());
    EXPECT_FALSE(g.change_bet(-Game::kMinBet));  // already off
    EXPECT_TRUE(g.change_bet(Game::kMinBet));
    EXPECT_EQ(g.bet(), Game::kMinBet);
}

TEST(GameBetting, BetIsClampedToBalance) {
    Game g;
    g.set_bet(5);
    EXPECT_EQ(g.bet(), Game::kMinBet);
    g.set_bet(1'000'000);
    EXPECT_EQ(g.bet(), Game::kStartBalance);
    EXPECT_FALSE(g.change_bet(Game::kMinBet));
}

TEST(GameBetting, ResetBalanceClearsBet) {
    Game g;
    g.reset_balance();
    EXPECT_EQ(g.balance(), Game::kStartBalance);
    EXPECT_EQ(g.bet(), 0);
}

TEST(GameBetting, BetCannotChangeDuringRound) {
    Game g;
    stack(g, {10, 7, 8, 10});
    g.deal();
    EXPECT_FALSE(g.change_bet(Game::kMinBet));
    g.set_bet(200);
    EXPECT_EQ(g.bet(), Game::kDefaultBet);
}

// ---------------------------------------------------------------- dealing

TEST(GameDeal, DealsTwoCardsEachAndTakesTheBet) {
    Game g;
    stack(g, {10, 7, 8, 10});
    EXPECT_EQ(g.deal(), Next::Player);
    EXPECT_EQ(g.phase(), Phase::PlayerTurn);
    EXPECT_EQ(g.balance(), Game::kStartBalance - Game::kDefaultBet);
    ASSERT_EQ(g.hands().size(), 1u);
    EXPECT_EQ(g.hands()[0].cards.size(), 2u);
    EXPECT_EQ(g.hands()[0].bet, Game::kDefaultBet);
    EXPECT_EQ(g.dealer().size(), 2u);
    EXPECT_EQ(g.dealer()[0].rank, 7);  // up card
    std::vector<Game::Dealt> dealt = g.take_dealt();
    ASSERT_EQ(dealt.size(), 4u);
    std::vector<int> order{0, Game::kDealer, 0, Game::kDealer};
    for (size_t i = 0; i < 4; ++i) EXPECT_EQ(dealt[i].seat, order[i]) << i;
    EXPECT_TRUE(g.take_dealt().empty());
}

TEST(GameDeal, PlayerBlackjackPaysThreeToTwo) {
    Game g;
    stack(g, {1, 9, 13, 8});
    EXPECT_EQ(g.deal(), Next::Settle);
    Settlement s = g.settle();
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Blackjack);
    EXPECT_EQ(s.returned, 50 + 75);
    EXPECT_EQ(g.balance(), 1000 + 75);
    EXPECT_EQ(g.phase(), Phase::RoundOver);
}

TEST(GameDeal, BothBlackjackPushes) {
    Game g;
    stack(g, {1, 1, 13, 12});
    EXPECT_EQ(g.deal(), Next::Settle);
    g.settle();
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Push);
    EXPECT_EQ(g.balance(), 1000);
}

TEST(GameDeal, DealerBlackjackEndsRoundAtOnce) {
    Game g;
    stack(g, {10, 1, 9, 13});
    EXPECT_EQ(g.deal(), Next::Settle);
    EXPECT_FALSE(g.can_double());
    g.settle();
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Lose);
    EXPECT_EQ(g.balance(), 950);
}

TEST(GameDeal, OutOfChipsNeedsAResetAndANewBet) {
    Game g;
    g.set_bet(1000);
    stack(g, {10, 10, 6, 10, 10});  // 16 vs 20, hit and bust
    g.deal();
    finish(g, g.hit());
    EXPECT_EQ(g.balance(), 0);
    EXPECT_TRUE(g.out_of_chips());
    EXPECT_FALSE(g.can_deal());
    g.deal();  // ignored
    EXPECT_EQ(g.phase(), Phase::RoundOver);

    g.reset_balance();
    EXPECT_EQ(g.balance(), Game::kStartBalance);
    EXPECT_EQ(g.bet(), 0);
    EXPECT_FALSE(g.can_deal());  // waits for a bet
    g.set_bet(30);
    EXPECT_TRUE(g.can_deal());
    stack(g, {10, 7, 8, 10});
    g.deal();
    EXPECT_EQ(g.balance(), Game::kStartBalance - 30);
}

// ---------------------------------------------------------------- player moves

TEST(GamePlay, HitToBustSkipsTheDealer) {
    Game g;
    stack(g, {10, 7, 6, 10, 9});
    g.deal();
    EXPECT_EQ(g.hit(), Next::NextHand);
    EXPECT_EQ(g.next_hand(), Next::Settle);
    g.settle();
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Bust);
    EXPECT_EQ(g.dealer().size(), 2u);  // the dealer didn't draw
    EXPECT_EQ(g.balance(), 950);
}

TEST(GamePlay, HittingTo21FinishesTheHand) {
    Game g;
    stack(g, {10, 7, 6, 10, 5});
    g.deal();
    EXPECT_EQ(g.hit(), Next::NextHand);
}

TEST(GamePlay, MovesAreIgnoredOnceTheHandIsFinished) {
    Game g;
    stack(g, {10, 7, 6, 10, 9});
    g.deal();
    g.hit();  // bust
    g.take_dealt();
    EXPECT_EQ(g.hit(), Next::NextHand);
    EXPECT_TRUE(g.take_dealt().empty());
    EXPECT_EQ(g.hands()[0].cards.size(), 3u);
}

TEST(GamePlay, StandAndWin) {
    Game g;
    stack(g, {10, 10, 10, 7});
    g.deal();
    EXPECT_EQ(g.stand(), Next::NextHand);
    EXPECT_EQ(g.next_hand(), Next::Dealer);
    EXPECT_EQ(g.phase(), Phase::DealerTurn);
    EXPECT_FALSE(g.dealer_must_draw());
    Settlement s = g.settle();
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Win);
    EXPECT_EQ(s.returned, 100);
    EXPECT_EQ(g.balance(), 1050);
}

TEST(GamePlay, EqualTotalsPush) {
    Game g;
    stack(g, {10, 10, 8, 8});
    g.deal();
    finish(g, g.stand());
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Push);
    EXPECT_EQ(g.balance(), 1000);
}

TEST(GamePlay, DoubleTakesOneCardAndDoublesTheBet) {
    Game g;
    stack(g, {6, 6, 5, 10, 10, 10});  // 11 vs 16; double gets a 10; dealer busts
    g.deal();
    EXPECT_TRUE(g.can_double());
    EXPECT_EQ(g.double_down(), Next::NextHand);
    EXPECT_EQ(g.hands()[0].bet, 100);
    EXPECT_EQ(g.hands()[0].cards.size(), 3u);
    EXPECT_EQ(g.balance(), 900);
    Settlement s = finish(g, Next::NextHand);
    EXPECT_EQ(g.dealer().size(), 3u);
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Win);
    EXPECT_EQ(s.returned, 200);
    EXPECT_EQ(g.balance(), 1100);
}

TEST(GamePlay, CannotDoubleWithoutTheChips) {
    Game g;
    g.set_bet(600);
    stack(g, {6, 6, 5, 10});
    g.deal();
    EXPECT_FALSE(g.can_double());
    EXPECT_FALSE(g.can_split());
}

TEST(GamePlay, CannotDoubleAfterHitting) {
    Game g;
    stack(g, {2, 7, 3, 10, 2});
    g.deal();
    g.hit();
    EXPECT_FALSE(g.can_double());
    EXPECT_FALSE(g.can_surrender());
}

// ---------------------------------------------------------------- dealer

TEST(GameDealer, DrawsTo17) {
    Game g;
    stack(g, {10, 10, 9, 2, 3, 2});  // dealer 12, draws 3 (15), draws 2 (17)
    g.deal();
    EXPECT_EQ(finish(g, g.stand()).returned, 100);
    EXPECT_EQ(g.dealer().size(), 4u);
    EXPECT_EQ(evaluate(g.dealer()).total, 17);
}

TEST(GameDealer, StandsOnSoft17) {
    Game g;
    stack(g, {10, 1, 8, 6});
    g.deal();
    g.stand();
    g.next_hand();
    EXPECT_FALSE(g.dealer_must_draw());
    g.settle();
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Win);
}

TEST(GameDealer, CannotSettleWhileDealerMustDraw) {
    Game g;
    stack(g, {10, 10, 9, 2});
    g.deal();
    g.stand();
    g.next_hand();
    ASSERT_TRUE(g.dealer_must_draw());
    Settlement s = g.settle();
    EXPECT_EQ(s.wagered, 0);
    EXPECT_EQ(g.phase(), Phase::DealerTurn);
}

// ---------------------------------------------------------------- splitting

TEST(GameSplit, MakesTwoHandsEachWithTheBet) {
    Game g;
    stack(g, {8, 10, 8, 7, 3});
    g.deal();
    ASSERT_TRUE(g.can_split());
    g.take_dealt();
    EXPECT_EQ(g.split(), Next::Player);
    ASSERT_EQ(g.hands().size(), 2u);
    EXPECT_EQ(g.balance(), 900);
    EXPECT_EQ(g.total_wager(), 100);
    EXPECT_EQ(g.hands()[0].cards.size(), 2u);  // 8, 3
    EXPECT_EQ(g.hands()[1].cards.size(), 1u);  // 8, waiting for its second card
    std::vector<Game::Dealt> dealt = g.take_dealt();
    ASSERT_EQ(dealt.size(), 1u);
    EXPECT_EQ(dealt[0].seat, 0);
    EXPECT_EQ(dealt[0].hand, 0);
}

TEST(GameSplit, TenValueCardsSplit) {
    Game g;
    stack(g, {13, 7, 12, 10});
    g.deal();
    EXPECT_TRUE(g.can_split());
}

TEST(GameSplit, PlaysEachHandInTurn) {
    Game g;
    // 8,8 vs 7 + hole 10 (17). Hand 1: 8,10 = 18 stand. Hand 2: 8,3 hit 9 = 20.
    stack(g, {8, 7, 8, 10, 10, 3, 9});
    g.deal();
    g.split();
    EXPECT_EQ(g.stand(), Next::NextHand);
    EXPECT_EQ(g.next_hand(), Next::Player);
    EXPECT_EQ(g.active(), 1u);
    EXPECT_EQ(g.hit(), Next::Player);
    EXPECT_EQ(g.stand(), Next::NextHand);
    Settlement s = finish(g, Next::NextHand);
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Win);
    EXPECT_EQ(g.hands()[1].outcome, Outcome::Win);
    EXPECT_EQ(s.returned, 200);
    EXPECT_EQ(g.balance(), 1100);
}

TEST(GameSplit, TwentyOneAfterSplitIsNotBlackjack) {
    Game g;
    // A,A split: each ace gets one card. Hand 1: A,K = 21. Hand 2: A,5 = 16.
    stack(g, {1, 10, 1, 9, 13, 5});
    g.deal();
    EXPECT_EQ(g.split(), Next::NextHand);  // split aces get one card each
    EXPECT_FALSE(g.can_split());
    EXPECT_EQ(g.next_hand(), Next::NextHand);
    EXPECT_EQ(g.hands()[1].cards.size(), 2u);
    Settlement s = finish(g, Next::NextHand);
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Win);  // paid 1:1, not 3:2
    EXPECT_EQ(g.hands()[1].outcome, Outcome::Lose);
    EXPECT_EQ(s.returned, 100);
}

TEST(GameSplit, AtMostFourHands) {
    Game g;
    stack(g, {8, 7, 8, 10, 8, 8, 8, 2});
    g.deal();
    g.split();  // hand 1: 8,8
    g.split();  // hand 1: 8,8 again
    g.split();  // hand 1: 8,8 again
    EXPECT_EQ(g.hands().size(), 4u);
    EXPECT_FALSE(g.can_split());
}

TEST(GameSplit, AllHandsBustSkipsTheDealer) {
    Game g;
    stack(g, {8, 7, 8, 10, 6, 10, 6, 10});
    g.deal();
    g.split();
    EXPECT_EQ(g.hit(), Next::NextHand);  // 8,6,10
    EXPECT_EQ(g.next_hand(), Next::Player);
    EXPECT_EQ(g.hit(), Next::NextHand);  // 8,6,10
    EXPECT_EQ(g.next_hand(), Next::Settle);
}

// ---------------------------------------------------------------- surrender

TEST(GameSurrender, LateSurrenderReturnsHalf) {
    Game g;
    stack(g, {10, 10, 6, 7});
    g.deal();
    ASSERT_TRUE(g.can_surrender());
    EXPECT_EQ(g.surrender(), Next::NextHand);
    EXPECT_EQ(g.next_hand(), Next::Settle);  // no hand left for the dealer to play
    Settlement s = g.settle();
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Surrender);
    EXPECT_EQ(s.returned, 25);
    EXPECT_EQ(s.stake_back, 25);
    EXPECT_EQ(g.balance(), 975);
}

TEST(GameSurrender, OffMeansNoSurrender) {
    Game g;
    g.set_surrender_rule(SurrenderRule::Off);
    stack(g, {10, 10, 6, 7});
    g.deal();
    EXPECT_FALSE(g.can_surrender());
    EXPECT_EQ(g.surrender(), Next::Player);  // not allowed: nothing happens
}

TEST(GameSurrender, NotAfterSplitting) {
    Game g;
    stack(g, {8, 10, 8, 7, 3});
    g.deal();
    g.split();
    EXPECT_FALSE(g.can_surrender());
}

TEST(GameSurrender, RuleChangeAppliesFromNextDeal) {
    Game g;
    stack(g, {10, 10, 6, 7});
    g.deal();
    g.set_surrender_rule(SurrenderRule::Off);
    EXPECT_EQ(g.surrender_rule(), SurrenderRule::Late);
    EXPECT_TRUE(g.can_surrender());
    finish(g, g.surrender());
    stack(g, {10, 10, 6, 7});
    g.deal();
    EXPECT_EQ(g.surrender_rule(), SurrenderRule::Off);
    EXPECT_FALSE(g.can_surrender());
}

TEST(GameSurrender, EarlySurrenderBeatsDealerBlackjack) {
    Game g;
    g.set_surrender_rule(SurrenderRule::Early);
    stack(g, {10, 1, 6, 13});  // dealer has blackjack
    EXPECT_EQ(g.deal(), Next::Player);  // no peek yet
    EXPECT_TRUE(g.can_surrender());
    EXPECT_EQ(g.surrender(), Next::NextHand);
    EXPECT_EQ(g.next_hand(), Next::Settle);
    g.settle();
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Surrender);
    EXPECT_EQ(g.balance(), 975);
}

TEST(GameSurrender, EarlyPeekEndsTurnWhenPlayerActs) {
    Game g;
    g.set_surrender_rule(SurrenderRule::Early);
    stack(g, {10, 1, 6, 13});
    g.deal();
    g.take_dealt();
    EXPECT_EQ(g.hit(), Next::NextHand);   // the dealer peeks: no card
    EXPECT_TRUE(g.take_dealt().empty());
    EXPECT_EQ(g.next_hand(), Next::Settle);
    g.settle();
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Lose);
    EXPECT_EQ(g.balance(), 950);
}

TEST(GameSurrender, EarlyPeekWithoutBlackjackLetsTheMoveHappen) {
    Game g;
    g.set_surrender_rule(SurrenderRule::Early);
    stack(g, {10, 1, 6, 8, 2});
    g.deal();
    EXPECT_EQ(g.hit(), Next::Player);
    EXPECT_EQ(g.hands()[0].cards.size(), 3u);
}

// ---------------------------------------------------------------- other players

// Let the bots play until it's your turn, the dealer's, or time to settle.
Next run_bots(Game& g, Next next) {
    for (;;) {
        if (next == Next::NextHand)
            next = g.next_hand();
        else if (next == Next::Player && g.bot_turn())
            next = make_move(g, basic_strategy_move(g));
        else
            return next;
    }
}

TEST(GameSeats, YouSitInTheMiddleAndBotsFillOutwards) {
    auto positions = [](int players) {
        Game g;
        g.set_players(players);
        g.deal();
        std::vector<int> p;
        for (const Seat& s : g.seats()) p.push_back(s.position);
        EXPECT_EQ(g.seats()[g.you()].position, Game::kYourPosition);
        EXPECT_FALSE(g.seats()[g.you()].bot);
        return p;
    };
    EXPECT_EQ(positions(1), (std::vector<int>{3}));
    EXPECT_EQ(positions(2), (std::vector<int>{2, 3}));
    EXPECT_EQ(positions(3), (std::vector<int>{2, 3, 4}));
    EXPECT_EQ(positions(5), (std::vector<int>{1, 2, 3, 4, 5}));
    EXPECT_EQ(positions(7), (std::vector<int>{0, 1, 2, 3, 4, 5, 6}));
}

TEST(GameSeats, PlayerCountIsClampedAndAppliesFromNextDeal) {
    Game g;
    g.set_players(0);
    EXPECT_EQ(g.next_players(), 1);
    g.set_players(12);
    EXPECT_EQ(g.next_players(), Game::kMaxPlayers);
    EXPECT_EQ(g.players(), 1);
    g.deal();
    EXPECT_EQ(g.players(), 7);
}

TEST(GameSeats, DealsRoundTheTableFromTheDealersLeft) {
    Game g;
    g.set_players(3);
    stack(g, {10, 10, 5, 7, 7, 9, 6, 10});
    g.deal();
    std::vector<Game::Dealt> dealt = g.take_dealt();
    std::vector<int> order{0, 1, 2, Game::kDealer, 0, 1, 2, Game::kDealer};
    ASSERT_EQ(dealt.size(), order.size());
    for (size_t i = 0; i < order.size(); ++i) EXPECT_EQ(dealt[i].seat, order[i]) << i;
    EXPECT_EQ(g.you(), 1u);
    EXPECT_EQ(g.seats()[0].hands[0].bet, Game::kBotBet);
    EXPECT_EQ(g.hands()[0].bet, Game::kDefaultBet);
}

TEST(GameSeats, BotsPlayBeforeAndAfterYou) {
    Game g;
    g.set_players(3);
    // bot 10,7 (stands) · you 10,9 · bot 5,6 (doubles v 7, gets 10) · dealer 7,10
    stack(g, {10, 10, 5, 7, 7, 9, 6, 10, 10});
    Next next = run_bots(g, g.deal());
    ASSERT_EQ(next, Next::Player);
    EXPECT_TRUE(g.your_turn());
    EXPECT_EQ(g.active_seat(), g.you());
    EXPECT_EQ(g.seats()[0].hands[0].cards.size(), 2u);  // the first bot stood

    next = run_bots(g, g.stand());
    EXPECT_EQ(next, Next::Dealer);
    const PlayerHand& last = g.seats()[2].hands[0];
    EXPECT_TRUE(last.doubled);
    EXPECT_EQ(last.cards.size(), 3u);

    Settlement s = finish(g, next);
    EXPECT_EQ(g.seats()[0].hands[0].outcome, Outcome::Push);
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Win);
    EXPECT_EQ(g.seats()[2].hands[0].outcome, Outcome::Win);
    EXPECT_EQ(s.wagered, 50);  // only your money counts
    EXPECT_EQ(s.returned, 100);
    EXPECT_EQ(g.balance(), 1050);
}

TEST(GameSeats, NaturalsAreSkipped) {
    Game g;
    g.set_players(3);
    // bot A,K · you 10,6 · bot 9,9 · dealer 7,10
    stack(g, {1, 10, 9, 7, 13, 6, 9, 10});
    EXPECT_EQ(g.deal(), Next::Player);
    EXPECT_EQ(g.active_seat(), 1u);  // straight to you
    EXPECT_TRUE(g.your_turn());
}

TEST(GameSeats, DealerPlaysWhileAnyHandStands) {
    Game g;
    g.set_players(2);
    // bot 10,9 · you 10,6 · dealer 10,6; you hit and bust, the dealer still draws
    stack(g, {10, 10, 10, 9, 6, 6, 10, 5});
    run_bots(g, g.deal());
    ASSERT_TRUE(g.your_turn());
    Next next = run_bots(g, g.hit());
    EXPECT_EQ(next, Next::Dealer);
    finish(g, next);
    EXPECT_EQ(g.dealer().size(), 3u);
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Bust);
    EXPECT_EQ(g.seats()[0].hands[0].outcome, Outcome::Lose);  // 19 v 21
}

TEST(GameSeats, NoDealerPlayWhenEveryHandIsDone) {
    Game g;
    g.set_players(2);
    // bot 10,6 v 10 surrenders · you 10,6 hit and bust · dealer 10,7
    stack(g, {10, 10, 10, 6, 6, 7, 10});
    run_bots(g, g.deal());
    ASSERT_TRUE(g.your_turn());
    EXPECT_TRUE(g.seats()[0].hands[0].surrendered);
    EXPECT_EQ(run_bots(g, g.hit()), Next::Settle);
}

TEST(GameSeats, BotSplitsAndPlaysEachHand) {
    Game g;
    g.set_players(2);
    // bot 8,8 v 6 splits: 8,3 doubles (gets 10), 8,10 stands · you 10,9 · dealer 6,10
    stack(g, {8, 10, 6, 8, 9, 10, 3, 10, 10});
    run_bots(g, g.deal());
    ASSERT_TRUE(g.your_turn());
    const Seat& bot = g.seats()[0];
    ASSERT_EQ(bot.hands.size(), 2u);
    EXPECT_TRUE(bot.hands[0].doubled);
    EXPECT_EQ(bot.hands[0].bet, 2 * Game::kBotBet);
    EXPECT_EQ(bot.hands[1].cards.size(), 2u);
    EXPECT_EQ(g.balance(), 950);  // bots never touch your balance
}

TEST(GameSeats, EarlySurrenderLetsEverySeatDecide) {
    Game g;
    g.set_players(3);
    g.set_surrender_rule(SurrenderRule::Early);
    // bot 10,6 · you 10,7 · bot 9,9 · dealer A,K (blackjack)
    stack(g, {10, 10, 9, 1, 6, 7, 9, 13});
    Next next = run_bots(g, g.deal());
    ASSERT_TRUE(g.your_turn());
    EXPECT_TRUE(g.seats()[0].hands[0].surrendered);  // 16 v A: surrender early
    g.take_dealt();
    next = run_bots(g, g.stand());
    EXPECT_TRUE(g.take_dealt().empty());  // nobody drew a card
    EXPECT_EQ(next, Next::Settle);
    g.settle();
    EXPECT_EQ(g.seats()[0].hands[0].outcome, Outcome::Surrender);
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Lose);
    EXPECT_EQ(g.seats()[2].hands[0].outcome, Outcome::Lose);
}

TEST(GameSeats, DealerBlackjackEndsTheRoundForEveryone) {
    Game g;
    g.set_players(3);
    stack(g, {10, 10, 1, 1, 6, 7, 13, 13});  // third seat has blackjack too
    EXPECT_EQ(g.deal(), Next::Settle);
    g.settle();
    EXPECT_EQ(g.seats()[0].hands[0].outcome, Outcome::Lose);
    EXPECT_EQ(g.hands()[0].outcome, Outcome::Lose);
    EXPECT_EQ(g.seats()[2].hands[0].outcome, Outcome::Push);
}

TEST(BasicStrategyMove, FollowsTheChartForTheActiveHand) {
    Game g;
    stack(g, {6, 6, 5, 10, 2});  // 11 v 6, then a 2
    g.deal();
    EXPECT_EQ(basic_strategy_move(g), strategy::Action::Double);
    g.hit();  // 13 v 6
    ASSERT_TRUE(g.your_turn());
    EXPECT_EQ(basic_strategy_move(g), strategy::Action::Stand);
}

}  // namespace
