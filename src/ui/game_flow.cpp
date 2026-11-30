#include "ui/blackjack_window.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include <glibmm/main.h>
#include <sigc++/adaptors/track_obj.h>

#include "audio/audio.h"
#include "model/bot.h"
#include "model/card.h"
#include "model/game.h"
#include "model/strategy.h"
#include "ui/table_layout.h"

// ---------------------------------------------------------------- game flow
//
// The rules are in Game. Here each move is passed on to it, the cards it
// dealt are animated, and once they've landed the round carries on with
// whatever the game said comes next (play). The bots' moves go the same way,
// after a short pause so you can follow them.

void BlackjackWindow::redraw() { cards_.queue_draw(); }

// Horizontal centre of player hand i out of n, spread across the table.
double BlackjackWindow::hand_center(size_t i, size_t n, int width) const {
    double spacing = std::min(250.0, (width - 120.0) / n);
    return width / 2.0 + (static_cast<double>(i) - (n - 1) / 2.0) * spacing;
}

// Cards in a hand fan out by this much; tighter when there are many hands.
double BlackjackWindow::card_step(size_t n_hands) { return n_hands <= 2 ? 36 : 26; }

// Playing alone, your hands spread across the table. With other players,
// the seven seats sit along the rail (seat 0, at the dealer's left, on the
// right of the screen), the outer ones a little higher as the rail curves.
// Your seat in the middle is twice as wide as the others. A seat's hands
// share its width. Your cards fan out across, shrunk to fit and tighter as
// they come; a bot's cards stack downwards with each card's corner showing,
// so every card at the table can be read.
BlackjackWindow::Spot BlackjackWindow::hand_spot(size_t s, size_t h, int width,
                                                 int height) const {
    const TableLayout L = table_layout(width, height, kCardH);
    const std::vector<Seat>& seats = game_.seats();
    const Seat& seat = seats[s];
    size_t nh = seat.hands.size();
    if (seats.size() == 1) {
        double lw = nh == 1 ? 400 : std::min(400.0, (width - 120.0) / nh);
        return {hand_center(h, nh, width), L.player_y, card_step(nh), 1.0, lw};
    }

    const double unit = (width - 40.0) / (Game::kMaxPlayers + 1);
    const int p = seat.position;
    const bool yours = p == Game::kYourPosition;
    const double seat_w = (yours ? 2 : 1) * unit;
    const double to_right = p <= Game::kYourPosition ? p : p + 1;  // seat widths to its right
    const double seat_cx = width - 20.0 - unit * to_right - seat_w / 2;
    const double off = (seat_cx - L.cx) / (width / 2.0);
    const double y = L.player_y - 90 * off * off;

    const double hand_w = seat_w / nh;
    const double room = hand_w - 8;
    size_t n_cards = seat.hands[h].cards.size();
    const double hand_cx = seat_cx - seat_w / 2 + hand_w * (h + 0.5);

    if (seat.bot) {
        // The stack has to stay on the felt (the rail curves up towards the
        // sides), clear of the balance and the round buttons in the bottom
        // corners, with room for the result underneath.
        const double max_scale = std::min(1.0, room / kCardW);
        const double half = kCardW * max_scale / 2;
        const double dx = std::abs(hand_cx - L.cx) + half;
        double floor = L.cyc + std::sqrt(std::max(0.0, L.R * L.R - dx * dx)) - 10;
        if (hand_cx - half < 140 || hand_cx + half > width - 120)
            floor = std::min(floor, height - 92.0);
        const double avail = floor - 24 - y;
        // Each card shows its corner (rank and suit) above the next. A long
        // hand shrinks its cards rather than hiding them.
        const double gap = 34;
        const size_t n = std::max<size_t>(n_cards, 1);
        const double fit = avail / (kCardH + gap * (n - 1));
        const double scale = std::min(max_scale, std::max(0.45, fit));
        double step_y = gap * scale;
        if (n > 1 && kCardH * scale + step_y * (n - 1) > avail)
            step_y = std::max(10.0, (avail - kCardH * scale) / (n - 1));
        return {hand_cx, y, 0, scale, hand_w, step_y};
    }

    const double scale = std::min(1.0, room / (kCardW + 26));
    double step = (yours && nh == 1 ? 32 : 26) * scale;
    if (n_cards > 2) step = std::max(6.0, std::min(step, (room - kCardW * scale) / (n_cards - 1)));
    return {hand_cx, y, step, scale, hand_w};
}

