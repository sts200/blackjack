#include "ui/blackjack_window.h"

#include <cairomm/context.h>
#include <cairomm/refptr.h>
#include <gdkmm/texture.h>
#include <glibmm/refptr.h>
#include <glibmm/ustring.h>
#include <gtkmm/snapshot.h>
#include <math.h>  // M_PI
#include <pangomm/fontdescription.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "model/card.h"
#include "model/game.h"
#include "ui/draw_helpers.h"
#include "ui/table_layout.h"

// ---------------------------------------------------------------- dynamic table layer

// Text for a hand's total, e.g. "Soft 17" or "Blackjack".
static Glib::ustring describe(const Hand& hand, bool after_split = false) {
    HandValue v = evaluate(hand);
    if (is_blackjack(hand) && !after_split) return "Blackjack";
    if (v.soft && v.total < 21) return "Soft " + std::to_string(v.total);
    return std::to_string(v.total);
}

// Shown after a hand's total once the round is settled.
static const char* outcome_label(Outcome o) {
    switch (o) {
        case Outcome::Win: return "WIN";
        case Outcome::Lose: return "LOSE";
        case Outcome::Push: return "PUSH";
        case Outcome::Bust: return "BUST";
        case Outcome::Blackjack: return "BLACKJACK";
        case Outcome::Surrender: return "SURRENDER";
        case Outcome::Pending: break;
    }
    return "";
}

void BlackjackWindow::draw_bet_spot(const Cairo::RefPtr<Cairo::Context>& cr, double cx, double cy,
                                    int amount, const std::string* editing) {
    // printed betting circle
    ellipse_path(cr, cx, cy, 46, 34);
    cr->set_source_rgba(1, 1, 1, 0.05);
    cr->fill_preserve();
    cr->set_source_rgba(0.98, 0.84, 0.42, 0.75);
    cr->set_line_width(2);
    cr->stroke();
    ellipse_path(cr, cx, cy, 40, 28);
    cr->set_source_rgba(0.98, 0.84, 0.42, 0.35);
    cr->set_line_width(1);
    cr->stroke();

    if (amount < 0) return;  // just the circle (chips drawn as moving sprites)
    if (amount == 0 && !editing) {
        draw_text(cr, "BET", "Sans Bold 12", cx, cy, 0.98, 0.84, 0.42);
        return;
    }

    // break the bet into chips, one stack per denomination
    std::vector<std::pair<int, int>> stacks;
    int rest = amount;
    for (int d : {500, 100, 25, 5, 1}) {
        int n = rest / d;
        rest %= d;
        if (n > 0) stacks.push_back({d, std::min(n, 14)});
    }
    const double rx = 17, ry = 7, thick = 4;
    double spacing = 30;
    double sx = cx - spacing * (stacks.size() - 1) / 2.0;
    for (size_t s = 0; s < stacks.size(); ++s) {
        double x = sx + s * spacing;
        double base = cy + 6 + (s % 2 ? 4 : 0);
        ellipse_path(cr, x + 2, base + thick + 3, rx + 2, ry + 1);
        cr->set_source_rgba(0, 0, 0, 0.35);
        cr->fill();
        for (int i = 0; i < stacks[s].second; ++i)
            draw_chip(cr, x, base - i * thick, rx, ry, thick, chip_color(stacks[s].first));
    }

    // amount label; while typing a bet it shows the digits and a cursor
    Glib::ustring label = editing ? "$" + *editing + "|" : "$" + std::to_string(amount);
    auto layout = table_.create_pango_layout(label);
    layout->set_font_description(Pango::FontDescription("Sans Bold 13"));
    int w, h;
    layout->get_pixel_size(w, h);
    double lx = cx + 56, ly = cy;
    rounded_rect(cr, lx, ly - h / 2.0 - 4, w + 16, h + 8, (h + 8) / 2.0);
    cr->set_source_rgba(0, 0, 0, editing ? 0.75 : 0.5);
    cr->fill_preserve();
    if (editing) {
        cr->set_source_rgb(0.98, 0.84, 0.42);
        cr->set_line_width(1.5);
        cr->stroke();
    } else {
        cr->begin_new_path();
    }
    draw_text(cr, label, "Sans Bold 13", lx + 8, ly, 1, 1, 1, false);
}

void BlackjackWindow::draw_static(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height,
                                  double cx, double cyc, double R, double banner_y) {
    const double gold[] = {0.98, 0.84, 0.42};
    draw_room(cr, width, height);
    draw_felt(cr, width, height, cx, cyc, R);

    // printed felt layout
    draw_arc_text(cr, "BLACKJACK PAYS 3 TO 2", "Serif Bold 16", cx, cyc, (banner_y + 46) - cyc, 3,
                  gold[0], gold[1], gold[2], 0.9);
    draw_arc_text(cr, "Dealer must draw to 16 and stand on all 17s", "Serif Italic 11", cx, cyc,
                  (banner_y + 72) - cyc, 1, 1, 1, 1, 0.65);
    for (double off : {28.0, 84.0}) {
        double rad = (banner_y + off) - cyc;
        double span = std::min(0.9, 330.0 / rad);
        cr->begin_new_path();
        cr->arc(cx, cyc, rad, M_PI / 2 - span, M_PI / 2 + span);
        cr->set_source_rgba(gold[0], gold[1], gold[2], 0.45);
        cr->set_line_width(1.5);
        cr->stroke();
    }


    draw_rail(cr, width, height, cx, cyc, R);
}

