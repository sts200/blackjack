#include "ui/blackjack_window.h"

#include <cairomm/context.h>
#include <cairomm/refptr.h>
#include <gtkmm/enums.h>
#include <gtkmm/object.h>
#include <pangomm/fontdescription.h>
#include <sigc++/functors/mem_fun.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "model/game.h"
#include "model/strategy.h"
#include "ui/draw_helpers.h"
#include "ui/strategy_style.h"

// ---------------------------------------------------------------- strategy chart

void BlackjackWindow::build_chart_panel() {
    chart_btn_.set_icon_name("view-grid-symbolic");
    chart_btn_.set_tooltip_text("Basic strategy chart");
    chart_btn_.add_css_class("options-btn");
    chart_btn_.set_halign(Gtk::Align::END);
    chart_btn_.set_valign(Gtk::Align::END);
    chart_btn_.set_margin_bottom(14);
    chart_btn_.set_margin_end(14 + 42 + 10);  // just left of the options button
    chart_btn_.set_focus_on_click(false);
    chart_btn_.signal_clicked().connect([this] { show_chart(!chart_panel_.get_visible()); });

    chart_panel_.add_css_class("options-panel");
    chart_panel_.set_margin_top(56);
    chart_panel_.set_margin_bottom(70);
    chart_panel_.set_margin_start(70);
    chart_panel_.set_margin_end(70);
    chart_panel_.set_visible(false);

    chart_title_.add_css_class("options-title");
    chart_title_.set_margin_top(16);
    chart_rules_.set_text("6 decks · dealer stands on soft 17 · double after split · no surrender");
    chart_rules_.add_css_class("options-hint");
    chart_area_.set_vexpand(true);
    chart_area_.set_margin(14);
    chart_area_.set_draw_func(sigc::mem_fun(*this, &BlackjackWindow::draw_chart));
    auto esc = Gtk::make_managed<Gtk::Label>("Esc to close");
    esc->add_css_class("options-hint");
    esc->set_margin_bottom(12);
    chart_panel_.append(chart_title_);
    chart_panel_.append(chart_rules_);
    chart_panel_.append(chart_area_);
    chart_panel_.append(*esc);
}

void BlackjackWindow::show_chart(bool show) {
    if (show) options_panel_.set_visible(false);
    const SurrenderRule rule = game_.next_surrender_rule();
    const char* surr = rule == SurrenderRule::Off     ? "no surrender"
                       : rule == SurrenderRule::Early ? "early surrender"
                                                      : "late surrender";
    chart_rules_.set_text(std::string("6 decks · dealer stands on soft 17 · double after split · ") +
                          surr);
    chart_panel_.set_visible(show);
    bar_.set_sensitive(!show);  // the bottom buttons are off while the chart is open
    if (show)
        chart_area_.queue_draw();  // re-mark the current hand
    else
        update_controls();
}

