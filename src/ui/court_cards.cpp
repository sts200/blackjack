#include "ui/blackjack_window.h"

#include <cairomm/context.h>
#include <cairomm/refptr.h>
#include <math.h>

#include <cmath>
#include <utility>

#include "model/card.h"
#include "ui/draw_helpers.h"

// ---------------------------------------------------------------- court cards
//
// Jacks, queens and kings get an illustrated, double-headed portrait like a
// traditional deck: one half-length figure drawn in a 48 x 58 box, then the
// same figure rotated 180 degrees for the bottom half.

struct CourtPalette {
    Rgb robe, robe_dark, accent;
};

static CourtPalette court_palette(int suit) {
    switch (suit) {
        case 1:  return {{0.78, 0.13, 0.16}, {0.52, 0.07, 0.10}, {0.16, 0.30, 0.66}};  // hearts
        case 2:  return {{0.80, 0.20, 0.14}, {0.55, 0.11, 0.08}, {0.13, 0.48, 0.30}};  // diamonds
        case 0:  return {{0.14, 0.20, 0.48}, {0.08, 0.11, 0.30}, {0.75, 0.14, 0.16}};  // spades
        default: return {{0.10, 0.38, 0.24}, {0.05, 0.22, 0.13}, {0.75, 0.14, 0.16}};  // clubs
    }
}

