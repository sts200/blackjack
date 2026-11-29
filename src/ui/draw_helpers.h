#pragma once
// Small cairo drawing helpers shared by the table, card and chip renderers.

#include <cairomm/context.h>
#include <cairomm/refptr.h>

struct Rgb {
    double r, g, b;
};

void rounded_rect(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y, double w, double h,
                  double r);
void ellipse_path(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y, double rx,
                  double ry);

const char* rank_name(int rank);  // "A", "2" ... "K"
const char* suit_glyph(int suit);  // ♠ ♥ ♦ ♣

// Colour of a casino chip of the given denomination.
Rgb chip_color(int denom);
// A single casino chip seen at an angle: a short cylinder with edge spots.
void draw_chip(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y, double rx, double ry,
               double thick, Rgb c);
