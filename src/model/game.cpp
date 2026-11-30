#include "model/game.h"

#include <algorithm>
#include <utility>

Game::Game(int decks) : shoe_(decks) {
    seats_.push_back(Seat{false, kYourPosition, {}});
}

// ---------------------------------------------------------------- players

void Game::set_players(int n) { players_next_ = std::clamp(n, 1, kMaxPlayers); }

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

bool Game::can_deal() const { return betting() && bet_ >= kMinBet && bet_ <= balance_; }

// ---------------------------------------------------------------- a round

void Game::draw_to(int seat, int hand) {
    Card c = shoe_.draw();
    if (seat == kDealer)
        dealer_.push_back(c);
    else
        seats_[seat].hands[hand].cards.push_back(c);
    dealt_.push_back({seat, hand});
}

std::vector<Game::Dealt> Game::take_dealt() { return std::exchange(dealt_, {}); }

// A two-card 21 on an unsplit hand: nothing to play.
bool Game::natural(const Seat& seat) const {
    return seat.hands.size() == 1 && is_blackjack(seat.hands[0].cards);
}

Next Game::deal() {
    if (!can_deal()) return next_;
    if (shoe_.needs_shuffle()) shoe_.refill();

    // You in the middle; bots in the seats nearest you, alternating sides.
    static const int kFillOrder[kMaxPlayers] = {kYourPosition, 2, 4, 1, 5, 0, 6};
    std::vector<int> positions(kFillOrder, kFillOrder + players_next_);
    std::sort(positions.begin(), positions.end());
    seats_.clear();
    for (int p : positions) {
        Seat s;
        s.bot = p != kYourPosition;
        s.position = p;
        s.hands.assign(1, PlayerHand{});
        s.hands[0].bet = s.bot ? kBotBet : bet_;
        if (!s.bot) you_ = seats_.size();
        seats_.push_back(s);
    }

    rule_ = rule_next_;
    peek_pending_ = false;
    balance_ -= bet_;
    dealer_.clear();
    dealt_.clear();
    phase_ = Phase::PlayerTurn;

    for (int round = 0; round < 2; ++round) {  // a card each, then the dealer; twice
        for (size_t s = 0; s < seats_.size(); ++s) draw_to(static_cast<int>(s), 0);
        draw_to(kDealer, 0);  // the second one is the hole card
    }

    if (is_blackjack(dealer_)) {
        // The dealer checks for blackjack at once, unless early surrender lets
        // everyone surrender first.
        if (rule_ != SurrenderRule::Early) return next_ = Next::Settle;
        peek_pending_ = true;
    }
    return seat_from(0);
}

Next Game::seat_from(size_t seat) {
    for (active_seat_ = seat; active_seat_ < seats_.size(); ++active_seat_)
        if (!natural(seats_[active_seat_])) {
            active_ = 0;
            return next_ = Next::Player;
        }
    return end_of_turns();
}

Next Game::end_of_turns() {
    active_seat_ = seats_.size() - 1;
    active_ = seats_[active_seat_].hands.size() - 1;
    if (peek_pending_) return next_ = Next::Settle;  // the dealer turns up blackjack
    // The dealer only plays if some hand still stands against it.
    for (const Seat& s : seats_)
        for (const PlayerHand& h : s.hands)
            if (!h.surrendered && evaluate(h.cards).total <= 21 && !natural(s)) {
                phase_ = Phase::DealerTurn;
                return next_ = Next::Dealer;
            }
    return next_ = Next::Settle;
}

Next Game::after_card() {
    return next_ = evaluate(hand().cards).total >= 21 ? Next::NextHand : Next::Player;
}

Next Game::hit() {
    if (!player_can_act()) return next_;
    if (peek_pending_) return next_ = Next::NextHand;  // only surrendering helps now
    draw_to(static_cast<int>(active_seat_), static_cast<int>(active_));
    return after_card();
}

Next Game::stand() {
    if (!player_can_act()) return next_;
    return next_ = Next::NextHand;
}

bool Game::can_double() const {
    if (!player_can_act()) return false;
    const PlayerHand& h = active_hand();
    bool can_pay = seats_[active_seat_].bot || balance_ >= h.bet;
    return h.cards.size() == 2 && !h.split_aces && can_pay;
}

Next Game::double_down() {
    if (!can_double()) return next_;
    if (peek_pending_) return next_ = Next::NextHand;
    PlayerHand& h = hand();
    if (active_seat_ == you_) balance_ -= h.bet;
    h.bet *= 2;
    h.doubled = true;
    draw_to(static_cast<int>(active_seat_), static_cast<int>(active_));
    return next_ = Next::NextHand;  // a doubled hand gets exactly one card
}

