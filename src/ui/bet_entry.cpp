#include "ui/blackjack_window.h"

#include <gdk/gdk.h>
#include <glib.h>

#include <algorithm>
#include <string>

#include "audio/audio.h"

// ---------------------------------------------------------------- typed bets

// While typing a bet every key is handled here, so e.g. Space can't deal.
bool BlackjackWindow::handle_bet_entry_key(guint keyval) {
    int digit = -1;
    if (keyval >= GDK_KEY_0 && keyval <= GDK_KEY_9) digit = keyval - GDK_KEY_0;
    if (keyval >= GDK_KEY_KP_0 && keyval <= GDK_KEY_KP_9) digit = keyval - GDK_KEY_KP_0;

    if (digit >= 0) {
        if (bet_input_.size() < 7 && !(bet_input_.empty() && digit == 0))
            bet_input_ += static_cast<char>('0' + digit);
    } else if (keyval == GDK_KEY_BackSpace) {
        if (!bet_input_.empty()) bet_input_.pop_back();
    } else if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter ||
               keyval == GDK_KEY_ISO_Enter) {
        commit_bet_input();
        return true;
    } else if (keyval == GDK_KEY_Escape) {
        bet_editing_ = false;  // cancel: keep the previous bet
        bet_input_.clear();
    }
    redraw();
    return true;
}

void BlackjackWindow::commit_bet_input() {
    bet_editing_ = false;
    if (!bet_input_.empty()) {
        long v = std::stol(bet_input_);
        int max_bet = std::max(kMinBet, balance_);
        bet_ = static_cast<int>(std::clamp<long>(v, kMinBet, max_bet));
        audio_.play(Sfx::Chip);
    }
    bet_input_.clear();
    update_controls();
    redraw();
}
