#include "ui/blackjack_window.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "audio/audio.h"
#include "model/card.h"
#include "ui/table_layout.h"

// ---------------------------------------------------------------- game flow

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
    size_t n = hands_.size();
    double step = card_step(n);
    for (size_t i = 0; i < n; ++i) {
        PlayerHand& h = hands_[i];
        double hc = hand_center(i, n, last_w_);
        double x0 = hc - (kCardW + step * (h.cards.size() - 1)) / 2;
        for (size_t j = 0; j < h.anims.size(); ++j) {
            h.anims[j].fx = x0 + j * step;
            h.anims[j].fy = L.player_y;
        }
    }
}

void BlackjackWindow::change_bet(int delta) {
    int before = bet_;
    // Stepping down from the minimum takes the bet off the table (0);
    // otherwise the bet stays between the minimum and the balance.
    if (delta < 0 && bet_ <= kMinBet)
        bet_ = 0;
    else
        bet_ = std::clamp(bet_ + delta, kMinBet, std::max(kMinBet, balance_));
    if (bet_ != before) audio_.play(Sfx::Chip);
    update_controls();
    redraw();
}

void BlackjackWindow::deal() {
    if (busy_) return;
    if (bet_editing_) commit_bet_input();
    if (bet_ < kMinBet && balance_ >= kMinBet) return;  // no bet on the table
    if (balance_ < kMinBet) {  // out of chips: start over
        balance_ = kStartBalance;
        bet_ = 50;
    }
    bet_ = std::min(bet_, balance_);

    next_slot_ = now() + 0.12;  // let the chips land first
    bool shuffled = shoe_.needs_shuffle();
    if (shuffled) {
        shoe_.refill();
        audio_.play(Sfx::Shuffle);
        next_slot_ = now() + 1.0;
    } else {
        audio_.play(Sfx::Chip);
    }

    fly_chips_.clear();
    payout_end_ = 0;
    payout_bet_sounded_ = payout_bank_sounded_ = true;
    surrender_rule_ = surrender_rule_next_;
    peek_pending_ = false;
    balance_ -= bet_;
    hands_.assign(1, PlayerHand{});
    hands_[0].bet = bet_;
    active_ = 0;
    dealer_.clear();
    dealer_anim_.clear();
    hole_revealed_ = false;
    flip_start_ = -1;
    flip_sounded_ = true;
    anim_end_ = now();

    deal_to(hands_[0].cards, hands_[0].anims);
    deal_to(dealer_, dealer_anim_);
    deal_to(hands_[0].cards, hands_[0].anims);
    deal_to(dealer_, dealer_anim_);  // hole card, face down

    phase_ = Phase::PlayerTurn;
    busy_ = true;
    message_ = shuffled ? "Shuffling…" : "Dealing…";
    update_controls();
    redraw();

    after_anims([this] {
        bool player_bj = is_blackjack(hands_[0].cards);
        bool dealer_bj = is_blackjack(dealer_);
        // Early surrender: with an ace or ten showing, the dealer doesn't
        // check for blackjack until the player has had a chance to surrender.
        if (dealer_bj && !player_bj && surrender_rule_ == SurrenderRule::Early) {
            peek_pending_ = true;
            await_player();
            return;
        }
        if (player_bj || dealer_bj) {
            reveal_hole();
            after_anims([this] { settle(); });
            return;
        }
        await_player();
    });
}

// Early surrender only: the dealer checks for blackjack once the player
// acts (other than surrendering). Returns true if that ended the round.
bool BlackjackWindow::resolve_peek() {
    if (!peek_pending_) return false;
    peek_pending_ = false;
    if (!is_blackjack(dealer_)) return false;
    busy_ = true;
    update_controls();
    reveal_hole();
    after_anims([this] { settle(); });
    return true;
}

bool BlackjackWindow::can_surrender() const {
    return surrender_rule_ != SurrenderRule::Off && hands_.size() == 1 &&
           hands_[0].cards.size() == 2 && !hands_[0].doubled;
}

// Give up the hand: half the bet comes back, the other half goes to the dealer.
void BlackjackWindow::surrender() {
    if (phase_ != Phase::PlayerTurn || busy_ || !can_surrender()) return;
    peek_pending_ = false;  // surrendering before the peek is the point of early surrender
    hands_[0].surrendered = true;
    busy_ = true;
    update_controls();
    reveal_hole();
    after_anims([this] { settle(); });
}

// Hand control back to the player for the active hand.
void BlackjackWindow::await_player() {
    busy_ = false;
    message_.clear();  // no prompt needed; the buttons show what's available
    update_controls();
}

