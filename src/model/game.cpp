#include "model/game.h"

#include <algorithm>
#include <utility>

Game::Game(int decks) : shoe_(decks) {}

// ---------------------------------------------------------------- betting

bool Game::change_bet(int delta) {
    if (!betting()) return false;
    int before = bet_;
    if (delta < 0 && bet_ <= kMinBet)
        bet_ = 0;
    else
        bet_ = std::clamp(bet_ + delta, kMinBet, std::max(kMinBet, balance_));
    return bet_ != before;
}

void Game::set_bet(long amount) {
    if (!betting()) return;
    bet_ = static_cast<int>(std::clamp<long>(amount, kMinBet, std::max(kMinBet, balance_)));
}

void Game::clear_bet() {
    if (betting()) bet_ = 0;
}

void Game::reset_balance() {
    if (!betting()) return;
    balance_ = kStartBalance;
    bet_ = 0;
}

bool Game::can_deal() const { return betting() && (bet_ >= kMinBet || out_of_chips()); }

// ---------------------------------------------------------------- a round

void Game::draw_to(int who) {
    (who == kDealer ? dealer_ : hands_[who].cards).push_back(shoe_.draw());
    dealt_.push_back(who);
}

std::vector<int> Game::take_dealt() { return std::exchange(dealt_, {}); }

Next Game::deal() {
    if (!can_deal()) return next_;
    if (out_of_chips()) {  // start over
        balance_ = kStartBalance;
        bet_ = kDefaultBet;
    }
    bet_ = std::min(bet_, balance_);
    if (shoe_.needs_shuffle()) shoe_.refill();

    rule_ = rule_next_;
    peek_pending_ = false;
    balance_ -= bet_;
    hands_.assign(1, PlayerHand{});
    hands_[0].bet = bet_;
    active_ = 0;
    dealer_.clear();
    dealt_.clear();
    phase_ = Phase::PlayerTurn;

    draw_to(0);
    draw_to(kDealer);
    draw_to(0);
    draw_to(kDealer);  // hole card

    bool player_bj = is_blackjack(hands_[0].cards);
    bool dealer_bj = is_blackjack(dealer_);
    // Early surrender: the dealer doesn't check for blackjack until the
    // player has had a chance to surrender.
    if (dealer_bj && !player_bj && rule_ == SurrenderRule::Early) {
        peek_pending_ = true;
        return next_ = Next::Player;
    }
    if (player_bj || dealer_bj) return next_ = Next::Settle;
    return next_ = Next::Player;
}

bool Game::resolve_peek() {
    if (!peek_pending_) return false;
    peek_pending_ = false;
    if (!is_blackjack(dealer_)) return false;
    next_ = Next::Settle;
    return true;
}

Next Game::after_card() {
    return next_ = evaluate(hands_[active_].cards).total >= 21 ? Next::NextHand : Next::Player;
}

Next Game::hit() {
    if (!player_can_act()) return next_;
    if (resolve_peek()) return next_;
    draw_to(static_cast<int>(active_));
    return after_card();
}

Next Game::stand() {
    if (!player_can_act()) return next_;
    if (resolve_peek()) return next_;
    return next_ = Next::NextHand;
}

bool Game::can_double() const {
    if (!player_can_act()) return false;
    const PlayerHand& h = hands_[active_];
    return h.cards.size() == 2 && !h.split_aces && balance_ >= h.bet;
}

Next Game::double_down() {
    if (!can_double()) return next_;
    if (resolve_peek()) return next_;
    PlayerHand& h = hands_[active_];
    balance_ -= h.bet;
    h.bet *= 2;
    h.doubled = true;
    draw_to(static_cast<int>(active_));
    return next_ = Next::NextHand;  // a doubled hand gets exactly one card
}

bool Game::can_split() const {
    if (!player_can_act() || hands_.size() >= kMaxHands) return false;
    const PlayerHand& h = hands_[active_];
    return h.cards.size() == 2 && !h.split_aces && balance_ >= h.bet &&
           std::min(h.cards[0].rank, 10) == std::min(h.cards[1].rank, 10);
}

