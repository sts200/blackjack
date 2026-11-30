#include "ui/blackjack_window.h"

#include <glibmm/ustring.h>
#include <gtk/gtk.h>
#include <gtkmm/cssprovider.h>
#include <gtkmm/enums.h>
#include <gtkmm/label.h>
#include <gtkmm/object.h>
#include <gtkmm/styleprovider.h>

#include <string>

#include "model/card.h"
#include "model/game.h"
#include "model/strategy.h"

// ---------------------------------------------------------------- decision log

void BlackjackWindow::build_decision_log() {
    auto css = Gtk::CssProvider::create();
    css->load_from_string(R"css(
        .log-panel {
            background: rgb(6, 20, 12);
            border-left: 1px solid rgba(250, 214, 107, 0.45);
            padding: 14px 12px 10px 14px;
        }
        .log-panel label { color: #f4efe2; font-size: 13px; }
        .log-panel .log-title { color: #fad66b; font-size: 18px; font-weight: bold; }
        .log-panel .log-summary { color: rgba(244, 239, 226, 0.7); margin-bottom: 6px; }
        .log-panel .log-head {
            color: rgba(244, 239, 226, 0.55); font-size: 11px; font-weight: bold;
        }
        .log-panel .log-ok { color: #7fd38a; }
        .log-panel .log-bad { color: #ff8a80; font-weight: bold; }
        .log-panel .log-chart { color: rgba(244, 239, 226, 0.8); }
        .log-panel scrolledwindow { background: transparent; }
        /* some desktop themes give the slider negative margins, which GTK warns about */
        .log-panel scrollbar slider { min-width: 6px; min-height: 6px; margin: 0; }
    )css");
    Gtk::StyleProvider::add_provider_for_display(get_display(), css,
                                                 GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    log_panel_.add_css_class("log-panel");
    log_panel_.set_size_request(300, -1);
    log_title_.add_css_class("log-title");
    log_title_.set_xalign(0);
    log_summary_.add_css_class("log-summary");
    log_summary_.set_xalign(0);
    log_summary_.set_wrap(true);
    log_summary_.set_max_width_chars(34);  // wrap rather than widen the panel

    log_grid_.set_column_spacing(12);
    log_grid_.set_row_spacing(4);
    const char* heads[] = {"HAND", "YOU", "CHART", ""};
    for (int c = 0; c < 4; ++c) {
        auto l = Gtk::make_managed<Gtk::Label>(heads[c]);
        l->set_xalign(0);
        l->add_css_class("log-head");
        log_grid_.attach(*l, c, 0);
    }
    log_scroll_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    log_scroll_.set_vexpand(true);
    log_scroll_.set_child(log_grid_);

    log_panel_.append(log_title_);
    log_panel_.append(log_summary_);
    log_panel_.append(log_scroll_);
    update_log_summary();
}

// Judge the move about to be made on the active hand against basic strategy
// for this round's rules and what the player could do, and log it (newest
// first).
void BlackjackWindow::record_decision(strategy::Action taken) {
    using namespace strategy;
    const Hand& hand = game_.hands()[game_.active()].cards;
    const Card& up = game_.dealer()[0];
    Allowed allowed{game_.can_double(), game_.can_split(), game_.can_surrender()};
    Action best = best_action(chart(game_.surrender_rule()), hand, up, allowed);
    bool match = taken == best;

    log_grid_.insert_row(1);
    auto cell = [this](int col, const Glib::ustring& text, const char* css_class) {
        auto l = Gtk::make_managed<Gtk::Label>(text);
        l->set_xalign(0);
        l->add_css_class(css_class);
        log_grid_.attach(*l, col, 1);
    };
    cell(0, hand_name(hand) + " v " + upcard_name(up), "log-hand");
    cell(1, action_name(taken), match ? "log-ok" : "log-bad");
    cell(2, action_name(best), "log-chart");
    cell(3, match ? "✓" : "✗", match ? "log-ok" : "log-bad");

    ++log_rows_;
    log_matches_ += match;
    if (log_rows_ > kLogMax) log_grid_.remove_row(kLogMax + 1);
    update_log_summary();
}

void BlackjackWindow::update_log_summary() {
    if (log_rows_ == 0) {
        log_summary_.set_text("Each move you make is checked against the basic strategy chart.");
        return;
    }
    int pct = (log_matches_ * 100 + log_rows_ / 2) / log_rows_;
    log_summary_.set_text(std::to_string(log_matches_) + " of " + std::to_string(log_rows_) +
                          " match basic strategy  ·  " + std::to_string(pct) + "%");
}
