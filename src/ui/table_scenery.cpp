#include "ui/blackjack_window.h"

#include <cairomm/context.h>
#include <cairomm/matrix.h>
#include <cairomm/pattern.h>
#include <cairomm/refptr.h>
#include <cairomm/surface.h>
#include <glibmm/refptr.h>
#include <glibmm/ustring.h>
#include <math.h>
#include <pangomm/fontdescription.h>
#include <pangomm/layout.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "ui/draw_helpers.h"

// ---------------------------------------------------------------- table scenery

void BlackjackWindow::draw_arc_text(const Cairo::RefPtr<Cairo::Context>& cr,
                                    const Glib::ustring& text, const char* font, double cx,
                                    double cy, double radius, double spacing, double r, double g,
                                    double b, double a) {
    Pango::FontDescription fd(font);
    std::vector<Glib::RefPtr<Pango::Layout>> glyphs;
    std::vector<double> widths;
    double total = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        auto l = table_.create_pango_layout(text.substr(i, 1));
        l->set_font_description(fd);
        int w, h;
        l->get_pixel_size(w, h);
        glyphs.push_back(l);
        widths.push_back(w);
        total += w + spacing;
    }
    total -= spacing;

    // Text runs left-to-right along the bottom of a circle centred above it.
    double angle = M_PI / 2 + total / (2 * radius);
    cr->set_source_rgba(r, g, b, a);
    for (size_t i = 0; i < glyphs.size(); ++i) {
        double mid = angle - (widths[i] / 2) / radius;
        int w, h;
        glyphs[i]->get_pixel_size(w, h);
        cr->save();
        cr->translate(cx + radius * std::cos(mid), cy + radius * std::sin(mid));
        cr->rotate(mid - M_PI / 2);
        cr->move_to(-w / 2.0, -h / 2.0);
        glyphs[i]->show_in_cairo_context(cr);
        cr->restore();
        angle -= (widths[i] + spacing) / radius;
    }
}

// The dim casino floor visible beyond the table's padded rail.
void BlackjackWindow::draw_room(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    auto bg = Cairo::LinearGradient::create(0, 0, 0, height);
    bg->add_color_stop_rgb(0, 0.10, 0.05, 0.04);
    bg->add_color_stop_rgb(1, 0.03, 0.02, 0.02);
    cr->set_source(bg);
    cr->paint();

    // out-of-focus casino lights
    std::mt19937 rng(1234);
    std::uniform_real_distribution<double> ux(0, 1);
    for (int i = 0; i < 45; ++i) {
        double x = ux(rng) * width, y = ux(rng) * height, rad = 10 + ux(rng) * 34;
        double warm = ux(rng);
        Rgb col = warm < 0.6 ? Rgb{1.0, 0.72, 0.35} : warm < 0.85 ? Rgb{1.0, 0.35, 0.25}
                                                                   : Rgb{0.45, 0.60, 1.0};
        auto glow = Cairo::RadialGradient::create(x, y, 0, x, y, rad);
        glow->add_color_stop_rgba(0, col.r, col.g, col.b, 0.22);
        glow->add_color_stop_rgba(0.7, col.r, col.g, col.b, 0.10);
        glow->add_color_stop_rgba(1, col.r, col.g, col.b, 0);
        cr->set_source(glow);
        cr->arc(x, y, rad, 0, 2 * M_PI);
        cr->fill();
    }
}