// The pair's second card starts a new hand just after the active one, and the
// active hand gets its second card. The new hand gets its second card when
// it's played (next_hand).
Next Game::split() {
    if (!can_split()) return next_;
    if (resolve_peek()) return next_;
    PlayerHand& h = hands_[active_];
    bool aces = h.cards[0].rank == 1;
    PlayerHand nh;
    nh.bet = h.bet;
    nh.split_aces = aces;
    nh.cards.push_back(h.cards[1]);
    h.cards.pop_back();
    h.split_aces = aces;
    balance_ -= nh.bet;
    hands_.insert(hands_.begin() + active_ + 1, nh);

    draw_to(static_cast<int>(active_));
    if (aces) return next_ = Next::NextHand;  // split aces get one card each
    return after_card();
}

bool Game::can_surrender() const {
    return player_can_act() && rule_ != SurrenderRule::Off && hands_.size() == 1 &&
           hands_[0].cards.size() == 2 && !hands_[0].doubled;
}

// Give up the hand: half the bet comes back, the other half goes to the dealer.
Next Game::surrender() {
    if (!can_surrender()) return next_;
    peek_pending_ = false;  // surrendering before the peek is the point of early surrender
    hands_[0].surrendered = true;
    return next_ = Next::Settle;
}

Next Game::next_hand() {
    if (phase_ != Phase::PlayerTurn || next_ != Next::NextHand) return next_;
    ++active_;
    if (active_ < hands_.size()) {  // a split hand still needs its second card
        draw_to(static_cast<int>(active_));
        if (hands_[active_].split_aces) return next_ = Next::NextHand;
        return after_card();
    }
    active_ = hands_.size() - 1;
    bool all_bust = std::all_of(hands_.begin(), hands_.end(), [](const PlayerHand& h) {
        return evaluate(h.cards).total > 21;
    });
    if (all_bust) return next_ = Next::Settle;
    phase_ = Phase::DealerTurn;
    return next_ = Next::Dealer;
}

bool Game::dealer_must_draw() const {
    return phase_ == Phase::DealerTurn && evaluate(dealer_).total < 17;
}

void Game::dealer_draw() {
    if (dealer_must_draw()) draw_to(kDealer);
}

int Game::total_wager() const {
    int sum = 0;
    for (const PlayerHand& h : hands_) sum += h.bet;
    return sum;
}

Settlement Game::settle() {
    bool ready = next_ == Next::Settle || (next_ == Next::Dealer && !dealer_must_draw());
    if (phase_ == Phase::Betting || phase_ == Phase::RoundOver || !ready) return {};

    int d = evaluate(dealer_).total;
    bool dbj = is_blackjack(dealer_);
    bool split_round = hands_.size() > 1;
    Settlement s;
    s.wagered = total_wager();

    for (PlayerHand& h : hands_) {
        if (h.surrendered) {  // half the stake back, half to the dealer
            h.outcome = Outcome::Surrender;
            s.returned += h.bet / 2;
            s.stake_back += h.bet / 2;
            continue;
        }
        int before = s.returned;
        int p = evaluate(h.cards).total;
        bool pbj = !split_round && is_blackjack(h.cards);  // 21 after a split isn't blackjack
        if (pbj && dbj) {
            h.outcome = Outcome::Push;
            s.returned += h.bet;
        } else if (pbj) {
            h.outcome = Outcome::Blackjack;
            s.returned += h.bet + h.bet * 3 / 2;
        } else if (dbj) {
            h.outcome = Outcome::Lose;
        } else if (p > 21) {
            h.outcome = Outcome::Bust;
        } else if (d > 21 || p > d) {
            h.outcome = Outcome::Win;
            s.returned += h.bet * 2;
        } else if (p < d) {
            h.outcome = Outcome::Lose;
        } else {
            h.outcome = Outcome::Push;
            s.returned += h.bet;
        }
        if (s.returned > before) s.stake_back += h.bet;
    }
    balance_ += s.returned;
    bet_ = std::clamp(bet_, kMinBet, std::max(kMinBet, balance_));
    phase_ = Phase::RoundOver;
    next_ = Next::Player;
    return s;
}
