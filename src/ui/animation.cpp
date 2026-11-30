#include "ui/blackjack_window.h"

#include <gdkmm/frameclock.h>
#include <glib.h>
#include <glibmm/main.h>
#include <glibmm/refptr.h>
#include <sigc++/adaptors/track_obj.h>
#include <sigc++/functors/mem_fun.h>

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

#include "audio/audio.h"
#include "model/game.h"

// ---------------------------------------------------------------- animation timing

double BlackjackWindow::now() { return g_get_monotonic_time() / 1e6; }

// Queue a flight from the shoe for every card the game has dealt since the
// last call. Cards dealt back-to-back are staggered so they leave the shoe
// one after another.
void BlackjackWindow::animate_dealt() {
    std::vector<Game::Dealt> dealt = game_.take_dealt();
    for (const Game::Dealt& d : dealt) {
        double start = std::max(now(), next_slot_);
        next_slot_ = start + kStagger;
        anim_end_ = std::max(anim_end_, start + kFly);
        (d.seat == Game::kDealer ? dealer_anim_ : seat_anims_[d.seat][d.hand]).push_back({start});
    }
    if (!dealt.empty()) ensure_ticking();
}

void BlackjackWindow::reveal_hole() {
    if (hole_revealed_) return;
    hole_revealed_ = true;
    flip_start_ = std::max(now(), anim_end_);
    flip_sounded_ = false;
    anim_end_ = flip_start_ + kFlip;
    ensure_ticking();
}

// Run `fn` once every queued animation has finished.
void BlackjackWindow::after_anims(std::function<void()> fn) {
    double delay = std::max(0.0, anim_end_ - now()) + 0.06;
    // The animation tick has stopped by now, so redraw explicitly to show
    // whatever `fn` changed (message, totals, enabled buttons…).
    auto step = [this, fn = std::move(fn)] {
        fn();
        redraw();
    };
    Glib::signal_timeout().connect_once(sigc::track_obj(step, *this),
                                        static_cast<int>(delay * 1000));
}

// Run `fn` now if nothing is moving, else once every queued animation has finished.
void BlackjackWindow::when_landed(std::function<void()> fn) {
    if (now() < anim_end_) {
        after_anims(std::move(fn));
        return;
    }
    fn();
    redraw();
}

void BlackjackWindow::ensure_ticking() {
    if (tick_id_ == 0)
        tick_id_ = table_.add_tick_callback(sigc::mem_fun(*this, &BlackjackWindow::on_tick));
}

// Runs every frame while something is moving: fires sounds as cards leave
// the shoe and redraws the table.
bool BlackjackWindow::on_tick(const Glib::RefPtr<Gdk::FrameClock>&) {
    double t = now();
    auto sound_cards = [&](std::vector<CardAnim>& anims) {
        for (CardAnim& a : anims)
            if (!a.sounded && t >= a.start) {
                a.sounded = true;
                audio_.play(Sfx::Card);
            }
    };
    for (std::vector<HandAnims>& seat : seat_anims_)
        for (HandAnims& anims : seat) sound_cards(anims);
    sound_cards(dealer_anim_);
    count_landed_cards(t);
    if (!flip_sounded_ && t >= flip_start_) {
        flip_sounded_ = true;
        audio_.play(Sfx::Flip);
    }
    for (const FlyChip& c : fly_chips_) {
        // winnings land on the bet: chip clack
        if (!payout_bet_sounded_ && c.from == ChipAt::Dealer && t >= c.t1 + kChipFly) {
            payout_bet_sounded_ = true;
            audio_.play(Sfx::Chip);
        }
        // first chip reaches the balance: coins (or a clack for a push)
        if (!payout_bank_sounded_ && c.t2 >= 0 && t >= c.t2 + kChipFly) {
            payout_bank_sounded_ = true;
            audio_.play(payout_has_winnings_ ? Sfx::Win : Sfx::Chip);
        }
    }
    cards_.queue_draw();
    if (t > anim_end_ + 0.05) {
        tick_id_ = 0;
        return false;  // nothing left to animate
    }
    return true;
}