void BlackjackWindow::draw_court_half(const Cairo::RefPtr<Cairo::Context>& cr, const Card& c) {
    // Drawn in a 48 x 58 box; the bottom edge is the middle of the card.
    const Rgb ink{0.13, 0.10, 0.10};
    const Rgb skin{0.98, 0.86, 0.74};
    const Rgb gold{0.96, 0.77, 0.24};
    const Rgb silver{0.86, 0.88, 0.92};
    const Rgb white{0.99, 0.98, 0.95};
    const Rgb green{0.20, 0.50, 0.25};
    const CourtPalette P = court_palette(c.suit);
    const bool king = c.rank == 13, queen = c.rank == 12, jack = c.rank == 11;
    const Rgb hair = king ? Rgb{0.55, 0.47, 0.40} : queen ? Rgb{0.86, 0.62, 0.22}
                                                         : Rgb{0.36, 0.22, 0.12};

    auto set = [&](Rgb col) { cr->set_source_rgb(col.r, col.g, col.b); };
    auto fill_ink = [&](Rgb col, double lw = 0.6) {
        set(col);
        cr->fill_preserve();
        set(ink);
        cr->set_line_width(lw);
        cr->stroke();
    };
    auto robe_path = [&] {
        cr->move_to(2, 58);
        cr->line_to(2, 48);
        cr->curve_to(2, 40.5, 9, 36.5, 24, 36);
        cr->curve_to(39, 36.5, 46, 40.5, 46, 48);
        cr->line_to(46, 58);
        cr->close_path();
    };
    // a hand gripping something at (hx, hy), with a sleeve cuff below it
    auto hand = [&](double hx, double hy) {
        ellipse_path(cr, hx, hy + 2.8, 3.4, 1.6);
        fill_ink(P.accent, 0.5);
        cr->arc(hx, hy, 2.4, 0, 2 * M_PI);
        fill_ink(skin, 0.5);
    };

    // --- hair that falls behind the head
    if (queen) {
        cr->move_to(24, 11);
        cr->curve_to(11.5, 11, 13.5, 30, 10, 46);
        cr->line_to(38, 46);
        cr->curve_to(34.5, 30, 36.5, 11, 24, 11);
        cr->close_path();
        fill_ink(hair);
    } else if (king) {
        cr->move_to(24, 11);
        cr->curve_to(14, 11, 14.5, 24, 15, 30);
        cr->line_to(33, 30);
        cr->curve_to(33.5, 24, 34, 11, 24, 11);
        cr->close_path();
        fill_ink(hair);
    }

    // --- robe
    robe_path();
    fill_ink(P.robe);
    cr->save();
    robe_path();
    cr->clip();
    if (jack) {  // striped tunic
        for (double sx = -8; sx < 48; sx += 9) {
            cr->move_to(sx, 58);
            cr->line_to(sx + 12, 36);
            cr->line_to(sx + 16, 36);
            cr->line_to(sx + 4, 58);
            cr->close_path();
        }
        set(P.accent);
        cr->fill();
    } else {  // central panel in the accent colour, edged in gold
        cr->rectangle(19.5, 36, 9, 22);
        set(P.accent);
        cr->fill_preserve();
        set(gold);
        cr->set_line_width(1.1);
        cr->stroke();
        // embroidered diamonds down the panel
        set(gold);
        for (double yy = 42; yy < 58; yy += 6) {
            cr->move_to(24, yy - 2);
            cr->line_to(25.6, yy);
            cr->line_to(24, yy + 2);
            cr->line_to(22.4, yy);
            cr->close_path();
        }
        cr->fill();
    }
    cr->restore();

    // collar
    if (king) {  // ermine (white fur with black tails)
        cr->move_to(7.5, 45.5);
        cr->curve_to(12, 39.5, 18, 38.3, 24, 38.3);
        cr->curve_to(30, 38.3, 36, 39.5, 40.5, 45.5);
        set(white);
        cr->set_line_width(4.4);
        cr->stroke();
        set(ink);
        for (double t : {11.0, 16.5, 21.5, 26.5, 31.5, 37.0}) {
            double yy = 38.3 + std::pow(std::abs(t - 24) / 16.5, 2) * 7.2;
            cr->rectangle(t - 0.4, yy - 0.8, 0.8, 1.6);
        }
        cr->fill();
    } else {
        cr->move_to(16, 37.5);
        cr->line_to(24, 45);
        cr->line_to(32, 37.5);
        set(gold);
        cr->set_line_width(2);
        cr->stroke();
    }
    if (queen) {  // pearl necklace
        set(white);
        for (int i = 0; i <= 8; ++i) {
            double a = M_PI * (0.18 + 0.64 * i / 8.0);
            cr->arc(24 + 8.5 * std::cos(a), 35.5 + 6 * std::sin(a), 0.9, 0, 2 * M_PI);
            cr->fill_preserve();
            set(ink);
            cr->set_line_width(0.25);
            cr->stroke();
            set(white);
        }
    }

    // --- prop, held upright in front of the body
    if (king) {  // sword, point up, on the left
        cr->move_to(8.5, 2);
        cr->line_to(10, 6);
        cr->line_to(10, 43);
        cr->line_to(7, 43);
        cr->line_to(7, 6);
        cr->close_path();
        fill_ink(silver);
        cr->move_to(8.5, 7);
        cr->line_to(8.5, 41);
        cr->set_source_rgba(0.5, 0.55, 0.6, 0.6);
        cr->set_line_width(0.5);
        cr->stroke();
        cr->rectangle(4.5, 43, 8, 2);  // cross-guard
        fill_ink(gold);
        cr->rectangle(7.6, 45, 1.8, 7);  // grip
        fill_ink({0.40, 0.24, 0.12});
        cr->arc(8.5, 53.5, 1.5, 0, 2 * M_PI);  // pommel
        fill_ink(gold);
    } else if (jack) {  // spear on the right
        cr->rectangle(38.9, 8, 1.2, 50);
        fill_ink({0.48, 0.30, 0.14});
        cr->move_to(39.5, 1);
        cr->line_to(42, 8.5);
        cr->line_to(39.5, 10.5);
        cr->line_to(37, 8.5);
        cr->close_path();
        fill_ink(silver);
    }

    // --- neck and head
    cr->rectangle(21, 29.5, 6, 7.5);
    set(skin);
    cr->fill();
    ellipse_path(cr, 24, 22, 8, 9.6);
    fill_ink(skin);

    // face
    set(ink);
    cr->arc(21.2, 21.5, 0.9, 0, 2 * M_PI);
    cr->fill();
    cr->arc(26.8, 21.5, 0.9, 0, 2 * M_PI);
    cr->fill();
    cr->set_line_width(0.55);
    cr->move_to(19.6, 19.5);
    cr->line_to(22.7, 19.0);
    cr->move_to(25.3, 19.0);
    cr->line_to(28.4, 19.5);
    cr->move_to(24.1, 22.2);
    cr->line_to(23.3, 25.3);
    cr->line_to(24.4, 25.6);
    cr->stroke();
    cr->set_source_rgba(0.90, 0.35, 0.35, 0.28);  // cheeks
    cr->arc(20, 25, 1.6, 0, 2 * M_PI);
    cr->fill();
    cr->arc(28, 25, 1.6, 0, 2 * M_PI);
    cr->fill();

    if (king) {  // beard and moustache
        cr->move_to(16.2, 24);
        cr->curve_to(16.2, 33.5, 20.5, 38.5, 24, 39);
        cr->curve_to(27.5, 38.5, 31.8, 33.5, 31.8, 24);
        cr->curve_to(29.5, 29, 18.5, 29, 16.2, 24);
        cr->close_path();
        fill_ink(hair, 0.5);
        cr->move_to(24, 27);
        cr->curve_to(22.5, 26.2, 20.5, 26.6, 19.5, 28.4);
        cr->move_to(24, 27);
        cr->curve_to(25.5, 26.2, 27.5, 26.6, 28.5, 28.4);
        set(hair);
        cr->set_line_width(1.4);
        cr->stroke();
    } else {
        cr->move_to(22.4, 27.6);
        cr->curve_to(23.3, 28.6, 24.7, 28.6, 25.6, 27.6);
        cr->set_source_rgb(0.80, 0.22, 0.25);
        cr->set_line_width(queen ? 1.1 : 0.8);
        cr->stroke();
    }

    // --- headwear
    if (king) {  // pointed crown with jewels
        cr->move_to(15.6, 14);
        cr->line_to(15.3, 5.5);
        cr->line_to(19, 10);
        cr->line_to(21.5, 3);
        cr->line_to(24, 9.4);
        cr->line_to(26.5, 3);
        cr->line_to(29, 10);
        cr->line_to(32.7, 5.5);
        cr->line_to(32.4, 14);
        cr->close_path();
        fill_ink(gold);
        cr->rectangle(15.4, 12.2, 17.2, 3.2);
        fill_ink(gold);
        for (auto [px, py] : {std::pair{15.3, 5.5}, {21.5, 3.0}, {26.5, 3.0}, {32.7, 5.5}}) {
            cr->arc(px, py, 1.05, 0, 2 * M_PI);
            fill_ink(gold, 0.4);
        }
        cr->arc(24, 13.8, 1.2, 0, 2 * M_PI);
        set({0.80, 0.10, 0.14});
        cr->fill();
        cr->arc(19.6, 13.8, 0.9, 0, 2 * M_PI);
        cr->arc(28.4, 13.8, 0.9, 0, 2 * M_PI);
        set({0.15, 0.35, 0.75});
        cr->fill();
    } else if (queen) {  // hair parting + tiara + earrings
        cr->move_to(15.8, 21);
        cr->curve_to(15.6, 10.8, 32.4, 10.8, 32.2, 21);
        cr->curve_to(29.5, 15, 18.5, 15, 15.8, 21);
        cr->close_path();
        fill_ink(hair, 0.5);
        cr->move_to(17.5, 13.6);
        cr->line_to(18.8, 9.6);
        cr->line_to(21.2, 11.6);
        cr->line_to(24, 5.6);
        cr->line_to(26.8, 11.6);
        cr->line_to(29.2, 9.6);
        cr->line_to(30.5, 13.6);
        cr->close_path();
        fill_ink(gold, 0.5);
        cr->arc(24, 10.8, 1.05, 0, 2 * M_PI);
        set({0.80, 0.10, 0.14});
        cr->fill();
        set(gold);
        cr->arc(16.2, 25, 1, 0, 2 * M_PI);
        cr->fill();
        cr->arc(31.8, 25, 1, 0, 2 * M_PI);
        cr->fill();
    } else {  // jack: fringe, cap and feather
        cr->move_to(16, 20.5);
        cr->curve_to(16, 12, 32, 12, 32, 20.5);
        cr->curve_to(28.5, 16.8, 19.5, 16.8, 16, 20.5);
        cr->close_path();
        fill_ink(hair, 0.5);
        cr->move_to(30, 11);  // feather
        cr->curve_to(34.5, 6, 38.5, 2, 44, 1.5);
        cr->curve_to(40, 5, 36.5, 9.5, 32, 13);
        cr->close_path();
        fill_ink(white, 0.45);
        ellipse_path(cr, 24, 11.6, 10.4, 4.3);  // cap
        fill_ink(P.accent);
        cr->rectangle(15.2, 12.6, 17.6, 2.6);  // band
        fill_ink(P.robe_dark, 0.5);
        cr->arc(24, 7.8, 1.05, 0, 2 * M_PI);
        fill_ink(gold, 0.4);
    }

    // --- hands and the queen's flower
    if (king) hand(8.5, 48.5);
    if (jack) hand(39.5, 47.5);
    if (queen) {
        cr->move_to(36, 56);
        cr->curve_to(35, 50, 37, 44, 36, 39);
        set(green);
        cr->set_line_width(1);
        cr->stroke();
        ellipse_path(cr, 38.4, 44, 2.2, 1);
        set(green);
        cr->fill();
        for (int i = 0; i < 5; ++i) {
            double a = i * 2 * M_PI / 5 - M_PI / 2;
            cr->arc(36 + 2.1 * std::cos(a), 37.5 + 2.1 * std::sin(a), 1.7, 0, 2 * M_PI);
            fill_ink(P.accent, 0.35);
        }
        cr->arc(36, 37.5, 1.1, 0, 2 * M_PI);
        fill_ink(gold, 0.35);
        hand(36, 49);
    }

    // --- small suit mark in the free top corner
    bool red = c.suit == 1 || c.suit == 2;
    draw_text(cr, suit_glyph(c.suit), "Sans 9", king ? 41.5 : 6.5, 6.5, red ? 0.80 : 0.08,
              red ? 0.10 : 0.08, red ? 0.15 : 0.10);
}

