#include "ui/blackjack_window.h"

#include <cairomm/context.h>
#include <cairomm/refptr.h>
#include <cairomm/surface.h>
#include <gdkmm/memorytexture.h>
#include <gdkmm/texture.h>
#include <glibmm/bytes.h>
#include <glibmm/refptr.h>
#include <glibmm/ustring.h>
#include <gtkmm/snapshot.h>
#include <math.h>
#include <pangomm/fontdescription.h>
#include <pangomm/layout.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "model/card.h"
#include "ui/draw_helpers.h"

// ---------------------------------------------------------------- card drawing

void BlackjackWindow::draw_text(const Cairo::RefPtr<Cairo::Context>& cr, const Glib::ustring& text,
                                const char* font, double x, double y, double r, double g, double b,
                                bool center) {
    auto layout = table_.create_pango_layout(text);
    layout->set_font_description(Pango::FontDescription(font));
    int w, h;
    layout->get_pixel_size(w, h);
    cr->set_source_rgb(r, g, b);
    cr->move_to(center ? x - w / 2.0 : x, y - h / 2.0);
    layout->show_in_cairo_context(cr);
}

void BlackjackWindow::draw_card(const Cairo::RefPtr<Cairo::Context>& cr, const Card& c, double x,
                                double y) {
    // shadow
    rounded_rect(cr, x + 3, y + 4, kCardW, kCardH, 9);
    cr->set_source_rgba(0, 0, 0, 0.35);
    cr->fill();
    // face
    rounded_rect(cr, x, y, kCardW, kCardH, 9);
    cr->set_source_rgb(0.99, 0.99, 0.97);
    cr->fill_preserve();
    cr->set_source_rgb(0.75, 0.75, 0.72);
    cr->set_line_width(1);
    cr->stroke();

    bool red = c.suit == 1 || c.suit == 2;
    double r = red ? 0.80 : 0.08, g = red ? 0.10 : 0.08, b = red ? 0.15 : 0.10;
    Glib::ustring corner = Glib::ustring(rank_name(c.rank)) + "\n" + suit_glyph(c.suit);

    auto layout = table_.create_pango_layout(corner);
    layout->set_font_description(Pango::FontDescription("Sans Bold 14"));
    layout->set_alignment(Pango::Alignment::CENTER);
    int w, h;
    layout->get_pixel_size(w, h);
    cr->set_source_rgb(r, g, b);
    // top-left corner
    cr->move_to(x + 8, y + 6);
    layout->show_in_cairo_context(cr);
    // bottom-right corner, upside down
    cr->save();
    cr->translate(x + kCardW - 8, y + kCardH - 6);
    cr->rotate(M_PI);
    cr->move_to(0, 0);
    layout->show_in_cairo_context(cr);
    cr->restore();

    // centre: an illustrated portrait for J/Q/K, a large pip otherwise
    double cx = x + kCardW / 2, cy = y + kCardH / 2;
    if (c.rank >= 11) {
        draw_court(cr, c, x, y);
    } else {
        draw_text(cr, suit_glyph(c.suit), "Sans 38", cx, cy, r, g, b);
    }
}

void BlackjackWindow::draw_card_back(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y) {
    rounded_rect(cr, x + 3, y + 4, kCardW, kCardH, 9);
    cr->set_source_rgba(0, 0, 0, 0.35);
    cr->fill();
    rounded_rect(cr, x, y, kCardW, kCardH, 9);
    cr->set_source_rgb(0.98, 0.98, 0.96);
    cr->fill();
    rounded_rect(cr, x + 6, y + 6, kCardW - 12, kCardH - 12, 6);
    cr->set_source_rgb(0.12, 0.22, 0.55);
    cr->fill_preserve();
    // diagonal lattice
    cr->save();
    cr->clip();
    cr->set_source_rgba(1, 1, 1, 0.18);
    cr->set_line_width(2);
    for (double t = -kCardH; t < kCardW + kCardH; t += 12) {
        cr->move_to(x + t, y);
        cr->line_to(x + t + kCardH, y + kCardH);
        cr->move_to(x + t, y + kCardH);
        cr->line_to(x + t + kCardH, y);
    }
    cr->stroke();
    cr->restore();
}

// Rasterises the logical rectangle (x, y, w, h) drawn by `paint` into a
// texture at the screen's scale factor.
Glib::RefPtr<Gdk::Texture> BlackjackWindow::render_texture(
    double x, double y, double w, double h,
    const std::function<void(const Cairo::RefPtr<Cairo::Context>&)>& paint) {
    int scale = std::max(1, cards_.get_scale_factor());
    int pw = std::max(1, static_cast<int>(std::ceil(w * scale)));
    int ph = std::max(1, static_cast<int>(std::ceil(h * scale)));
    auto surf = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, pw, ph);
    {
        auto cr = Cairo::Context::create(surf);
        cr->scale(scale, scale);
        cr->translate(-x, -y);
        paint(cr);
    }
    surf->flush();
    int stride = surf->get_stride();
    auto bytes = Glib::Bytes::create(surf->get_data(), static_cast<std::size_t>(stride) * ph);
    return Gdk::MemoryTexture::create(pw, ph, Gdk::MemoryTexture::Format::B8G8R8A8_PREMULTIPLIED,
                                      bytes, stride);
}