// Record where every player card is drawn right now, so a re-arrangement
// (splitting) can glide them to their new spots.
void BlackjackWindow::remember_card_positions() {
    const std::vector<Seat>& seats = game_.seats();
    for (size_t s = 0; s < seats.size() && s < seat_anims_.size(); ++s)
        for (size_t h = 0; h < seats[s].hands.size() && h < seat_anims_[s].size(); ++h) {
            Spot sp = hand_spot(s, h, last_w_, last_h_);
            HandAnims& anims = seat_anims_[s][h];
            double x0 = sp.cx - (kCardW * sp.scale + sp.step * (anims.size() - 1)) / 2;
            for (size_t j = 0; j < anims.size(); ++j) {
                anims[j].fx = x0 + j * sp.step;
                anims[j].fy = sp.y + j * sp.step_y;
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
    if (shuffled) {  // a fresh shoe starts a fresh count
        counter_.reset();
        update_count_labels();
    }
    audio_.play(shuffled ? Sfx::Shuffle : Sfx::Chip);
    next_slot_ = now() + (shuffled ? 1.0 : 0.12);  // let the chips land first

    fly_chips_.clear();
    payout_end_ = 0;
    payout_bet_sounded_ = payout_bank_sounded_ = true;
    seat_anims_.assign(game_.seats().size(), std::vector<HandAnims>(1));
    turn_started_ = false;
    dealer_anim_.clear();
    hole_revealed_ = false;
    flip_start_ = -1;
    flip_sounded_ = true;
    anim_end_ = now();
    animate_dealt();

    message_ = shuffled ? "Shuffling…" : "Dealing…";
    play(next);
}

bool BlackjackWindow::can_act() const { return !busy_ && game_.your_turn(); }

bool BlackjackWindow::can_deal_now() const {
    return betting_open() && (game_.can_deal() || game_.out_of_chips());
}

// Your moves: logged against basic strategy, then made like anyone's.

void BlackjackWindow::hit() {
    if (!can_act()) return;
    record_decision(strategy::Action::Hit);
    make_move(strategy::Action::Hit);
}

void BlackjackWindow::stand() {
    if (!can_act()) return;
    record_decision(strategy::Action::Stand);
    make_move(strategy::Action::Stand);
}

void BlackjackWindow::double_down() {
    if (!can_act() || !game_.can_double()) return;
    record_decision(strategy::Action::Double);
    make_move(strategy::Action::Double);
}

void BlackjackWindow::split() {
    if (!can_act() || !game_.can_split()) return;
    record_decision(strategy::Action::Split);
    make_move(strategy::Action::Split);
}

void BlackjackWindow::surrender() {
    if (!can_act() || !game_.can_surrender()) return;
    record_decision(strategy::Action::Surrender);
    make_move(strategy::Action::Surrender);
}

// A bot's turn: its hand is highlighted for a moment, then it plays.
void BlackjackWindow::bot_move() {
    turn_started_ = true;
    message_.clear();
    update_controls();
    redraw();
    auto move = [this] { make_move(basic_strategy_move(game_)); };
    Glib::signal_timeout().connect_once(sigc::track_obj(move, *this), 550);
}

// Make a move on the active hand and animate it. Under early surrender with
// the dealer holding blackjack, a move other than surrendering just ends the
// seat's turn, so a double or split may not happen; the animation follows
// what the game actually did.
void BlackjackWindow::make_move(strategy::Action action) {
    using strategy::Action;
    const size_t s = game_.active_seat(), h = game_.active();
    const size_t hands_before = game_.seats()[s].hands.size();
    if (action == Action::Split) remember_card_positions();

    Next next = ::make_move(game_, action);  // model/bot.h
    const std::vector<PlayerHand>& hands = game_.seats()[s].hands;

    if (action == Action::Double && hands[h].doubled) {
        audio_.play(Sfx::Chip);
        next_slot_ = std::max(next_slot_, now() + 0.15);
    }
    if (action == Action::Split && hands.size() > hands_before) {
        // The pair's second card slides over to start the new hand (the
        // seat's other hands slide aside to make room), then the active hand
        // gets its second card.
        std::vector<HandAnims>& seat = seat_anims_[s];
        CardAnim moved = seat[h].back();
        seat[h].pop_back();
        seat.insert(seat.begin() + h + 1, HandAnims{moved});
        audio_.play(Sfx::Chip);
        double t = now();
        for (HandAnims& anims : seat)
            for (CardAnim& c : anims) c.move_start = t;
        anim_end_ = std::max(anim_end_, t + kSlide);
        next_slot_ = std::max(next_slot_, t + kSlide * 0.6);
        ensure_ticking();
        if (s == game_.you()) message_ = "Splitting…";
    }
    animate_dealt();
    play(next);
}

void BlackjackWindow::play(Next next) {
    busy_ = true;
    update_controls();
    redraw();
    when_landed([this, next] {
        switch (next) {
            case Next::Player:
                if (game_.bot_turn())
                    bot_move();
                else
                    await_player();
                break;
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
    turn_started_ = true;
    message_.clear();  // no prompt needed; the buttons show what's available
    update_controls();
}

// The active hand is done: move on to the seat's next split hand, the next
// seat, or the dealer.
void BlackjackWindow::next_hand() {
    size_t n = game_.seats()[game_.active_seat()].hands.size();
    if (game_.active() + 1 < n) {  // this hand came from a split and needs its second card
        if (game_.active_seat() == game_.you())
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

// The game is played from the keyboard (see on_key); the only control that
// follows the game's state is the options menu's reset button.
void BlackjackWindow::update_controls() {
    reset_btn_.set_sensitive(betting_open() && game_.balance() != Game::kStartBalance);
}