void BlackjackWindow::draw_chart(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    using namespace strategy;
    const SurrenderRule rule = game_.next_surrender_rule();
    const Chart ch = chart(rule);

    // Which cell matches the hand being played right now (if any)?
    Cell mark;
    if (game_.phase() == Phase::PlayerTurn && game_.active() < game_.hands().size() &&
        !game_.dealer().empty())
        mark = locate(ch, game_.hands()[game_.active()].cards, game_.dealer()[0]);

    struct Table {
        const char* title;
        const std::vector<ChartRow>* rows;
        Cell::Table which;
    };
    const Table tables[] = {{"Hard totals", &ch.hard, Cell::Table::Hard},
                            {"Soft totals", &ch.soft, Cell::Table::Soft},
                            {"Pairs", &ch.pairs, Cell::Table::Pairs}};
    const double max_rows = static_cast<double>(ch.hard.size());
    // vertical space in cell units: titles + rows + legend line(s) + note
    const double units = max_rows + (rule == SurrenderRule::Early ? 6.6 : 5.5);

    // Size cells to fit: 3 tables of (label + 10 columns) side by side.
    const double label_u = 1.9, gap_u = 1.0;
    double cell = std::min(width / (3 * (label_u + 10) + 2 * gap_u), height / units);
    cell = std::min(cell, 34.0);
    double total_w = cell * (3 * (label_u + 10) + 2 * gap_u);
    double x0 = (width - total_w) / 2;
    double y0 = std::max(cell * 0.2, (height - cell * (units - 0.4)) / 2);  // centre vertically
    int font_px = std::max(8, static_cast<int>(cell * 0.42));
    std::string font = "Sans Bold " + std::to_string(font_px * 3 / 4);
    std::string small = "Sans " + std::to_string(std::max(7, font_px * 3 / 4 - 1));

    for (const Table& T : tables) {
        int ti = static_cast<int>(&T - tables);
        double tx = x0 + ti * cell * (label_u + 10 + gap_u);
        double lw = cell * label_u;
        draw_text(cr, T.title, ("Sans Bold " + std::to_string(font_px)).c_str(),
                  tx + (lw + 10 * cell) / 2, y0 + cell * 0.5, 0.98, 0.84, 0.42);
        // dealer upcard header
        double hy = y0 + cell * 1.6;
        draw_text(cr, "Dealer", small.c_str(), tx + lw / 2, hy, 0.75, 0.72, 0.65);
        for (int c = 0; c < kColumns; ++c)
            draw_text(cr, kUpcards[c], font.c_str(), tx + lw + (c + 0.5) * cell, hy, 0.95, 0.93, 0.88);
        // rows
        const auto& rows = *T.rows;
        for (size_t r = 0; r < rows.size(); ++r) {
            double ry = y0 + cell * (2.2 + r);
            bool row_marked = T.which == mark.table && static_cast<int>(r) == mark.row;
            draw_text(cr, rows[r].label, font.c_str(), tx + lw / 2, ry + cell / 2,
                      row_marked ? 0.98 : 0.95, row_marked ? 0.84 : 0.93,
                      row_marked ? 0.42 : 0.88);
            for (int c = 0; c < kColumns; ++c) {
                const std::string& m = rows[r].moves[c];
                Style st = style(m);
                double cx = tx + lw + c * cell;
                rounded_rect(cr, cx + 1, ry + 1, cell - 2, cell - 2, cell * 0.12);
                cr->set_source_rgb(st.fill.r, st.fill.g, st.fill.b);
                cr->fill();
                draw_text(cr, m, font.c_str(), cx + cell / 2, ry + cell / 2, st.text.r,
                          st.text.g, st.text.b);
            }
        }
        // outline the current hand's cell
        if (T.which == mark.table) {
            double cx = tx + lw + mark.col * cell, ry = y0 + cell * (2.2 + mark.row);
            rounded_rect(cr, cx - 1.5, ry - 1.5, cell + 3, cell + 3, cell * 0.18);
            cr->set_source_rgb(1, 1, 1);
            cr->set_line_width(3);
            cr->stroke();
        }
    }

    // legend: only the codes that appear, wrapped onto extra lines if needed
    struct Key {
        const char* code;
        const char* text;
    };
    std::vector<Key> keys = {{"H", "Hit"},
                             {"S", "Stand"},
                             {"D", "Double, else hit"},
                             {"Ds", "Double, else stand"},
                             {"P", "Split"}};
    if (rule != SurrenderRule::Off) keys.push_back({"Rh", "Surrender, else hit"});
    if (rule == SurrenderRule::Early) {
        keys.push_back({"Rs", "Surrender, else stand"});
        keys.push_back({"Rp", "Surrender, else split"});
    }
    std::vector<double> widths;
    for (const Key& k : keys) {
        auto l = table_.create_pango_layout(k.text);
        l->set_font_description(Pango::FontDescription(small));
        int w, h;
        l->get_pixel_size(w, h);
        widths.push_back(cell + 6 + w);
    }
    const double spacing = cell * 0.8;
    std::vector<std::vector<size_t>> lines(1);
    double line_w = 0;
    for (size_t i = 0; i < keys.size(); ++i) {
        double add = widths[i] + (lines.back().empty() ? 0 : spacing);
        if (!lines.back().empty() && line_w + add > width * 0.96) {
            lines.emplace_back();
            line_w = 0;
            add = widths[i];
        }
        lines.back().push_back(i);
        line_w += add;
    }
    double ly = y0 + cell * (2.2 + max_rows + 0.8);
    for (const auto& line : lines) {
        double lw_total = 0;
        for (size_t k = 0; k < line.size(); ++k) lw_total += widths[line[k]] + (k ? spacing : 0);
        double lx = (width - lw_total) / 2;
        for (size_t i : line) {
            Style st = style(keys[i].code);
            rounded_rect(cr, lx, ly - cell / 2 + 1, cell - 2, cell - 2, cell * 0.12);
            cr->set_source_rgb(st.fill.r, st.fill.g, st.fill.b);
            cr->fill();
            draw_text(cr, keys[i].code, font.c_str(), lx + cell / 2 - 1, ly, st.text.r,
                      st.text.g, st.text.b);
            draw_text(cr, keys[i].text, small.c_str(), lx + cell + 6, ly, 0.9, 0.88, 0.82,
                      false);
            lx += widths[i] + spacing;
        }
        ly += cell * 1.1;
    }
    if (mark.table != Cell::Table::None)
        draw_text(cr, "White outline = your current hand", small.c_str(), width / 2.0, ly,
                  0.75, 0.72, 0.65);
}