void BlackjackWindow::draw_felt(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height,
                                double cx, double cyc, double R) {
    cr->save();
    cr->rectangle(0, 0, width, height);
    cr->clip();
    cr->arc(cx, cyc, R, 0, 2 * M_PI);
    cr->clip();

    // base cloth colour with an overhead spotlight
    auto felt = Cairo::RadialGradient::create(cx, height * 0.42, 40, cx, height * 0.42,
                                              std::max(width, height) * 0.8);
    felt->add_color_stop_rgb(0, 0.06, 0.46, 0.24);
    felt->add_color_stop_rgb(0.55, 0.03, 0.33, 0.17);
    felt->add_color_stop_rgb(1, 0.01, 0.18, 0.09);
    cr->set_source(felt);
    cr->paint();

    // woven cloth texture (generated once, tiled)
    if (!felt_noise_) {
        const int n = 160;
        felt_noise_ = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, n, n);
        std::mt19937 rng(42);
        std::uniform_int_distribution<int> d(0, 255);
        unsigned char* px = felt_noise_->get_data();
        int stride = felt_noise_->get_stride();
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                int v = d(rng);
                bool light = v > 127;
                int alpha = (light ? v - 128 : 127 - v) / 6;  // 0..21, premultiplied
                unsigned char c = light ? alpha : 0;
                unsigned char* p = px + y * stride + x * 4;
                p[0] = p[1] = p[2] = c;
                p[3] = alpha;
            }
        felt_noise_->mark_dirty();
    }
    auto pat = Cairo::SurfacePattern::create(felt_noise_);
    pat->set_extend(Cairo::Pattern::Extend::REPEAT);
    cr->set_source(pat);
    cr->paint();

    // shadow cast by the rail onto the cloth
    auto edge = Cairo::RadialGradient::create(cx, cyc, R - 40, cx, cyc, R);
    edge->add_color_stop_rgba(0, 0, 0, 0, 0);
    edge->add_color_stop_rgba(1, 0, 0, 0, 0.45);
    cr->set_source(edge);
    cr->paint();

    // dealer-side edge of the table (straight wooden edge along the top)
    auto top = Cairo::LinearGradient::create(0, 0, 0, 40);
    top->add_color_stop_rgba(0, 0, 0, 0, 0.55);
    top->add_color_stop_rgba(1, 0, 0, 0, 0);
    cr->set_source(top);
    cr->rectangle(0, 0, width, 40);
    cr->fill();
    auto wood = Cairo::LinearGradient::create(0, 0, 0, 9);
    wood->add_color_stop_rgb(0, 0.20, 0.09, 0.03);
    wood->add_color_stop_rgb(0.6, 0.42, 0.22, 0.09);
    wood->add_color_stop_rgb(1, 0.16, 0.07, 0.02);
    cr->set_source(wood);
    cr->rectangle(0, 0, width, 9);
    cr->fill();

    cr->restore();
}

// A row of saddle stitching around a circle of radius r: a faint groove
// pressed into the leather, then individual slanted stitches, each with a
// small shadow and highlight. A little random jitter (fixed seed, so it is the
// same on every redraw) keeps the row from looking machine-perfect.
static void draw_stitch_row(const Cairo::RefPtr<Cairo::Context>& cr, double cx, double cy,
                            double r, int width, int height, unsigned seed) {
    // the groove the thread sits in, with a faint lit lip on its outer side
    cr->set_line_width(2.2);
    cr->set_source_rgba(0, 0, 0, 0.18);
    cr->arc(cx, cy, r, 0, 2 * M_PI);
    cr->stroke();
    cr->set_line_width(1);
    cr->set_source_rgba(1, 0.85, 0.7, 0.06);
    cr->arc(cx, cy, r + 1.6, 0, 2 * M_PI);
    cr->stroke();

    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> jitter(-1, 1);
    const double pitch = 7.5;  // distance from one stitch to the next
    const int n = static_cast<int>(2 * M_PI * r / pitch);
    const double step = 2 * M_PI / n;
    cr->set_line_cap(Cairo::Context::LineCap::ROUND);
    for (int i = 0; i < n; ++i) {
        // draw the jitter for every stitch, visible or not, so the pattern
        // doesn't shift when the window is resized
        double a = i * step + jitter(rng) * step * 0.06;
        double half = 2.3 + jitter(rng) * 0.25;    // half the stitch length
        double slant = 1.4 + jitter(rng) * 0.2;   // how far the ends lean across the seam
        double shade = 0.9 + jitter(rng) * 0.08;  // thread brightness
        double px = cx + r * std::cos(a), py = cy + r * std::sin(a);
        if (px < -10 || px > width + 10 || py < -10 || py > height + 10) continue;
        double tx = -std::sin(a), ty = std::cos(a);  // along the seam
        double nx = std::cos(a), ny = std::sin(a);   // across it
        double x0 = px - tx * half - nx * slant, y0 = py - ty * half - ny * slant;
        double x1 = px + tx * half + nx * slant, y1 = py + ty * half + ny * slant;

        cr->set_line_width(1.8);  // shadow
        cr->set_source_rgba(0, 0, 0, 0.25);
        cr->move_to(x0 + 0.6, y0 + 1.0);
        cr->line_to(x1 + 0.6, y1 + 1.0);
        cr->stroke();
        cr->set_line_width(1.2);  // thread
        cr->set_source_rgba(0.80 * shade, 0.66 * shade, 0.48 * shade, 0.35);
        cr->move_to(x0, y0);
        cr->line_to(x1, y1);
        cr->stroke();
        cr->set_line_width(0.5);  // light catching the top of the thread
        cr->set_source_rgba(1, 0.95, 0.85, 0.08);
        cr->move_to(x0 - 0.2, y0 - 0.4);
        cr->line_to(x1 - 0.2, y1 - 0.4);
        cr->stroke();
    }
}

