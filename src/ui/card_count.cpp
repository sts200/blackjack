#include "ui/blackjack_window.h"

#include <glib.h>
#include <gtk/gtk.h>
#include <gtkmm/cssprovider.h>
#include <gtkmm/enums.h>
#include <gtkmm/label.h>
#include <gtkmm/object.h>
#include <gtkmm/separator.h>
#include <gtkmm/styleprovider.h>

#include <cstddef>
#include <string>
#include <vector>

#include "model/card.h"
#include "model/count.h"
#include "model/game.h"

// ---------------------------------------------------------------- card count

void BlackjackWindow::build_count_section() {
    auto css = Gtk::CssProvider::create();
    css->load_from_string(R"css(
        .log-panel .count-hint { color: rgba(244, 239, 226, 0.55); font-size: 11px; }
        .log-panel .count-name { color: rgba(244, 239, 226, 0.75); }
        .log-panel .count-value { font-size: 17px; font-weight: bold; }
        .log-panel .count-plus { color: #7fd38a; }
        .log-panel .count-minus { color: #ff8a80; }
    )css");
    Gtk::StyleProvider::add_provider_for_display(get_display(), css,
                                                 GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    // title and hint on the left, the switch on the right
    auto header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    auto labels = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    count_title_.add_css_class("log-title");
    count_title_.set_xalign(0);
    auto hint = Gtk::make_managed<Gtk::Label>("Hi-Lo  ·  C to show or hide");
    hint->add_css_class("count-hint");
    hint->set_xalign(0);
    labels->append(count_title_);
    labels->append(*hint);
    labels->set_hexpand(true);
    count_switch_.set_valign(Gtk::Align::CENTER);
    count_switch_.set_focus_on_click(false);
    header->append(*labels);
    header->append(count_switch_);

    count_grid_.set_column_spacing(12);
    count_grid_.set_row_spacing(2);
    count_grid_.set_margin_top(4);
    const char* names[] = {"Running count", "True count", "Decks left"};
    Gtk::Label* values[] = {&running_value_, &true_value_, &decks_value_};
    for (int r = 0; r < 3; ++r) {
        auto name = Gtk::make_managed<Gtk::Label>(names[r]);
        name->add_css_class("count-name");
        name->set_xalign(0);
        name->set_hexpand(true);
        values[r]->add_css_class("count-value");
        values[r]->set_xalign(1);
        count_grid_.attach(*name, 0, r);
        count_grid_.attach(*values[r], 1, r);
    }
    count_grid_.set_visible(false);
    count_switch_.property_active().signal_changed().connect(
        [this] { count_grid_.set_visible(count_switch_.get_active()); });

    auto sep = Gtk::make_managed<Gtk::Separator>();
    sep->set_margin_top(8);
    sep->set_margin_bottom(6);
    count_box_.append(*header);
    count_box_.append(count_grid_);
    count_box_.append(*sep);
    log_panel_.prepend(count_box_);
    update_count_labels();
}

// Count every card that has come face up since the last frame. Each card is
// counted once; its `counted` flag travels with it when a pair is split.
void BlackjackWindow::count_landed_cards(double t) {
    bool changed = false;
    auto count = [&](const Hand& hand, std::vector<CardAnim>& anims, bool is_dealer) {
        for (size_t i = 0; i < anims.size() && i < hand.size(); ++i)
            if (!anims[i].counted && face_up(anims, i, is_dealer, t)) {
                anims[i].counted = true;
                counter_.see(hand[i]);
                changed = true;
            }
    };
    const std::vector<Seat>& seats = game_.seats();
    for (size_t s = 0; s < seat_anims_.size() && s < seats.size(); ++s)
        for (size_t h = 0; h < seat_anims_[s].size() && h < seats[s].hands.size(); ++h)
            count(seats[s].hands[h].cards, seat_anims_[s][h], false);
    count(game_.dealer(), dealer_anim_, true);
    if (changed) update_count_labels();
}

void BlackjackWindow::update_count_labels() {
    const int shoe_cards = game_.shoe().capacity();
    auto show = [](Gtk::Label& label, const std::string& text, double value) {
        label.set_text(text);
        label.remove_css_class("count-plus");
        label.remove_css_class("count-minus");
        if (value > 0) label.add_css_class("count-plus");
        if (value < 0) label.add_css_class("count-minus");
    };
    int running = counter_.running();
    show(running_value_, (running > 0 ? "+" : "") + std::to_string(running), running);

    double tc = counter_.true_count(shoe_cards);
    char buf[32];
    g_snprintf(buf, sizeof buf, "%+.1f", tc);
    if (tc > -0.05 && tc < 0.05) g_snprintf(buf, sizeof buf, "0.0");  // no "+0.0" / "-0.0"
    show(true_value_, buf, tc > -0.05 && tc < 0.05 ? 0 : tc);

    g_snprintf(buf, sizeof buf, "%.1f", counter_.decks_left(shoe_cards));
    decks_value_.set_text(buf);
}