// After a card lands on the active hand: stop on bust or 21, else keep going.
void BlackjackWindow::after_player_card() {
    int total = evaluate(hands_[active_].cards).total;
    if (total >= 21)
        finish_hand();
    else
        await_player();
}

void BlackjackWindow::hit() {
    if (phase_ != Phase::PlayerTurn || busy_) return;
    if (resolve_peek()) return;
    busy_ = true;
    update_controls();
    deal_to(hands_[active_].cards, hands_[active_].anims);
    after_anims([this] { after_player_card(); });
}

void BlackjackWindow::stand() {
    if (phase_ != Phase::PlayerTurn || busy_) return;
    if (resolve_peek()) return;
    finish_hand();
}

bool BlackjackWindow::can_double() const {
    const PlayerHand& h = hands_[active_];
    return h.cards.size() == 2 && !h.split_aces && balance_ >= h.bet;
}

bool BlackjackWindow::can_split() const {
    if (hands_.empty() || hands_.size() >= kMaxHands) return false;
    const PlayerHand& h = hands_[active_];
    return h.cards.size() == 2 && !h.split_aces && balance_ >= h.bet &&
           std::min(h.cards[0].rank, 10) == std::min(h.cards[1].rank, 10);
}

void BlackjackWindow::double_down() {
    if (phase_ != Phase::PlayerTurn || busy_ || !can_double()) return;
    if (resolve_peek()) return;
    PlayerHand& h = hands_[active_];
    balance_ -= h.bet;
    h.bet *= 2;
    h.doubled = true;
    audio_.play(Sfx::Chip);
    busy_ = true;
    update_controls();
    next_slot_ = std::max(next_slot_, now() + 0.15);
    deal_to(h.cards, h.anims);
    after_anims([this] { finish_hand(); });  // a doubled hand gets exactly one card
}

// Split the active pair into two hands. The second card slides over to start
// the new hand (other hands slide aside to make room), then the active hand
// gets its second card. The new hand gets its second card when it's played.
void BlackjackWindow::split() {
    if (phase_ != Phase::PlayerTurn || busy_ || !can_split()) return;
    if (resolve_peek()) return;
    remember_card_positions();

    PlayerHand& h = hands_[active_];
    bool aces = h.cards[0].rank == 1;
    PlayerHand nh;
    nh.bet = h.bet;
    nh.split_aces = aces;
    nh.cards.push_back(h.cards[1]);
    nh.anims.push_back(h.anims[1]);
    h.cards.pop_back();
    h.anims.pop_back();
    h.split_aces = aces;
    balance_ -= nh.bet;
    hands_.insert(hands_.begin() + active_ + 1, nh);

    audio_.play(Sfx::Chip);
    double t = now();
    for (PlayerHand& ph : hands_)
        for (CardAnim& a : ph.anims) a.move_start = t;
    anim_end_ = std::max(anim_end_, t + kSlide);
    next_slot_ = std::max(next_slot_, t + kSlide * 0.6);
    ensure_ticking();

    busy_ = true;
    message_ = "Splitting…";
    update_controls();
    redraw();
    deal_to(hands_[active_].cards, hands_[active_].anims);
    after_anims([this] {
        if (hands_[active_].split_aces)
            finish_hand();  // split aces get one card each
        else
            after_player_card();
    });
}

// The active hand is done: move on to the next split hand, or to the dealer.
void BlackjackWindow::finish_hand() {
    ++active_;
    if (active_ < hands_.size()) {
        // This hand came from a split and still needs its second card.
        busy_ = true;
        message_ = "Hand " + std::to_string(active_ + 1) + " of " + std::to_string(hands_.size());
        update_controls();
        redraw();
        next_slot_ = std::max(next_slot_, now() + 0.15);
        deal_to(hands_[active_].cards, hands_[active_].anims);
        after_anims([this] {
            if (hands_[active_].split_aces)
                finish_hand();
            else
                after_player_card();
        });
        return;
    }
    active_ = hands_.size() - 1;
    bool all_bust = std::all_of(hands_.begin(), hands_.end(), [](const PlayerHand& h) {
        return evaluate(h.cards).total > 21;
    });
    if (all_bust) {
        busy_ = true;
        update_controls();
        reveal_hole();
        after_anims([this] { settle(); });
    } else {
        start_dealer_turn();
    }
}

void BlackjackWindow::start_dealer_turn() {
    phase_ = Phase::DealerTurn;
    busy_ = true;
    message_ = "Dealer's turn…";
    update_controls();
    redraw();
    reveal_hole();
    after_anims([this] { dealer_step(); });
}

