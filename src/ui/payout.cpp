#include "ui/blackjack_window.h"

#include <cairomm/context.h>
#include <cairomm/refptr.h>
#include <gdkmm/texture.h>
#include <glibmm/refptr.h>
#include <gtkmm/snapshot.h>
#include <math.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#include "ui/draw_helpers.h"
#include "ui/table_layout.h"

// ---------------------------------------------------------------- payout chips

// Split an amount into casino chips (at most `max_chips`; the last chip
// carries any remainder so the values always add up).
static std::vector<std::pair<int, int>> make_chips(int amount, size_t max_chips = 10) {
    std::vector<std::pair<int, int>> out;  // (denomination, value)
    for (int d : {500, 100, 25, 5, 1})
        while (amount >= d) {
            out.push_back({d, d});
            amount -= d;
        }
    while (out.size() > max_chips) {
        int extra = out.back().second;
        out.pop_back();
        out.back().second += extra;
    }
    return out;
}

void BlackjackWindow::start_payout(int stake_back, int lost, int winnings) {
    const double t0 = now();
    fly_chips_.clear();
    payout_start_ = t0;
    payout_has_winnings_ = winnings > 0;
    payout_bet_sounded_ = winnings <= 0;
    payout_bank_sounded_ = stake_back + winnings <= 0;

    int stack = 0;  // position in the pile on the betting circle
    std::vector<size_t> to_bank;
    for (auto [denom, value] : make_chips(stake_back)) {
        fly_chips_.push_back({denom, value, ChipAt::Bet, ChipAt::Bet, ChipAt::Balance, stack, stack, 0});
        to_bank.push_back(fly_chips_.size() - 1);
        ++stack;
    }
    int i = 0;
    for (auto [denom, value] : make_chips(lost)) {  // lost stakes slide to the dealer
        FlyChip c{denom, 0, ChipAt::Bet, ChipAt::Dealer, ChipAt::Dealer, stack++, i, 0};
        c.t1 = t0 + 0.08 + i++ * 0.03;
        fly_chips_.push_back(c);
    }
    double last_win_land = t0;
    i = 0;
    for (auto [denom, value] : make_chips(winnings)) {  // the dealer pays out
        FlyChip c{denom, value, ChipAt::Dealer, ChipAt::Bet, ChipAt::Balance, i, stack++, 0};
        c.t1 = t0 + 0.12 + i++ * 0.04;
        last_win_land = c.t1 + kChipFly;
        fly_chips_.push_back(c);
        to_bank.push_back(fly_chips_.size() - 1);
    }

    // then everything on the circle goes to the balance, top of the pile first
    double s2 = winnings > 0 ? last_win_land + 0.12 : t0 + (lost > 0 ? 0.3 : 0.15);
    std::sort(to_bank.begin(), to_bank.end(),
              [&](size_t a, size_t b) { return fly_chips_[a].via_i > fly_chips_[b].via_i; });
    for (size_t j = 0; j < to_bank.size(); ++j) {
        FlyChip& c = fly_chips_[to_bank[j]];
        c.t2 = s2 + j * 0.035;
        c.to_i = static_cast<int>(j);
    }

    payout_end_ = t0;
    for (const FlyChip& c : fly_chips_)
        payout_end_ = std::max(payout_end_, (c.t2 >= 0 ? c.t2 : c.t1) + kChipFly);
    anim_end_ = std::max(anim_end_, payout_end_);
    ensure_ticking();
}

// The balance as displayed: chips still travelling haven't been counted yet.
int BlackjackWindow::shown_balance() const {
    const double t = now();
    int pending = 0;
    for (const FlyChip& c : fly_chips_)
        if (c.t2 >= 0 && t < c.t2 + kChipFly) pending += c.value;
    return game_.balance() - pending;
}

Glib::RefPtr<Gdk::Texture> BlackjackWindow::chip_texture(int denom) {
    if (texture_scale_ != std::max(1, cards_.get_scale_factor())) chip_textures_.clear();
    auto& tex = chip_textures_[denom];
    if (!tex)
        tex = render_texture(-20, -10, 40, 26, [denom](const Cairo::RefPtr<Cairo::Context>& cr) {
            ellipse_path(cr, 1.5, 7, 18, 7.5);  // soft contact shadow
            cr->set_source_rgba(0, 0, 0, 0.3);
            cr->fill();
            draw_chip(cr, 0, 0, 17, 7, 4, chip_color(denom));
        });
    return tex;
}

void BlackjackWindow::draw_flying_chips(const Glib::RefPtr<Gtk::Snapshot>& snapshot, int width,
                                        int height) {
    if (fly_chips_.empty()) return;
    const double t = now();
    if (t > payout_end_ + 0.05) return;
    const TableLayout L = table_layout(width, height, kCardH);

    auto spot = [&](ChipAt at, int i) -> std::pair<double, double> {
        switch (at) {
            case ChipAt::Dealer:  // the dealer's side of the table, by the hole card
                return {L.cx - 30 + (i % 5) * 15, 30.0 + (i / 5) * 6};
            case ChipAt::Bet:  // piled up in the betting circle
                return {L.cx + ((i * 7) % 5 - 2) * 0.8, L.bet_y + 8 - i * 3.6};
            case ChipAt::Balance:  // onto the bankroll at the bottom-left
            default:
                return {36.0, height - 48.0 - std::min(i, 8) * 1.5};
        }
    };
    auto smooth = [](double p) { return p * p * (3 - 2 * p); };

    // draw lower chips in the pile first so the stack overlaps correctly
    std::vector<const FlyChip*> order;
    for (const FlyChip& c : fly_chips_) order.push_back(&c);
    std::stable_sort(order.begin(), order.end(),
                     [](const FlyChip* a, const FlyChip* b) { return a->via_i < b->via_i; });

    for (const FlyChip* c : order) {
        double appear = c->t1 >= 0 ? c->t1 : payout_start_;
        double vanish = (c->t2 >= 0 ? c->t2 : c->t1) + kChipFly;
        if (t < appear || t >= vanish) continue;

        auto [vx, vy] = spot(c->via, c->via_i);
        double x = vx, y = vy, scale = 1;
        auto leg = [&](ChipAt a, int ai, ChipAt b, int bi, double start, double arc) {
            auto [ax, ay] = spot(a, ai);
            auto [bx, by] = spot(b, bi);
            double p = smooth(std::clamp((t - start) / kChipFly, 0.0, 1.0));
            x = ax + (bx - ax) * p;
            y = ay + (by - ay) * p - std::sin(M_PI * p) * arc;
            scale = 1 + 0.15 * std::sin(M_PI * p);  // lifts off the table mid-flight
        };
        if (c->t1 >= 0 && t < c->t1 + kChipFly)
            leg(c->from, c->from_i, c->via, c->via_i, c->t1, 45);
        else if (c->t2 >= 0 && t >= c->t2)
            leg(c->via, c->via_i, c->to, c->to_i, c->t2, 60);

        snapshot->save();
        snapshot->translate(Gdk::Graphene::Point(x, y));
        snapshot->scale(scale, scale);
        snapshot->append_texture(chip_texture(c->denom), Gdk::Graphene::Rect(-20, -10, 40, 26));
        snapshot->restore();
    }
}
