#include "ui/blackjack_window.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "audio/audio.h"
#include "model/card.h"
#include "model/game.h"
#include "model/strategy.h"
#include "ui/table_layout.h"

// ---------------------------------------------------------------- game flow
//
// The rules are in Game. Here each move is passed on to it, the cards it
// dealt are animated, and once they've landed the round carries on with
// whatever the game said comes next (play).

void BlackjackWindow::redraw() { cards_.queue_draw(); }

// Horizontal centre of player hand i out of n, spread across the table.
double BlackjackWindow::hand_center(size_t i, size_t n, int width) const {
    double spacing = std::min(250.0, (width - 120.0) / n);
    return width / 2.0 + (static_cast<double>(i) - (n - 1) / 2.0) * spacing;
}

// Cards in a hand fan out by this much; tighter when there are many hands.
double BlackjackWindow::card_step(size_t n_hands) { return n_hands <= 2 ? 36 : 26; }

// Record where every player card is drawn right now, so a re-arrangement
// (splitting) can glide them to their new spots.
void BlackjackWindow::remember_card_positions() {
    const TableLayout L = table_layout(last_w_, last_h_, kCardH);
    const std::vector<PlayerHand>& hands = game_.hands();
    size_t n = hands.size();
    double step = card_step(n);
    for (size_t i = 0; i < n; ++i) {
        double hc = hand_center(i, n, last_w_);
        double x0 = hc - (kCardW + step * (hands[i].cards.size() - 1)) / 2;
        std::vector<CardAnim>& anims = hand_anims_[i];
        for (size_t j = 0; j < anims.size(); ++j) {
            anims[j].fx = x0 + j * step;
            anims[j].fy = L.player_y;
        }
    }
}

void BlackjackWindow::change_bet(int delta) {
    if (game_.change_bet(delta)) audio_.play(Sfx::Chip);
    update_controls();
    redraw();
}

void BlackjackWindow::deal() {
    if (busy_) return;
    if (bet_editing_) commit_bet_input();
    if (game_.out_of_chips()) {  // "Restart": back to $1000, then place a bet as usual
        reset_balance();
        return;
    }
    if (!game_.can_deal()) return;  // no bet on the table

    bool shuffled = game_.shoe().needs_shuffle();
    Next next = game_.deal();
    audio_.play(shuffled ? Sfx::Shuffle : Sfx::Chip);
    next_slot_ = now() + (shuffled ? 1.0 : 0.12);  // let the chips land first

    fly_chips_.clear();
    payout_end_ = 0;
    payout_bet_sounded_ = payout_bank_sounded_ = true;
    hand_anims_.assign(1, {});
    dealer_anim_.clear();
    hole_revealed_ = false;
    flip_start_ = -1;
    flip_sounded_ = true;
    anim_end_ = now();
    animate_dealt();

    message_ = shuffled ? "Shuffling…" : "Dealing…";
    play(next);
}

bool BlackjackWindow::can_act() const { return !busy_ && game_.phase() == Phase::PlayerTurn; }

// Every move first lets the dealer peek (early surrender only): if the dealer
// has blackjack, the round ends without the move being made.

void BlackjackWindow::hit() {
    if (!can_act()) return;
    record_decision(strategy::Action::Hit);
    if (game_.resolve_peek()) {
        play(Next::Settle);
        return;
    }
    Next next = game_.hit();
    animate_dealt();
    play(next);
}

void BlackjackWindow::stand() {
    if (!can_act()) return;
    record_decision(strategy::Action::Stand);
    if (game_.resolve_peek()) {
        play(Next::Settle);
        return;
    }
    play(game_.stand());
}

void BlackjackWindow::double_down() {
    if (!can_act() || !game_.can_double()) return;
    record_decision(strategy::Action::Double);
    if (game_.resolve_peek()) {
        play(Next::Settle);
        return;
    }
    Next next = game_.double_down();
    audio_.play(Sfx::Chip);
    next_slot_ = std::max(next_slot_, now() + 0.15);
    animate_dealt();
    play(next);
}

// The pair's second card slides over to start the new hand (other hands slide
// aside to make room), then the active hand gets its second card.
void BlackjackWindow::split() {
    if (!can_act() || !game_.can_split()) return;
    record_decision(strategy::Action::Split);
    if (game_.resolve_peek()) {
        play(Next::Settle);
        return;
    }
    remember_card_positions();
    size_t a = game_.active();
    Next next = game_.split();
    CardAnim moved = hand_anims_[a].back();
    hand_anims_[a].pop_back();
    hand_anims_.insert(hand_anims_.begin() + a + 1, std::vector<CardAnim>{moved});

    audio_.play(Sfx::Chip);
    double t = now();
    for (std::vector<CardAnim>& anims : hand_anims_)
        for (CardAnim& c : anims) c.move_start = t;
    anim_end_ = std::max(anim_end_, t + kSlide);
    next_slot_ = std::max(next_slot_, t + kSlide * 0.6);
    ensure_ticking();

    message_ = "Splitting…";
    animate_dealt();
    play(next);
}