void BlackjackWindow::draw_rail(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height,
                                double cx, double cyc, double R) {
    const double inner = R, outer = R + 54;
    cr->save();
    cr->rectangle(0, 0, width, height);
    cr->clip();

    // soft drop shadow beneath the rail
    auto shadow = Cairo::RadialGradient::create(cx, cyc, outer - 4, cx, cyc, outer + 22);
    shadow->add_color_stop_rgba(0, 0, 0, 0, 0.7);
    shadow->add_color_stop_rgba(1, 0, 0, 0, 0);
    cr->set_source(shadow);
    cr->arc(cx, cyc, outer + 22, 0, 2 * M_PI);
    cr->arc_negative(cx, cyc, outer - 4, 2 * M_PI, 0);
    cr->fill();

    // wooden trim + padded leather armrest, shaded so it looks rounded
    auto g = Cairo::RadialGradient::create(cx, cyc, inner, cx, cyc, outer);
    g->add_color_stop_rgb(0.00, 0.30, 0.15, 0.06);
    g->add_color_stop_rgb(0.06, 0.55, 0.32, 0.13);
    g->add_color_stop_rgb(0.15, 0.22, 0.10, 0.04);
    g->add_color_stop_rgb(0.17, 0.05, 0.03, 0.03);
    g->add_color_stop_rgb(0.42, 0.24, 0.13, 0.10);
    g->add_color_stop_rgb(0.55, 0.30, 0.17, 0.13);
    g->add_color_stop_rgb(0.80, 0.12, 0.06, 0.05);
    g->add_color_stop_rgb(1.00, 0.03, 0.02, 0.02);
    cr->set_source(g);
    cr->arc(cx, cyc, outer, 0, 2 * M_PI);
    cr->arc_negative(cx, cyc, inner, 2 * M_PI, 0);
    cr->fill();

    // leather grain (the felt's noise, enlarged) and a soft sheen along the
    // crown of the padded roll, on the leather part only
    cr->save();
    cr->arc(cx, cyc, outer, 0, 2 * M_PI);
    cr->arc_negative(cx, cyc, inner + 9, 2 * M_PI, 0);
    cr->clip();
    if (felt_noise_) {
        auto grain = Cairo::SurfacePattern::create(felt_noise_);
        grain->set_extend(Cairo::Pattern::Extend::REPEAT);
        grain->set_matrix(Cairo::scaling_matrix(1 / 1.8, 1 / 1.8));
        cr->set_source(grain);
        cr->paint_with_alpha(0.6);
    }
    auto sheen = Cairo::RadialGradient::create(cx, cyc, inner + 16, cx, cyc, outer - 8);
    sheen->add_color_stop_rgba(0.0, 1, 0.9, 0.8, 0);
    sheen->add_color_stop_rgba(0.45, 1, 0.9, 0.8, 0.07);
    sheen->add_color_stop_rgba(1.0, 1, 0.9, 0.8, 0);
    cr->set_source(sheen);
    cr->paint();
    cr->restore();

    draw_stitch_row(cr, cx, cyc, inner + 13, width, height, 1);
    draw_stitch_row(cr, cx, cyc, outer - 6, width, height, 2);
    cr->restore();
}