bool Game::can_split() const {
    if (!player_can_act() || seats_[active_seat_].hands.size() >= kMaxHands) return false;
    const PlayerHand& h = active_hand();
    bool can_pay = seats_[active_seat_].bot || balance_ >= h.bet;
    return h.cards.size() == 2 && !h.split_aces && can_pay &&
           std::min(h.cards[0].rank, 10) == std::min(h.cards[1].rank, 10);
}

// The pair's second card starts a new hand just after the active one, and the
// active hand gets its second card. The new hand gets its second card when
// it's played (next_hand).
Next Game::split() {
    if (!can_split()) return next_;
    if (peek_pending_) return next_ = Next::NextHand;
    std::vector<PlayerHand>& hands = seats_[active_seat_].hands;
    PlayerHand& h = hands[active_];
    bool aces = h.cards[0].rank == 1;
    PlayerHand nh;
    nh.bet = h.bet;
    nh.split_aces = aces;
    nh.cards.push_back(h.cards[1]);
    h.cards.pop_back();
    h.split_aces = aces;
    if (active_seat_ == you_) balance_ -= nh.bet;
    hands.insert(hands.begin() + active_ + 1, nh);

    draw_to(static_cast<int>(active_seat_), static_cast<int>(active_));
    if (aces) return next_ = Next::NextHand;  // split aces get one card each
    return after_card();
}

bool Game::can_surrender() const {
    if (!player_can_act() || rule_ == SurrenderRule::Off) return false;
    const Seat& s = seats_[active_seat_];
    return s.hands.size() == 1 && s.hands[0].cards.size() == 2 && !s.hands[0].doubled;
}

// Give up the hand: half the bet comes back, the other half goes to the dealer.
Next Game::surrender() {
    if (!can_surrender()) return next_;
    hand().surrendered = true;
    return next_ = Next::NextHand;
}

Next Game::next_hand() {
    if (phase_ != Phase::PlayerTurn || next_ != Next::NextHand) return next_;
    if (++active_ < seats_[active_seat_].hands.size()) {  // a split hand needs its second card
        draw_to(static_cast<int>(active_seat_), static_cast<int>(active_));
        if (hand().split_aces) return next_ = Next::NextHand;
        return after_card();
    }
    return seat_from(active_seat_ + 1);
}

bool Game::dealer_must_draw() const {
    return phase_ == Phase::DealerTurn && evaluate(dealer_).total < 17;
}

void Game::dealer_draw() {
    if (dealer_must_draw()) draw_to(kDealer, 0);
}

int Game::total_wager() const {
    int sum = 0;
    for (const PlayerHand& h : hands()) sum += h.bet;
    return sum;
}

int Game::cards_on_table() const {
    int n = static_cast<int>(dealer_.size());
    for (const Seat& s : seats_)
        for (const PlayerHand& h : s.hands) n += static_cast<int>(h.cards.size());
    return n;
}

Settlement Game::settle() {
    bool ready = next_ == Next::Settle || (next_ == Next::Dealer && !dealer_must_draw());
    if (phase_ == Phase::Betting || phase_ == Phase::RoundOver || !ready) return {};

    int d = evaluate(dealer_).total;
    bool dbj = is_blackjack(dealer_);
    Settlement s;
    s.wagered = total_wager();

    for (size_t i = 0; i < seats_.size(); ++i) {
        bool split_round = seats_[i].hands.size() > 1;
        for (PlayerHand& h : seats_[i].hands) {
            int returned = 0, stake_back = 0;
            int p = evaluate(h.cards).total;
            bool pbj = !split_round && is_blackjack(h.cards);  // 21 after a split isn't blackjack
            if (h.surrendered) {  // half the stake back, half to the dealer
                h.outcome = Outcome::Surrender;
                returned = stake_back = h.bet / 2;
            } else if (pbj && dbj) {
                h.outcome = Outcome::Push;
                returned = h.bet;
            } else if (pbj) {
                h.outcome = Outcome::Blackjack;
                returned = h.bet + h.bet * 3 / 2;
            } else if (dbj) {
                h.outcome = Outcome::Lose;
            } else if (p > 21) {
                h.outcome = Outcome::Bust;
            } else if (d > 21 || p > d) {
                h.outcome = Outcome::Win;
                returned = h.bet * 2;
            } else if (p < d) {
                h.outcome = Outcome::Lose;
            } else {
                h.outcome = Outcome::Push;
                returned = h.bet;
            }
            if (!h.surrendered && returned > 0) stake_back = h.bet;
            if (i == you_) {
                s.returned += returned;
                s.stake_back += stake_back;
            }
        }
    }
    balance_ += s.returned;
    bet_ = std::clamp(bet_, kMinBet, std::max(kMinBet, balance_));
    phase_ = Phase::RoundOver;
    next_ = Next::Player;
    return s;
}
