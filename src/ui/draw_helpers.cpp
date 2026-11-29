#include "ui/draw_helpers.h"

#include <cairomm/context.h>
#include <cairomm/refptr.h>
#include <math.h>

#include <cmath>

void rounded_rect(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y, double w,
                         double h, double r) {
    cr->begin_new_sub_path();
    cr->arc(x + w - r, y + r, r, -M_PI / 2, 0);
    cr->arc(x + w - r, y + h - r, r, 0, M_PI / 2);
    cr->arc(x + r, y + h - r, r, M_PI / 2, M_PI);
    cr->arc(x + r, y + r, r, M_PI, 3 * M_PI / 2);
    cr->close_path();
}

const char* rank_name(int rank) {
    static const char* names[] = {"", "A", "2", "3", "4", "5", "6", "7",
                                  "8", "9", "10", "J", "Q", "K"};
    return names[rank];
}

const char* suit_glyph(int suit) {
    static const char* glyphs[] = {"♠", "♥", "♦", "♣"};
    return glyphs[suit];
}

void ellipse_path(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y, double rx,
                         double ry) {
    cr->save();
    cr->translate(x, y);
    cr->scale(rx, ry);
    cr->begin_new_sub_path();
    cr->arc(0, 0, 1, 0, 2 * M_PI);
    cr->restore();
}

Rgb chip_color(int denom) {
    switch (denom) {
        case 500: return {0.45, 0.18, 0.55};  // purple
        case 100: return {0.10, 0.10, 0.11};  // black
        case 25:  return {0.10, 0.50, 0.22};  // green
        case 5:   return {0.78, 0.12, 0.12};  // red
        default:  return {0.92, 0.92, 0.90};  // white
    }
}

// A single casino chip seen at an angle: a short cylinder with edge spots.
void draw_chip(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y, double rx,
                      double ry, double thick, Rgb c) {
    Rgb dark{c.r * 0.6, c.g * 0.6, c.b * 0.6};
    Rgb spot = (c.r + c.g + c.b > 2.4) ? Rgb{0.15, 0.30, 0.65} : Rgb{0.97, 0.97, 0.95};

    // side of the chip (front half of the cylinder)
    cr->move_to(x + rx, y);
    cr->line_to(x + rx, y + thick);
    cr->save();
    cr->translate(x, y + thick);
    cr->scale(rx, ry);
    cr->arc(0, 0, 1, 0, M_PI);
    cr->restore();
    cr->line_to(x - rx, y);
    cr->close_path();
    cr->set_source_rgb(dark.r, dark.g, dark.b);
    cr->fill();
    // edge spots on the side
    cr->set_source_rgb(spot.r, spot.g, spot.b);
    for (double a : {0.45, 1.25, 2.05, 2.85}) {
        double px = x + rx * std::cos(a);
        double py = y + ry * std::sin(a);
        double w = 4.5 * std::sin(a);
        cr->rectangle(px - w / 2, py + 0.6, w, thick - 1.2);
    }
    cr->fill();

    // top face
    ellipse_path(cr, x, y, rx, ry);
    cr->set_source_rgb(c.r, c.g, c.b);
    cr->fill();
    // rim spots
    cr->set_source_rgb(spot.r, spot.g, spot.b);
    for (int i = 0; i < 6; ++i) {
        double a0 = i * M_PI / 3;
        cr->save();
        cr->translate(x, y);
        cr->scale(rx, ry);
        cr->begin_new_sub_path();
        cr->arc(0, 0, 1.0, a0, a0 + 0.38);
        cr->arc_negative(0, 0, 0.78, a0 + 0.38, a0);
        cr->close_path();
        cr->restore();
    }
    cr->fill();
    // inner inlay ring
    ellipse_path(cr, x, y, rx * 0.55, ry * 0.55);
    cr->set_source_rgba(1, 1, 1, 0.22);
    cr->set_line_width(1.2);
    cr->stroke();
}