// The table itself (room, felt, printing, rail). Nothing here changes during
// play, so it is rendered once into a texture and only redone when the window
// size changes. As a texture, repainting any part of it (e.g. behind a moving
// chip) is just a copy, instead of replaying all the gradients and text.
Glib::RefPtr<Gdk::Texture> BlackjackWindow::background_texture(int width, int height) {
    std::string key = std::to_string(width) + "x" + std::to_string(height) + "@" +
                      std::to_string(cards_.get_scale_factor());
    if (!bg_texture_ || key != bg_key_) {
        const TableLayout L = table_layout(width, height, kCardH);
        bg_texture_ = render_texture(0, 0, width, height,
                                     [&](const Cairo::RefPtr<Cairo::Context>& cr) {
                                         draw_static(cr, width, height, L.cx, L.cyc, L.R,
                                                     L.banner_y);
                                     });
        bg_key_ = key;
    }
    return bg_texture_;
}

// Everything that changes during play, drawn on the layer above the table.
// Each item is its own small cairo region and the cards are GPU textures, so
// an animation frame never re-uploads the full-window background.
void BlackjackWindow::draw_layer(const Glib::RefPtr<Gtk::Snapshot>& snapshot, int width,
                                 int height) {
    const TableLayout L = table_layout(width, height, kCardH);
    const double cx = L.cx;
    const double gold[] = {0.98, 0.84, 0.42};
    using Ctx = Cairo::RefPtr<Cairo::Context>;
    last_w_ = width;
    last_h_ = height;

    snapshot->append_texture(background_texture(width, height),
                             Gdk::Graphene::Rect(0, 0, width, height));

    int used = std::max(0, game_.shoe().capacity() - game_.shoe().remaining() -
                               game_.cards_on_table());
    cached_region(snapshot, "discard", std::to_string((used + 5) / 6), 0, 0, 200, 190,
                  [&](const Ctx& cr) { draw_discard(cr, 46, 16); });
    cached_region(snapshot, "shoe", std::to_string(game_.shoe().remaining()), width - 200, 0, 200, 190,
                  [&](const Ctx& cr) { draw_shoe(cr, width - 170, 36); });

    // wager in the betting circle
    const Phase phase = game_.phase();
    const bool in_round = phase == Phase::PlayerTurn || phase == Phase::DealerTurn;
    int shown_bet = in_round ? game_.total_wager() : game_.bet();
    if (!fly_chips_.empty() && now() < payout_end_) shown_bet = -1;  // chips are in the air
    if (bet_editing_) shown_bet = bet_input_.empty() ? 0 : std::stoi(bet_input_);
    cached_region(snapshot, "bet",
                  std::to_string(shown_bet) + (bet_editing_ ? "|" + bet_input_ : std::string()),
                  cx - 140, L.bet_y - 110, 340, 160, [&](const Ctx& cr) {
                      draw_bet_spot(cr, cx, L.bet_y, shown_bet,
                                    bet_editing_ ? &bet_input_ : nullptr);
                  });

    // hand labels (only counting cards that have landed face up)
    const Hand& dealer = game_.dealer();
    if (dealer.empty()) {
        cached_region(snapshot, "title", "", cx - 320, L.dealer_y + 20, 640, 80, [&](const Ctx& cr) {
            draw_text(cr, "♠ ♥ Blackjack ♣ ♦", "Serif Bold 40", cx, L.dealer_y + 60, gold[0],
                      gold[1], gold[2]);
        });
    } else {
        Hand dv = visible(dealer, dealer_anim_, true);
        Glib::ustring dl = dv.empty() ? Glib::ustring("Dealer") : "Dealer  ·  " + describe(dv);
        cached_region(snapshot, "dealer_label", dl, cx - 200, L.dealer_y - 30, 400, 30,
                      [&](const Ctx& cr) {
                          draw_text(cr, dl, "Sans Bold 13", cx, L.dealer_y - 14, 1, 1, 1);
                      });

        // one label per player hand; the hand being played is highlighted
        // (when there's more than one to tell apart)
        const std::vector<Seat>& seats = game_.seats();
        const bool alone = seats.size() == 1;
        for (size_t s = 0; s < seats.size() && s < seat_anims_.size(); ++s) {
            const Seat& seat = seats[s];
            const size_t n = seat.hands.size();
            for (size_t i = 0; i < n && i < seat_anims_[s].size(); ++i) {
                const PlayerHand& h = seat.hands[i];
                Hand pv = visible(h.cards, seat_anims_[s][i], false);
                // Alone, a hand's label reads "Hand 2 · 17 · WIN". With other
                // players there's less room: split hands drop the name, and a
                // bot's result goes under its cards.
                Glib::ustring label, below;
                auto add = [&label](const Glib::ustring& part) {
                    if (part.empty()) return;
                    label += (label.empty() ? "" : "  ·  ") + part;
                };
                const char* result = h.outcome != Outcome::Pending ? outcome_label(h.outcome) : "";
                if (alone)
                    add(n == 1 ? std::string("You") : "Hand " + std::to_string(i + 1));
                else if (n == 1)
                    add(seat.bot ? "Bot" : "You");
                if (!pv.empty()) add(describe(pv, n > 1));
                if (seat.bot && !alone)
                    below = result;
                else
                    add(result);
                bool active = (n > 1 || !alone) && phase == Phase::PlayerTurn &&
                              turn_started_ && s == game_.active_seat() && i == game_.active();
                if (active) label = "▸ " + label;
                Spot sp = hand_spot(s, i, width, height);
                const char* font = seat.bot  ? "Sans Bold 10"
                                   : !alone  ? "Sans Bold 12"
                                   : n > 2   ? "Sans Bold 11"
                                             : "Sans Bold 13";
                const double ly = sp.y - 14;
                cached_region(snapshot, "player_label" + std::to_string(s) + "_" + std::to_string(i),
                              label + (active ? "*" : "") + font, sp.cx - sp.width / 2, sp.y - 30,
                              sp.width, 30, [&](const Ctx& cr) {
                                  if (active)
                                      draw_text(cr, label, font, sp.cx, ly, gold[0], gold[1],
                                                gold[2]);
                                  else if (seat.bot)
                                      draw_text(cr, label, font, sp.cx, ly, 0.85, 0.85, 0.82);
                                  else
                                      draw_text(cr, label, font, sp.cx, ly, 1, 1, 1);
                              });
                if (!below.empty()) {
                    const double by = sp.bottom(h.cards.size()) + 14;
                    const Outcome o = h.outcome;
                    cached_region(snapshot, "player_result" + std::to_string(s) + "_" + std::to_string(i),
                                  below, sp.cx - sp.width / 2, by - 12, sp.width, 24,
                                  [&](const Ctx& cr) {
                                      if (o == Outcome::Win || o == Outcome::Blackjack)
                                          draw_text(cr, below, font, sp.cx, by, 0.5, 0.85, 0.55);
                                      else if (o == Outcome::Lose || o == Outcome::Bust)
                                          draw_text(cr, below, font, sp.cx, by, 1, 0.55, 0.5);
                                      else
                                          draw_text(cr, below, font, sp.cx, by, 0.8, 0.8, 0.78);
                                  });
                }
            }
        }
    }

    // message banner (hidden when there's nothing to say)
    if (!message_.empty())
    cached_region(snapshot, "banner", message_, 0, L.banner_y - 30, width, 60, [&](const Ctx& cr) {
        auto layout = table_.create_pango_layout(message_);
        layout->set_font_description(Pango::FontDescription("Sans Bold 16"));
        int w, h;
        layout->get_pixel_size(w, h);
        double bw = w + 36, bh = h + 14;
        rounded_rect(cr, cx - bw / 2, L.banner_y - bh / 2, bw, bh, bh / 2);
        cr->set_source_rgba(0, 0, 0, 0.55);
        cr->fill();
        draw_text(cr, message_, "Sans Bold 16", cx, L.banner_y, 1, 1, 1);
    });

    // player's bankroll, sitting on the rail/floor at bottom-left. Between
    // rounds the next bet already sits on the table, so it's left out of the
    // shown balance (during a round the balance has it taken off already).
    int on_circle = in_round ? 0 : std::max(0, shown_bet);
    const int balance_shown = std::max(0, shown_balance() - on_circle);
    cached_region(snapshot, "balance", std::to_string(balance_shown), 0, height - 85, 280, 85,
                  [&](const Ctx& cr) {
                      draw_chip(cr, 36, height - 44, 14, 6, 4, chip_color(100));
                      draw_chip(cr, 36, height - 48, 14, 6, 4, chip_color(25));
                      draw_chip(cr, 36, height - 52, 14, 6, 4, chip_color(5));
                      draw_text(cr, "BALANCE", "Sans Bold 9", 58, height - 62, 0.85, 0.75, 0.6,
                                false);
                      draw_text(cr, "$" + std::to_string(balance_shown), "Sans Bold 18", 58,
                                height - 42, 1, 1, 1, false);
                  });


    // cards on top
    if (!dealer.empty()) {
        const std::vector<Seat>& seats = game_.seats();
        for (size_t s = 0; s < seats.size() && s < seat_anims_.size(); ++s)
            for (size_t i = 0; i < seats[s].hands.size() && i < seat_anims_[s].size(); ++i) {
                Spot sp = hand_spot(s, i, width, height);
                draw_hand(snapshot, seats[s].hands[i].cards, seat_anims_[s][i], sp.cx, sp.y,
                          sp.step, L.shoe_x, L.shoe_y, false, sp.scale, sp.step_y);
            }
        draw_hand(snapshot, dealer, dealer_anim_, cx, L.dealer_y, 36, L.shoe_x, L.shoe_y, true);
    }

    draw_flying_chips(snapshot, width, height);
}