// Card shoe on the dealer's left; its stack shrinks as cards are dealt.
void BlackjackWindow::draw_shoe(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y) {
    double fill = game_.shoe().remaining() / static_cast<double>(game_.shoe().capacity());
    cr->save();
    cr->translate(x, y);
    cr->rotate(-0.18);

    // shadow + acrylic body
    rounded_rect(cr, 4, 6, 120, 92, 10);
    cr->set_source_rgba(0, 0, 0, 0.5);
    cr->fill();
    rounded_rect(cr, 0, 0, 120, 92, 10);
    auto body = Cairo::LinearGradient::create(0, 0, 120, 92);
    body->add_color_stop_rgb(0, 0.32, 0.06, 0.06);
    body->add_color_stop_rgb(1, 0.10, 0.02, 0.02);
    cr->set_source(body);
    cr->fill();

    // cards visible inside, depth depends on how many remain
    double depth = 10 + 50 * fill;
    cr->save();
    cr->translate(14, 92 - depth - 10);
    cr->scale(0.95, depth / kCardH);
    draw_card_back(cr, 0, 0);
    cr->restore();

    // front plate with the finger slot
    cr->move_to(0, 70);
    cr->line_to(120, 70);
    cr->line_to(120, 82);
    cr->arc(110, 82, 10, 0, M_PI / 2);
    cr->line_to(10, 92);
    cr->arc(10, 82, 10, M_PI / 2, M_PI);
    cr->close_path();
    cr->set_source_rgb(0.20, 0.03, 0.03);
    cr->fill();
    ellipse_path(cr, 60, 80, 22, 6);
    cr->set_source_rgba(0, 0, 0, 0.6);
    cr->fill();
    // glossy highlight
    rounded_rect(cr, 6, 4, 108, 14, 7);
    cr->set_source_rgba(1, 1, 1, 0.08);
    cr->fill();
    cr->restore();

    // cards-left counter, level (not tilted) under the shoe:
    // "238 / 312" over "4.58 decks"
    double cx = x + 67, cy = y + 122;
    rounded_rect(cr, cx - 60, cy - 20, 120, 40, 12);
    cr->set_source_rgba(0, 0, 0, 0.45);
    cr->fill();
    const Shoe& shoe = game_.shoe();
    std::string count = std::to_string(shoe.remaining()) + " / " + std::to_string(shoe.capacity());
    draw_text(cr, count, "Sans Bold 11", cx, cy - 8, 0.95, 0.9, 0.8);
    char decks[32];
    std::snprintf(decks, sizeof decks, "%.2f decks", game_.shoe().remaining() / 52.0);
    draw_text(cr, decks, "Sans 10", cx, cy + 9, 0.8, 0.75, 0.65);
}

// Discard holder on the dealer's right; grows as cards are used.
void BlackjackWindow::draw_discard(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y) {
    int on_table = static_cast<int>(game_.dealer().size());
    for (const PlayerHand& h : game_.hands()) on_table += static_cast<int>(h.cards.size());
    int used = std::max(0, game_.shoe().capacity() - game_.shoe().remaining() - on_table);
    int layers = std::min(28, (used + 5) / 6);

    cr->save();
    cr->translate(x, y);
    cr->rotate(0.15);
    cr->scale(0.72, 0.72);
    // clear holder
    rounded_rect(cr, -10, -8, kCardW + 20, kCardH + 16, 8);
    cr->set_source_rgba(0.8, 0.9, 1.0, 0.10);
    cr->fill_preserve();
    cr->set_source_rgba(0.8, 0.9, 1.0, 0.35);
    cr->set_line_width(1.5);
    cr->stroke();
    for (int i = 0; i < layers; ++i) draw_card_back(cr, 0, -i * 0.9);
    cr->restore();
}
