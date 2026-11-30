#include "ui/blackjack_window.h"

#include <cairomm/context.h>
#include <cairomm/refptr.h>
#include <gtkmm/enums.h>
#include <gtkmm/object.h>
#include <pangomm/fontdescription.h>
#include <sigc++/functors/mem_fun.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "model/card.h"
#include "ui/draw_helpers.h"
#include "ui/strategy.h"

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

    // Build the three tables for the current surrender rule.
    struct ChartRow {
        std::string label;
        std::array<std::string, 10> m;
        int lo = 0, hi = 0;  // hard totals covered by this row
    };
    auto from = [](const Row& r, int lo = 0, int hi = 0, const char* label = nullptr) {
        ChartRow c{label ? label : r.label, {}, lo, hi};
        for (int i = 0; i < 10; ++i) c.m[i] = r.moves[i];
        return c;
    };
    std::vector<ChartRow> hard, soft, pairs;
    if (rule == SurrenderRule::Early) {  // 17 and 18+ play differently vs A
        hard.push_back(from(kHard[0], 18, 21, "18+"));
        hard.push_back(from(kHard[0], 17, 17, "17"));
    } else {
        hard.push_back(from(kHard[0], 17, 21));
    }
    for (int i = 1; i <= 8; ++i) hard.push_back(from(kHard[i], 17 - i, 17 - i));  // 16 … 9
    if (rule == SurrenderRule::Early) {  // 5–7 surrender vs A, 8 doesn't
        hard.push_back(from(kHard[9], 8, 8, "8"));
        hard.push_back(from(kHard[9], 4, 7, "5–7"));
    } else {
        hard.push_back(from(kHard[9], 4, 8));
    }
    for (const Row& r : kSoft) soft.push_back(from(r));
    for (const Row& r : kPairs) pairs.push_back(from(r));

    auto hard_row = [&](int total) -> ChartRow& {
        for (ChartRow& r : hard)
            if (total >= r.lo && total <= r.hi) return r;
        return hard.back();
    };
    const int c9 = 7, c10 = 8, cA = 9;  // dealer upcard columns
    // Rh: surrender, else hit · Rs: surrender, else stand · Rp: surrender, else split
    if (rule != SurrenderRule::Off) {  // late surrender (6 decks, S17)
        hard_row(16).m[c9] = hard_row(16).m[c10] = hard_row(16).m[cA] = "Rh";
        hard_row(15).m[c10] = "Rh";
    }
    if (rule == SurrenderRule::Early) {  // early surrender adds plays vs 10 and A
        for (int t : {14, 15, 16}) hard_row(t).m[c10] = "Rh";
        for (int t : {5, 12, 13, 14, 15, 16}) hard_row(t).m[cA] = "Rh";
        hard_row(17).m[cA] = "Rs";
        // pairs rows: A,A 10s 9s 8s 7s 6s 5s 4s 3s 2s
        pairs[3].m[c10] = pairs[3].m[cA] = "Rp";  // 8,8
        pairs[4].m[c10] = pairs[4].m[cA] = "Rh";  // 7,7
        pairs[5].m[cA] = "Rh";                    // 6,6
        pairs[8].m[cA] = "Rh";                    // 3,3
    }

    // Which cell matches the hand being played right now (if any)?
    const std::vector<ChartRow>* mark_table = nullptr;
    int mark_row = -1, mark_col = -1;
    const Hand& dealer = game_.dealer();
    if (game_.phase() == Phase::PlayerTurn && game_.active() < game_.hands().size() &&
        dealer.size() >= 1) {
        const Hand& h = game_.hands()[game_.active()].cards;
        mark_col = dealer[0].rank == 1 ? 9 : std::min(dealer[0].rank, 10) - 2;
        HandValue v = evaluate(h);
        if (h.size() == 2 && std::min(h[0].rank, 10) == std::min(h[1].rank, 10)) {
            mark_table = &pairs;
            mark_row = h[0].rank == 1 ? 0 : 11 - std::min(h[0].rank, 10);
        } else if (v.soft && v.total >= 13 && v.total <= 20) {
            mark_table = &soft;
            mark_row = 20 - v.total;
        } else if (v.total <= 21) {
            mark_table = &hard;
            for (size_t i = 0; i < hard.size(); ++i)
                if (v.total >= hard[i].lo && v.total <= hard[i].hi) mark_row = static_cast<int>(i);
        }
    }

    struct Table {
        const char* title;
        const std::vector<ChartRow>* rows;
    };
    const Table tables[] = {{"Hard totals", &hard}, {"Soft totals", &soft}, {"Pairs", &pairs}};
    const char* ups[] = {"2", "3", "4", "5", "6", "7", "8", "9", "10", "A"};
    const double max_rows = static_cast<double>(hard.size());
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
        for (int c = 0; c < 10; ++c)
            draw_text(cr, ups[c], font.c_str(), tx + lw + (c + 0.5) * cell, hy, 0.95, 0.93, 0.88);
        // rows
        const auto& rows = *T.rows;
        for (size_t r = 0; r < rows.size(); ++r) {
            double ry = y0 + cell * (2.2 + r);
            bool row_marked = T.rows == mark_table && static_cast<int>(r) == mark_row;
            draw_text(cr, rows[r].label, font.c_str(), tx + lw / 2, ry + cell / 2,
                      row_marked ? 0.98 : 0.95, row_marked ? 0.84 : 0.93,
                      row_marked ? 0.42 : 0.88);
            for (int c = 0; c < 10; ++c) {
                const std::string& m = rows[r].m[c];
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
        if (T.rows == mark_table && mark_row >= 0 && mark_col >= 0) {
            double cx = tx + lw + mark_col * cell, ry = y0 + cell * (2.2 + mark_row);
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
    if (mark_table)
        draw_text(cr, "White outline = your current hand", small.c_str(), width / 2.0, ly,
                  0.75, 0.72, 0.65);
}