// The dealer draws one card at a time, waiting for each to land.
void BlackjackWindow::dealer_step() {
    if (evaluate(dealer_).total < 17) {
        next_slot_ = std::max(next_slot_, now() + 0.22);  // a beat between draws
        deal_to(dealer_, dealer_anim_);
        after_anims([this] { dealer_step(); });
        return;
    }
    settle();
}

int BlackjackWindow::total_wager() const {
    int sum = 0;
    for (const PlayerHand& h : hands_) sum += h.bet;
    return sum;
}

void BlackjackWindow::settle() {
    int d = evaluate(dealer_).total;
    bool dbj = is_blackjack(dealer_);
    bool split_round = hands_.size() > 1;
    int wagered = total_wager();
    int returned = 0;  // paid back to the balance, stakes included
    bool player_bj = false;

    int stake_back = 0;  // stakes of hands that won or pushed
    for (PlayerHand& h : hands_) {
        if (h.surrendered) {  // half the stake back, half to the dealer
            h.result = "SURRENDER";
            returned += h.bet / 2;
            stake_back += h.bet / 2;
            continue;
        }
        int before = returned;
        int p = evaluate(h.cards).total;
        bool pbj = !split_round && is_blackjack(h.cards);  // 21 after a split isn't blackjack
        if (pbj && dbj) {
            h.result = "PUSH";
            returned += h.bet;
        } else if (pbj) {
            h.result = "BLACKJACK";
            returned += h.bet + h.bet * 3 / 2;
            player_bj = true;
        } else if (dbj) {
            h.result = "LOSE";
        } else if (p > 21) {
            h.result = "BUST";
        } else if (d > 21 || p > d) {
            h.result = "WIN";
            returned += h.bet * 2;
        } else if (p < d) {
            h.result = "LOSE";
        } else {
            h.result = "PUSH";
            returned += h.bet;
        }
        if (returned > before) stake_back += h.bet;
    }
    balance_ += returned;
    start_payout(stake_back, wagered - stake_back, returned - stake_back);
    int net = returned - wagered;

    if (!split_round) {
        const PlayerHand& h = hands_[0];
        if (h.result == "SURRENDER")
            message_ = "Surrendered";
        else if (h.result == "BLACKJACK")
            message_ = "Blackjack!";
        else if (h.result == "PUSH")
            message_ = dbj ? "Both have Blackjack — push" : "Push";
        else if (dbj)
            message_ = "Dealer has Blackjack";
        else if (h.result == "BUST")
            message_ = "Bust!";
        else if (h.result == "WIN")
            message_ = d > 21 ? "Dealer busts — you win" : "You win";
        else
            message_ = "Dealer wins";
    } else {
        int wins = 0;
        for (const PlayerHand& h : hands_) wins += h.result == "WIN";
        std::string dealer = d > 21 ? "Dealer busts" : "Dealer has " + std::to_string(d);
        message_ = dealer + " — won " + std::to_string(wins) + " of " +
                   std::to_string(hands_.size()) + " hands";
    }

    // Winning coins play when the chips reach the balance (see on_tick).
    if (player_bj)
        audio_.play(Sfx::Blackjack);
    else if (net < 0)
        audio_.play(Sfx::Lose);
    else if (net == 0 && returned == stake_back)
        audio_.play(Sfx::Push);

    if (balance_ < kMinBet) message_ += "   ·   Out of chips! Deal to restart with $1000";
    bet_ = std::clamp(bet_, kMinBet, std::max(kMinBet, balance_));

    phase_ = Phase::RoundOver;
    busy_ = false;
    update_controls();
    redraw();
}

// Between rounds, when the bet can be changed.
bool BlackjackWindow::betting_open() const {
    return !busy_ && (phase_ == Phase::Betting || phase_ == Phase::RoundOver);
}

void BlackjackWindow::update_controls() {
    bool betting = betting_open();
    bool playing = !busy_ && phase_ == Phase::PlayerTurn && active_ < hands_.size();
    bet_down_.set_sensitive(betting && bet_ > 0);
    bet_up_.set_sensitive(betting && bet_ + kMinBet <= balance_);
    deal_btn_.set_sensitive(betting && (bet_ >= kMinBet || balance_ < kMinBet));
    deal_btn_.set_label(balance_ < kMinBet ? "Restart" : "Deal");
    hit_btn_.set_sensitive(playing);
    stand_btn_.set_sensitive(playing);
    double_btn_.set_sensitive(playing && can_double());
    split_btn_.set_sensitive(playing && can_split());
    surrender_btn_.set_sensitive(playing && can_surrender());
    reset_btn_.set_sensitive(betting && balance_ != kStartBalance);
    if (betting) deal_btn_.grab_focus();
}