void BlackjackWindow::cached_region(
    const Glib::RefPtr<Gtk::Snapshot>& snapshot, const std::string& name, std::string key,
    double x, double y, double w, double h,
    const std::function<void(const Cairo::RefPtr<Cairo::Context>&)>& paint) {
    // The key also covers position, size and scale so resizing re-renders.
    key += "|" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," +
           std::to_string(h) + "," + std::to_string(cards_.get_scale_factor());
    CachedRegion& r = regions_[name];
    if (!r.texture || r.key != key) {
        r.texture = render_texture(x, y, w, h, paint);
        r.key = std::move(key);
    }
    snapshot->append_texture(r.texture, Gdk::Graphene::Rect(x, y, w, h));
}

// Renders a card (face or back) once into a GPU texture at the screen's
// scale factor, including a margin for its drop shadow.
Glib::RefPtr<Gdk::Texture> BlackjackWindow::card_texture(const Card* card) {
    int scale = std::max(1, cards_.get_scale_factor());
    if (scale != texture_scale_) {
        textures_.assign(53, {});
        texture_scale_ = scale;
    }
    size_t idx = card ? static_cast<size_t>(card->suit * 13 + card->rank - 1) : 52;
    if (textures_[idx]) return textures_[idx];

    textures_[idx] = render_texture(-kPad, -kPad, kCardW + 2 * kPad, kCardH + 2 * kPad,
                                    [this, card](const Cairo::RefPtr<Cairo::Context>& cr) {
                                        if (card)
                                            draw_card(cr, *card, 0, 0);
                                        else
                                            draw_card_back(cr, 0, 0);
                                    });
    return textures_[idx];
}

// Draws a hand, including cards still flying in from the shoe. Each card
// travels along an eased path, rotating into place and flipping face-up
// as it lands. The dealer's hole card stays face down until revealed.
// `scale` shrinks the cards (to fit a seat); `step` is already scaled.
// `step_y` stacks the cards downwards instead (a bot's hand).
void BlackjackWindow::draw_hand(const Glib::RefPtr<Gtk::Snapshot>& snapshot, const Hand& hand,
                                const std::vector<CardAnim>& anims, double cx, double y,
                                double step, double shoe_x, double shoe_y, bool is_dealer,
                                double scale, double step_y) {
    const double t = now();
    size_t started = 0;
    while (started < anims.size() && t >= anims[started].start) ++started;

    const double cw = kCardW * scale, ch = kCardH * scale;
    double total_w = cw + step * (started == 0 ? 0 : started - 1);
    double x0 = cx - total_w / 2;
    const Gdk::Graphene::Rect bounds(-kCardW / 2 - kPad, -kCardH / 2 - kPad, kCardW + 2 * kPad,
                                     kCardH + 2 * kPad);

    for (size_t i = 0; i < started; ++i) {
        double p = std::clamp((t - anims[i].start) / kFly, 0.0, 1.0);
        double e = 1 - std::pow(1 - p, 3);  // ease-out
        double tx = x0 + i * step, ty = y + i * step_y;
        double px = shoe_x + (tx - shoe_x) * e;
        double py = shoe_y + (ty - shoe_y) * e;
        double rot = (1 - e) * -0.55;
        double lift = 1 + 0.06 * std::sin(M_PI * p);  // rises off the cloth mid-flight

        double sx;
        bool face_up;
        if (is_dealer && i == 1) {
            double q = hole_revealed_ ? std::clamp((t - flip_start_) / kFlip, 0.0, 1.0) : 0.0;
            sx = std::abs(std::cos(q * M_PI));
            face_up = q >= 0.5;
        } else {
            sx = std::abs(std::cos(p * M_PI));
            face_up = p >= 0.5;
        }
        sx = std::max(sx, 0.04);

        // gliding to a new spot after a split
        const CardAnim& a = anims[i];
        if (p >= 1 && a.move_start >= 0 && t < a.move_start + kSlide) {
            double m = std::clamp((t - a.move_start) / kSlide, 0.0, 1.0);
            m = m * m * (3 - 2 * m);  // smoothstep
            px = a.fx + (tx - a.fx) * m;
            py = a.fy + (ty - a.fy) * m;
            lift = 1 + 0.04 * std::sin(M_PI * m);
        }

        snapshot->save();
        snapshot->translate(Gdk::Graphene::Point(px + cw / 2, py + ch / 2));
        snapshot->rotate(static_cast<float>(rot * 180 / M_PI));
        snapshot->scale(static_cast<float>(sx * lift * scale), static_cast<float>(lift * scale));
        snapshot->append_texture(card_texture(face_up ? &hand[i] : nullptr), bounds);
        snapshot->restore();
    }
}

// The part of a hand the player can actually see (landed, face-up cards).
Hand BlackjackWindow::visible(const Hand& hand, const std::vector<CardAnim>& anims,
                              bool is_dealer) const {
    const double t = now();
    Hand out;
    for (size_t i = 0; i < hand.size() && i < anims.size(); ++i)
        if (face_up(anims, i, is_dealer, t)) out.push_back(hand[i]);
    return out;
}

bool BlackjackWindow::face_up(const std::vector<CardAnim>& anims, size_t i, bool is_dealer,
                              double t) const {
    if (t < anims[i].start + kFly) return false;
    if (is_dealer && i == 1) return hole_revealed_ && t >= flip_start_ + kFlip / 2;
    return true;
}