void BlackjackWindow::draw_court(const Cairo::RefPtr<Cairo::Context>& cr, const Card& c,
                                 double x, double y) {
    const double pw = 48, ph = 116, hh = ph / 2;
    const double px = x + (kCardW - pw) / 2, py = y + (kCardH - ph) / 2;
    bool red = c.suit == 1 || c.suit == 2;
    Rgb frame = red ? Rgb{0.80, 0.10, 0.15} : Rgb{0.08, 0.08, 0.10};

    rounded_rect(cr, px, py, pw, ph, 4);
    cr->set_source_rgb(0.99, 0.96, 0.88);
    cr->fill();

    cr->save();
    rounded_rect(cr, px, py, pw, ph, 4);
    cr->clip();
    for (int half = 0; half < 2; ++half) {
        cr->save();
        if (half == 0) {
            cr->translate(px, py);
        } else {
            cr->translate(px + pw, py + ph);
            cr->rotate(M_PI);
        }
        cr->rectangle(0, 0, pw, hh);
        cr->clip();
        draw_court_half(cr, c);
        cr->restore();
    }
    cr->restore();

    // divider and frame
    cr->move_to(px, py + hh + 3);
    cr->line_to(px + pw, py + hh - 3);
    cr->set_source_rgb(frame.r, frame.g, frame.b);
    cr->set_line_width(0.8);
    cr->stroke();
    rounded_rect(cr, px, py, pw, ph, 4);
    cr->set_line_width(1.2);
    cr->stroke();
}
