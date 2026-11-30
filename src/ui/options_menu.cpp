#include "ui/blackjack_window.h"

#include <glib.h>
#include <gtk/gtk.h>
#include <gtkmm/cssprovider.h>
#include <gtkmm/enums.h>
#include <gtkmm/object.h>
#include <gtkmm/separator.h>
#include <gtkmm/styleprovider.h>
#include <gtkmm/switch.h>

#include <string>
#include <vector>

#include "audio/audio.h"

// ---------------------------------------------------------------- options menu

void BlackjackWindow::build_options_menu() {
    // Styling for the round button and the panel.
    auto css = Gtk::CssProvider::create();
    css->load_from_string(R"css(
        .options-btn {
            min-width: 42px; min-height: 42px; padding: 0;
            border-radius: 50%; border: none; box-shadow: none; outline: none;
            background: rgba(0, 0, 0, 0.45); color: rgba(255, 255, 255, 0.9);
        }
        .options-btn:hover { background: rgba(0, 0, 0, 0.65); }
        .options-btn:active { background: rgba(0, 0, 0, 0.8); }
        .options-panel {
            background: rgb(6, 20, 12);
            border: 1px solid rgba(250, 214, 107, 0.45);
            border-radius: 22px;
        }
        .options-panel label { color: #f4efe2; font-size: 17px; }
        .options-panel .options-title {
            color: #fad66b; font-size: 34px; font-weight: bold; letter-spacing: 1px;
        }
        .options-panel .options-hint { color: rgba(244, 239, 226, 0.55); font-size: 13px; }
        .options-panel button { min-height: 44px; font-size: 16px; border-radius: 12px; }
        .options-panel .options-row { padding: 6px 0; }
        /* Some desktop themes give scrollbar sliders negative margins, which
           GTK warns about; this covers every scrollbar in the window,
           including the ones in the drop-down lists' popups. */
        scrollbar slider { min-width: 6px; min-height: 6px; margin: 0; }
    )css");
    Gtk::StyleProvider::add_provider_for_display(get_display(), css,
                                                 GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    // round options button in the bottom-right corner
    options_btn_.set_icon_name("open-menu-symbolic");
    options_btn_.set_tooltip_text("Options");
    options_btn_.add_css_class("options-btn");
    options_btn_.set_halign(Gtk::Align::END);
    options_btn_.set_valign(Gtk::Align::END);
    options_btn_.set_margin(14);
    options_btn_.set_focus_on_click(false);
    options_btn_.signal_clicked().connect([this] { show_options(!options_panel_.get_visible()); });

    // the panel fills the table except for a margin, so the table edges show
    options_panel_.add_css_class("options-panel");
    options_panel_.set_margin_top(56);
    options_panel_.set_margin_bottom(70);
    options_panel_.set_margin_start(70);
    options_panel_.set_margin_end(70);
    options_panel_.set_visible(false);

    options_inner_.set_halign(Gtk::Align::CENTER);
    options_inner_.set_valign(Gtk::Align::CENTER);
    options_inner_.set_vexpand(true);
    options_inner_.set_size_request(380, -1);
    options_panel_.append(options_inner_);

    options_title_.add_css_class("options-title");
    options_title_.set_margin_bottom(10);
    options_inner_.append(options_title_);

    auto add_row = [this](const char* text, const char* hint, Gtk::Switch& sw) {
        auto row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
        row->add_css_class("options-row");
        auto labels = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
        auto label = Gtk::make_managed<Gtk::Label>(text);
        label->set_halign(Gtk::Align::START);
        auto sub = Gtk::make_managed<Gtk::Label>(hint);
        sub->set_halign(Gtk::Align::START);
        sub->add_css_class("options-hint");
        labels->append(*label);
        labels->append(*sub);
        labels->set_hexpand(true);
        sw.set_valign(Gtk::Align::CENTER);
        row->append(*labels);
        row->append(sw);
        options_inner_.append(*row);
    };
    add_row("Sound", "Card, chip and coin effects  ·  M", sound_check_);
    {
        auto row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
        row->add_css_class("options-row");
        auto labels = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
        auto label = Gtk::make_managed<Gtk::Label>("Surrender");
        label->set_halign(Gtk::Align::START);
        auto sub = Gtk::make_managed<Gtk::Label>("Late: after the dealer checks for blackjack  ·  R");
        sub->set_halign(Gtk::Align::START);
        sub->add_css_class("options-hint");
        labels->append(*label);
        labels->append(*sub);
        labels->set_hexpand(true);
        surrender_drop_.set_valign(Gtk::Align::CENTER);
        surrender_drop_.set_selected(1);  // Late
        surrender_drop_.property_selected().signal_changed().connect([this, sub] {
            guint i = surrender_drop_.get_selected();
            game_.set_surrender_rule(i == 0   ? SurrenderRule::Off
                                     : i == 2 ? SurrenderRule::Early
                                              : SurrenderRule::Late);
            sub->set_text(i == 0   ? "Not allowed  ·  from the next hand"
                          : i == 2 ? "Early: before the dealer checks for blackjack  ·  R"
                                   : "Late: after the dealer checks for blackjack  ·  R");
        });
        row->append(*labels);
        row->append(surrender_drop_);
        options_inner_.append(*row);
    }
    {
        auto row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
        row->add_css_class("options-row");
        auto labels = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
        auto label = Gtk::make_managed<Gtk::Label>("Players");
        label->set_halign(Gtk::Align::START);
        auto sub = Gtk::make_managed<Gtk::Label>("Others play perfect basic strategy  ·  from the next hand");
        sub->set_halign(Gtk::Align::START);
        sub->add_css_class("options-hint");
        labels->append(*label);
        labels->append(*sub);
        labels->set_hexpand(true);
        players_drop_.set_valign(Gtk::Align::CENTER);
        players_drop_.set_selected(0);  // just you
        players_drop_.property_selected().signal_changed().connect(
            [this] { game_.set_players(static_cast<int>(players_drop_.get_selected()) + 1); });
        row->append(*labels);
        row->append(players_drop_);
        options_inner_.append(*row);
    }

    auto sep = Gtk::make_managed<Gtk::Separator>();
    sep->set_margin_top(6);
    sep->set_margin_bottom(6);
    options_inner_.append(*sep);
    resume_btn_.add_css_class("suggested-action");
    options_inner_.append(resume_btn_);
    options_inner_.append(reset_btn_);
    options_inner_.append(quit_btn_);
    auto esc = Gtk::make_managed<Gtk::Label>("Esc to close");
    esc->add_css_class("options-hint");
    esc->set_margin_top(4);
    options_inner_.append(*esc);

    sound_check_.set_active(!audio_.muted());
    sound_check_.property_active().signal_changed().connect([this] {
        audio_.set_muted(!sound_check_.get_active());
        audio_.play(Sfx::Chip);  // audible confirmation when turning sound on
    });
    resume_btn_.signal_clicked().connect([this] { show_options(false); });
    reset_btn_.signal_clicked().connect([this] {
        show_options(false);
        reset_balance();
    });
    quit_btn_.signal_clicked().connect([this] { close(); });
}

void BlackjackWindow::show_options(bool show) {
    if (show) chart_panel_.set_visible(false);  // opening options closes the chart
    options_panel_.set_visible(show);
    update_controls();
    if (show)
        resume_btn_.grab_focus();
    else
        unset_focus();  // keys go back to the game
}

void BlackjackWindow::reset_balance() {
    if (!betting_open()) return;
    game_.reset_balance();  // the bet comes off the table too; place a new one to deal
    fly_chips_.clear();
    message_ = "Balance reset to $1000";
    audio_.play(Sfx::Chip);
    update_controls();
    redraw();
}