void BlackjackWindow::surrender() {
    if (!can_act() || !game_.can_surrender()) return;
    record_decision(strategy::Action::Surrender);
    play(game_.surrender());
}

void BlackjackWindow::play(Next next) {
    busy_ = true;
    update_controls();
    redraw();
    when_landed([this, next] {
        switch (next) {
            case Next::Player: await_player(); break;
            case Next::NextHand: next_hand(); break;
            case Next::Dealer: start_dealer_turn(); break;
            case Next::Settle:
                reveal_hole();
                after_anims([this] { settle(); });
                break;
        }
    });
}

// Hand control back to the player for the active hand.
void BlackjackWindow::await_player() {
    busy_ = false;
    message_.clear();  // no prompt needed; the buttons show what's available
    update_controls();
}

// The active hand is done: move on to the next split hand, or to the dealer.
void BlackjackWindow::next_hand() {
    size_t n = game_.hands().size();
    if (game_.active() + 1 < n) {  // this hand came from a split and needs its second card
        message_ = "Hand " + std::to_string(game_.active() + 2) + " of " + std::to_string(n);
        next_slot_ = std::max(next_slot_, now() + 0.15);
    }
    Next next = game_.next_hand();
    animate_dealt();
    play(next);
}

void BlackjackWindow::start_dealer_turn() {
    message_ = "Dealer's turn…";
    update_controls();
    redraw();
    reveal_hole();
    after_anims([this] { dealer_step(); });
}

// The dealer draws one card at a time, waiting for each to land.
void BlackjackWindow::dealer_step() {
    if (game_.dealer_must_draw()) {
        next_slot_ = std::max(next_slot_, now() + 0.22);  // a beat between draws
        game_.dealer_draw();
        animate_dealt();
        after_anims([this] { dealer_step(); });
        return;
    }
    settle();
}

void BlackjackWindow::settle() {
    Settlement s = game_.settle();
    const std::vector<PlayerHand>& hands = game_.hands();
    int d = evaluate(game_.dealer()).total;
    bool dbj = is_blackjack(game_.dealer());
    start_payout(s.stake_back, s.wagered - s.stake_back, s.returned - s.stake_back);
    int net = s.returned - s.wagered;
    bool player_bj = std::any_of(hands.begin(), hands.end(), [](const PlayerHand& h) {
        return h.outcome == Outcome::Blackjack;
    });

    if (hands.size() == 1) {
        switch (hands[0].outcome) {
            case Outcome::Surrender: message_ = "Surrendered"; break;
            case Outcome::Blackjack: message_ = "Blackjack!"; break;
            case Outcome::Push: message_ = dbj ? "Both have Blackjack — push" : "Push"; break;
            case Outcome::Bust: message_ = "Bust!"; break;
            case Outcome::Win: message_ = d > 21 ? "Dealer busts — you win" : "You win"; break;
            default: message_ = dbj ? "Dealer has Blackjack" : "Dealer wins"; break;
        }
    } else {
        int wins = 0;
        for (const PlayerHand& h : hands) wins += h.outcome == Outcome::Win;
        std::string dealer = d > 21 ? "Dealer busts" : "Dealer has " + std::to_string(d);
        message_ = dealer + " — won " + std::to_string(wins) + " of " +
                   std::to_string(hands.size()) + " hands";
    }

    // Winning coins play when the chips reach the balance (see on_tick).
    if (player_bj)
        audio_.play(Sfx::Blackjack);
    else if (net < 0)
        audio_.play(Sfx::Lose);
    else if (net == 0 && s.returned == s.stake_back)
        audio_.play(Sfx::Push);

    if (game_.out_of_chips()) message_ += "   ·   Out of chips! Press Enter to restart with $1000";

    busy_ = false;
    update_controls();
    redraw();
}

// Between rounds, when the bet can be changed.
bool BlackjackWindow::betting_open() const {
    Phase p = game_.phase();
    return !busy_ && (p == Phase::Betting || p == Phase::RoundOver);
}

void BlackjackWindow::update_controls() {
    bool betting = betting_open();
    bool playing = can_act();
    bet_down_.set_sensitive(betting && game_.bet() > 0);
    bet_up_.set_sensitive(betting && game_.bet() + Game::kMinBet <= game_.balance());
    deal_btn_.set_sensitive(betting && (game_.can_deal() || game_.out_of_chips()));
    deal_btn_.set_label(game_.out_of_chips() ? "Restart" : "Deal");
    hit_btn_.set_sensitive(playing);
    stand_btn_.set_sensitive(playing);
    double_btn_.set_sensitive(playing && game_.can_double());
    split_btn_.set_sensitive(playing && game_.can_split());
    surrender_btn_.set_sensitive(playing && game_.can_surrender());
    reset_btn_.set_sensitive(betting && game_.balance() != Game::kStartBalance);
    if (betting) deal_btn_.grab_focus();
}
