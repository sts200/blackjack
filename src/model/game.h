#pragma once
// The rules of the game, with no UI: the bankroll and bet, the seats at the
// table and their hands, the dealer's hand and what each move does.
//
// Rules: 6-deck shoe, dealer stands on all 17s, blackjack pays 3:2, double on
// any first two cards (also after a split), split up to 4 hands, split aces
// get one card each, surrender off / late / early.
//
// Up to 7 players: you, and bots who bet the minimum with unlimited money.
// You sit in the middle seat; bots take the seats nearest you, alternating
// sides. Play goes seat by seat from the dealer's left. The game doesn't
// choose the bots' moves (see model/bot.h): whoever's turn it is, the moves
// below act on the active seat's active hand.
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
    Player,    // a player acts on the active hand (see your_turn / bot_turn)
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

struct Seat {
    bool bot = false;
    int position = 3;  // 0–6 around the table; 0 is at the dealer's left and plays first
    std::vector<PlayerHand> hands;  // more than one after splitting
};

struct Settlement {  // your seat's money; bots have no bankroll
    int wagered = 0;     // total staked this round, after doubles and splits
    int returned = 0;    // paid back to the balance, stakes included
    int stake_back = 0;  // stakes of hands that won or pushed (half, for a surrender)
};

class Game {
public:
    static constexpr int kStartBalance = 1000;
    static constexpr int kMinBet = 10;
    static constexpr int kDefaultBet = 50;
    static constexpr int kBotBet = kMinBet;
    static constexpr size_t kMaxHands = 4;  // per seat
    static constexpr int kMaxPlayers = 7;   // seats at the table, you included
    static constexpr int kYourPosition = 3;
    static constexpr int kDealer = -1;  // in take_dealt(): a card went to the dealer

    explicit Game(int decks = 6);

    // ---- players
    int players() const { return static_cast<int>(seats_.size()); }  // this round
    int next_players() const { return players_next_; }
    void set_players(int n);  // 1 (just you) to kMaxPlayers, from the next deal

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
    // A bet the balance covers is placed. Once out of chips, reset_balance()
    // to play on.
    bool can_deal() const;

    // ---- a round. Moves act on the active seat's active hand; moves that
    // aren't allowed right now do nothing.
    Next deal();
    Next hit();
    Next stand();
    Next double_down();
    Next split();
    Next surrender();
    // After NextHand: on to the seat's next split hand, the next seat, or the dealer.
    Next next_hand();
    bool dealer_must_draw() const;
    void dealer_draw();
    Settlement settle();  // after Settle, or once the dealer is done drawing

    bool can_double() const;
    bool can_split() const;
    bool can_surrender() const;

    // ---- state
    Phase phase() const { return phase_; }
    const std::vector<Seat>& seats() const { return seats_; }  // in playing order
    size_t you() const { return you_; }                         // your seat in seats()
    const std::vector<PlayerHand>& hands() const { return seats_[you_].hands; }  // yours
    size_t active_seat() const { return active_seat_; }
    size_t active() const { return active_; }  // hand being played, within the active seat
    const PlayerHand& active_hand() const { return seats_[active_seat_].hands[active_]; }
    bool your_turn() const { return player_can_act() && active_seat_ == you_; }
    bool bot_turn() const { return player_can_act() && seats_[active_seat_].bot; }
    const Hand& dealer() const { return dealer_; }
    int total_wager() const;    // your stake this round
    int cards_on_table() const;  // dealt this round, every seat and the dealer
    const Shoe& shoe() const { return shoe_; }
    Shoe& shoe() { return shoe_; }

    SurrenderRule surrender_rule() const { return rule_; }  // in force this round
    SurrenderRule next_surrender_rule() const { return rule_next_; }
    void set_surrender_rule(SurrenderRule rule) { rule_next_ = rule; }  // from the next deal

    // Where each card dealt since the last call went, in order.
    struct Dealt {
        int seat;  // index in seats(), or kDealer
        int hand;
    };
    std::vector<Dealt> take_dealt();

private:
    bool betting() const { return phase_ == Phase::Betting || phase_ == Phase::RoundOver; }
    bool player_can_act() const { return phase_ == Phase::PlayerTurn && next_ == Next::Player; }
    PlayerHand& hand() { return seats_[active_seat_].hands[active_]; }
    void draw_to(int seat, int hand);
    Next after_card();           // the active hand stops at 21 or more
    Next seat_from(size_t seat);  // the first seat from here that still has to play
    Next end_of_turns();          // every seat has played: dealer or settle
    bool natural(const Seat& seat) const;

    Shoe shoe_;
    int balance_ = kStartBalance;
    int bet_ = kDefaultBet;
    int players_next_ = 1;
    Phase phase_ = Phase::Betting;
    Next next_ = Next::Player;  // what the last move said comes next
    std::vector<Seat> seats_;
    size_t you_ = 0;
    size_t active_seat_ = 0;
    size_t active_ = 0;
    Hand dealer_;
    SurrenderRule rule_ = SurrenderRule::Late;
    SurrenderRule rule_next_ = SurrenderRule::Late;
    // Early surrender with the dealer holding blackjack: the dealer hasn't
    // checked yet, so every seat gets to surrender; any other move just ends
    // that seat's turn, and the round is settled once all seats have played.
    bool peek_pending_ = false;
    std::vector<Dealt> dealt_;
};
