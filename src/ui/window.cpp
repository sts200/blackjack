#include "ui/blackjack_window.h"

#include <gdk/gdk.h>
#include <gdkmm/enums.h>
#include <glib.h>
#include <glibmm/main.h>
#include <gtkmm/button.h>
#include <gtkmm/enums.h>
#include <gtkmm/eventcontroller.h>
#include <gtkmm/eventcontrollerkey.h>
#include <sigc++/functors/mem_fun.h>

#include <string>

#include "audio/audio.h"
#include "model/card.h"

BlackjackWindow::BlackjackWindow() {
    set_title("Blackjack");
    set_default_size(1300, 720);

    table_.set_expand(true);
    table_.set_size_request(860, 640);

    bar_.set_margin(10);
    bar_.set_halign(Gtk::Align::CENTER);
    for (Gtk::Button* b : {&bet_down_, &bet_up_, &deal_btn_, &hit_btn_, &stand_btn_, &double_btn_,
                           &split_btn_, &surrender_btn_}) {
        b->set_size_request(100, 40);
        bar_.append(*b);
    }
    deal_btn_.add_css_class("suggested-action");

    bet_down_.signal_clicked().connect([this] { change_bet(-Game::kMinBet); });
    bet_up_.signal_clicked().connect([this] { change_bet(Game::kMinBet); });
    deal_btn_.signal_clicked().connect(sigc::mem_fun(*this, &BlackjackWindow::deal));
    hit_btn_.signal_clicked().connect(sigc::mem_fun(*this, &BlackjackWindow::hit));
    stand_btn_.signal_clicked().connect(sigc::mem_fun(*this, &BlackjackWindow::stand));
    double_btn_.signal_clicked().connect(sigc::mem_fun(*this, &BlackjackWindow::double_down));
    split_btn_.signal_clicked().connect(sigc::mem_fun(*this, &BlackjackWindow::split));
    surrender_btn_.signal_clicked().connect(sigc::mem_fun(*this, &BlackjackWindow::surrender));

    cards_.set_can_target(false);
    cards_.paint = sigc::mem_fun(*this, &BlackjackWindow::draw_layer);
    // Pre-render every card texture once the window exists, so the first deal
    // doesn't stall while fonts load and card faces are drawn.
    cards_.signal_map().connect([this] {
        Glib::signal_idle().connect_once([this] {
            card_texture(nullptr);
            for (int suit = 0; suit < 4; ++suit)
                for (int rank = 1; rank <= 13; ++rank) {
                    Card c{rank, suit};
                    card_texture(&c);
                }
        });
    });
    overlay_.set_child(table_);
    overlay_.add_overlay(cards_);
    build_options_menu();
    overlay_.add_overlay(options_panel_);
    build_chart_panel();
    overlay_.add_overlay(chart_panel_);
    overlay_.add_overlay(options_btn_);
    overlay_.add_overlay(chart_btn_);
    build_decision_log();
    main_.append(overlay_);
    main_.append(log_panel_);
    root_.append(main_);
    root_.append(bar_);
    set_child(root_);

    // Capture phase: the game sees keys before the focused button does, so
    // Enter/Space never "click" whichever button happens to have focus.
    auto keys = Gtk::EventControllerKey::create();
    keys->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    keys->signal_key_pressed().connect(sigc::mem_fun(*this, &BlackjackWindow::on_key), false);
    add_controller(keys);

    update_controls();
}

bool BlackjackWindow::on_key(guint keyval, guint, Gdk::ModifierType) {
    if (options_panel_.get_visible() || chart_panel_.get_visible()) {  // a panel is open
        if (keyval == GDK_KEY_Escape) {
            show_options(false);
            show_chart(false);
            return true;
        }
        return false;
    }
    if (bet_editing_) return handle_bet_entry_key(keyval);
    switch (keyval) {
        case GDK_KEY_slash: case GDK_KEY_KP_Divide:  // start typing a bet
            if (betting_open()) {
                bet_editing_ = true;
                bet_input_.clear();
                redraw();
            }
            return true;
        // Enter hits during a hand, and deals the next hand between rounds.
        case GDK_KEY_Return: case GDK_KEY_KP_Enter: case GDK_KEY_ISO_Enter:
        case GDK_KEY_h: case GDK_KEY_H:
            if (hit_btn_.get_sensitive())
                hit();
            else if (deal_btn_.get_sensitive() && (keyval != GDK_KEY_h && keyval != GDK_KEY_H))
                deal();
            return true;
        case GDK_KEY_Escape:  // stands during a hand; takes the bet back between rounds
            if (stand_btn_.get_sensitive())
                stand();
            else if (betting_open() && game_.bet() > 0) {
                game_.clear_bet();
                audio_.play(Sfx::Chip);
                update_controls();
                redraw();
            }
            return true;
        case GDK_KEY_d: case GDK_KEY_D: if (double_btn_.get_sensitive()) double_down(); return true;
        case GDK_KEY_s: case GDK_KEY_S: if (split_btn_.get_sensitive()) split(); return true;
        case GDK_KEY_r: case GDK_KEY_R: if (surrender_btn_.get_sensitive()) surrender(); return true;
        case GDK_KEY_space: if (deal_btn_.get_sensitive()) deal(); return true;
        case GDK_KEY_Up: case GDK_KEY_plus: case GDK_KEY_equal:
            if (bet_up_.get_sensitive()) { change_bet(Game::kMinBet); } return true;
        case GDK_KEY_Down: case GDK_KEY_minus:
            if (bet_down_.get_sensitive()) { change_bet(-Game::kMinBet); } return true;
        case GDK_KEY_m: case GDK_KEY_M:
            sound_check_.set_active(audio_.muted());  // toggles; handler applies it
            return true;
        default: return false;
    }
}
