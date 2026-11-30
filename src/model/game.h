#pragma once
// The rules of the game, with no UI: the bankroll and bet, the player's hands,
// the dealer's hand and what each move does.
//
// Rules: 6-deck shoe, dealer stands on all 17s, blackjack pays 3:2, double on
// any first two cards (also after a split), split up to 4 hands, split aces
// get one card each, surrender off / late / early.
//
// The game never waits. Each move changes the state at once and says what
// comes next (`Next`); the UI animates the cards that were dealt (take_dealt)
// and then makes the next call. The tests play rounds straight through.

#include <cstddef>
#include <vector>

#include "model/card.h"
#include "model/shoe.h"

enum class Phase { Betting, PlayerTurn, DealerTurn, RoundOver };

enum class SurrenderRule { Off, Late, Early };

enum class Outcome { Pending, Win, Lose, Push, Bust, Blackjack, Surrender };

// What happens after a move.
enum class Next {
    Player,    // the player acts on the active hand
    NextHand,  // the active hand is finished: call next_hand()
    Dealer,    // every hand is finished: the dealer draws (dealer_must_draw / dealer_draw)
    Settle,    // the round is decided: call settle()
};

struct PlayerHand {
    Hand cards;
    int bet = 0;
    bool doubled = false;
    bool split_aces = false;  // split aces get one card and can't be re-split
    bool surrendered = false;
    Outcome outcome = Outcome::Pending;
};

struct Settlement {
    int wagered = 0;     // total staked this round, after doubles and splits
    int returned = 0;    // paid back to the balance, stakes included
    int stake_back = 0;  // stakes of hands that won or pushed (half, for a surrender)
};

class Game {
public:
    static constexpr int kStartBalance = 1000;
    static constexpr int kMinBet = 10;
    static constexpr int kDefaultBet = 50;
    static constexpr size_t kMaxHands = 4;
    static constexpr int kDealer = -1;  // in take_dealt(): a card went to the dealer

    explicit Game(int decks = 6);

    // ---- betting, between rounds
    int balance() const { return balance_; }
    int bet() const { return bet_; }  // the bet for the next round; 0 = none
    bool out_of_chips() const { return balance_ < kMinBet; }
    // Steps the bet, kept between the minimum and the balance. Stepping down
    // from the minimum takes the bet off the table. Returns true if it changed.
    bool change_bet(int delta);
    void set_bet(long amount);  // clamped to [kMinBet, balance]
    void clear_bet();
    void reset_balance();  // back to kStartBalance, with no bet
    // A bet is placed, or the player is out of chips (dealing then restarts
    // with kStartBalance).
    bool can_deal() const;

    // ---- a round. Moves that aren't allowed right now do nothing.
    Next deal();
    Next hit();
    Next stand();
    Next double_down();
    Next split();
    Next surrender();
    Next next_hand();  // after NextHand: move on to the next split hand, or the dealer
    bool dealer_must_draw() const;
    void dealer_draw();
    Settlement settle();  // after Settle, or once the dealer is done drawing

    // Early surrender only: with an ace or ten up, the dealer checks for
    // blackjack once the player acts (other than surrendering). Returns true
    // if the dealer has it, which ends the round (Settle). The moves above do
    // this themselves; call it first to tell a peek from the move's own result.
    bool resolve_peek();

    bool can_double() const;
    bool can_split() const;
    bool can_surrender() const;

    // ---- state
    Phase phase() const { return phase_; }
    const std::vector<PlayerHand>& hands() const { return hands_; }  // more than one after splitting
    size_t active() const { return active_; }  // hand being played
    const Hand& dealer() const { return dealer_; }
    int total_wager() const;
    const Shoe& shoe() const { return shoe_; }
    Shoe& shoe() { return shoe_; }

    SurrenderRule surrender_rule() const { return rule_; }  // in force this round
    SurrenderRule next_surrender_rule() const { return rule_next_; }
    void set_surrender_rule(SurrenderRule rule) { rule_next_ = rule; }  // from the next deal

    // Where each card dealt since the last call went, in order: a hand index
    // or kDealer.
    std::vector<int> take_dealt();

private:
    bool betting() const { return phase_ == Phase::Betting || phase_ == Phase::RoundOver; }
    bool player_can_act() const { return phase_ == Phase::PlayerTurn && next_ == Next::Player; }
    void draw_to(int who);
    Next after_card();  // the active hand stops at 21 or more

    Shoe shoe_;
    int balance_ = kStartBalance;
    int bet_ = kDefaultBet;
    Phase phase_ = Phase::Betting;
    Next next_ = Next::Player;  // what the last move said comes next
    std::vector<PlayerHand> hands_;
    size_t active_ = 0;
    Hand dealer_;
    SurrenderRule rule_ = SurrenderRule::Late;
    SurrenderRule rule_next_ = SurrenderRule::Late;
    bool peek_pending_ = false;  // the dealer hasn't checked for blackjack yet
    std::vector<int> dealt_;
};
