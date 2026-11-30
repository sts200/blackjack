#pragma once
// The main game window: game state, input handling and all rendering.
// Its member functions are implemented across the ui/*.cpp files, grouped by
// concern (game flow, animation, card drawing, table scenery, ...).

#include <cairomm/context.h>
#include <cairomm/refptr.h>
#include <cairomm/surface.h>
#include <gdkmm/enums.h>
#include <gdkmm/frameclock.h>
#include <gdkmm/texture.h>
#include <glib.h>
#include <glibmm/refptr.h>
#include <glibmm/ustring.h>
#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/drawingarea.h>
#include <gtkmm/dropdown.h>
#include <gtkmm/enums.h>
#include <gtkmm/grid.h>
#include <gtkmm/label.h>
#include <gtkmm/overlay.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/snapshot.h>
#include <gtkmm/switch.h>
#include <gtkmm/window.h>

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "audio/audio.h"
#include "model/card.h"
#include "model/count.h"
#include "model/game.h"
#include "model/strategy.h"
#include "ui/card_layer.h"

class BlackjackWindow : public Gtk::Window {
public:
    BlackjackWindow();

private:
    static constexpr double kCardW = 96;
    static constexpr double kCardH = 136;

    // The rules and the round's state live in Game; the window animates
    // what it does and paces the round.
    Game game_;

    // player actions
    void change_bet(int delta);
    void deal();
    void hit();
    void stand();
    void double_down();
    void split();
    void surrender();
    bool can_act() const;  // your turn, and no cards are moving
    void make_move(strategy::Action action);  // on the active hand, yours or a bot's
    void bot_move();  // a bot's turn: a short pause, then its basic strategy move
    bool turn_started_ = false;  // the active hand's turn has begun (not still dealing)
    bool can_deal_now() const;  // between rounds with a bet placed, or out of chips (restart)

    // pacing the round
    void play(Next next);  // carry on with `next` once the cards in the air have landed
    void await_player();
    void next_hand();
    void start_dealer_turn();
    void dealer_step();
    void settle();
    void update_controls();

    // drawing
    // The table background, rendered once per window size into a GPU texture.
    Glib::RefPtr<Gdk::Texture> background_texture(int width, int height);
    Glib::RefPtr<Gdk::Texture> bg_texture_;
    std::string bg_key_;
    struct CardAnim {
        double start;          // when the card leaves the shoe (seconds, monotonic clock)
        bool sounded = false;  // its "deal" sound has been played
        bool counted = false;  // it has been seen face up and added to the card count
        // When hands are re-arranged (a split), a card glides from (fx, fy)
        // to its new spot starting at move_start.
        double move_start = -1;
        double fx = 0, fy = 0;
    };
    using HandAnims = std::vector<CardAnim>;  // one per card
    std::vector<std::vector<HandAnims>> seat_anims_;  // per seat, per hand (as game_.seats())
    static constexpr double kSlide = 0.28;  // seconds for cards to glide on a split
    double hand_center(size_t i, size_t n, int width) const;
    static double card_step(size_t n_hands);
    // Where a player hand is drawn: the centre of its cards, the top edge of
    // the first card, how far each card sits from the one before (across, and
    // down for a bot's stacked cards), and their size (1 = full size).
    struct Spot {
        double cx, y, step, scale;
        double width;       // room for the hand's label
        double step_y = 0;  // stacked cards: each one this much lower
        double bottom(size_t n_cards) const {  // lowest edge of the cards
            return y + kCardH * scale + step_y * (n_cards > 0 ? n_cards - 1 : 0);
        }
    };
    Spot hand_spot(size_t seat, size_t hand, int width, int height) const;
    void remember_card_positions();
    int last_w_ = 1000, last_h_ = 660;  // size of the card layer at the last draw
    void draw_layer(const Glib::RefPtr<Gtk::Snapshot>& snapshot, int width, int height);
    void draw_hand(const Glib::RefPtr<Gtk::Snapshot>& snapshot, const Hand& hand,
                   const std::vector<CardAnim>& anims, double cx, double y, double step,
                   double shoe_x, double shoe_y, bool is_dealer, double scale = 1.0,
                   double step_y = 0);
    Glib::RefPtr<Gdk::Texture> card_texture(const Card* card);  // nullptr = card back
    void redraw();
    static constexpr double kPad = 8;  // texture margin for the card's drop shadow
    std::vector<Glib::RefPtr<Gdk::Texture>> textures_;  // 52 faces + back

    // Small dynamic items (labels, chips, shoe…) are rasterised into textures
    // and only re-rendered when their content key changes.
    struct CachedRegion {
        std::string key;
        Glib::RefPtr<Gdk::Texture> texture;
    };
    std::map<std::string, CachedRegion> regions_;
    void cached_region(const Glib::RefPtr<Gtk::Snapshot>& snapshot, const std::string& name,
                       std::string key, double x, double y, double w, double h,
                       const std::function<void(const Cairo::RefPtr<Cairo::Context>&)>& paint);
    Glib::RefPtr<Gdk::Texture> render_texture(
        double x, double y, double w, double h,
        const std::function<void(const Cairo::RefPtr<Cairo::Context>&)>& paint);
    int texture_scale_ = 0;
    Hand visible(const Hand& hand, const std::vector<CardAnim>& anims, bool is_dealer) const;
    // Card i has landed face up (the hole card once it's half flipped).
    bool face_up(const std::vector<CardAnim>& anims, size_t i, bool is_dealer, double t) const;
    void draw_card(const Cairo::RefPtr<Cairo::Context>& cr, const Card& c, double x, double y);
    void draw_card_back(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y);
    void draw_court(const Cairo::RefPtr<Cairo::Context>& cr, const Card& c, double x, double y);
    void draw_court_half(const Cairo::RefPtr<Cairo::Context>& cr, const Card& c);
    void draw_text(const Cairo::RefPtr<Cairo::Context>& cr, const Glib::ustring& text,
                   const char* font, double x, double y, double r, double g, double b,
                   bool center = true);
    void draw_arc_text(const Cairo::RefPtr<Cairo::Context>& cr, const Glib::ustring& text,
                       const char* font, double cx, double cy, double radius, double spacing,
                       double r, double g, double b, double a);
    void draw_room(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height);
    void draw_felt(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height, double cx,
                   double cyc, double R);
    void draw_rail(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height, double cx,
                   double cyc, double R);
    void draw_shoe(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y);
    void draw_discard(const Cairo::RefPtr<Cairo::Context>& cr, double x, double y);
    void draw_bet_spot(const Cairo::RefPtr<Cairo::Context>& cr, double cx, double cy, int amount,
                       const std::string* editing = nullptr);

    // Typed bet entry: "/" starts, digits/Backspace edit, Enter confirms, Esc cancels.
    bool bet_editing_ = false;
    std::string bet_input_;
    bool handle_bet_entry_key(guint keyval);
    void commit_bet_input();

    // Chips moving at the end of a round: winnings come from the dealer to
    // the bet, then stake + winnings go to the balance; lost stakes go to the
    // dealer. Each chip travels from -> via (leg 1) and via -> to (leg 2).
    enum class ChipAt { Dealer, Bet, Balance };
    struct FlyChip {
        int denom;         // colour
        int value;         // added to the shown balance when it lands there
        ChipAt from, via, to;
        int from_i, via_i, to_i;  // position in the stack at each place
        double t1 = -1;    // leg 1 start; -1 = starts out sitting at `via`
        double t2 = -1;    // leg 2 start; -1 = no second leg (vanishes at `via`)
    };
    static constexpr double kChipFly = 0.24;
    std::vector<FlyChip> fly_chips_;
    double payout_start_ = 0, payout_end_ = 0;
    bool payout_bet_sounded_ = true, payout_bank_sounded_ = true;
    bool payout_has_winnings_ = false;
    void start_payout(int stake_back, int lost, int winnings);
    int shown_balance() const;
    void draw_flying_chips(const Glib::RefPtr<Gtk::Snapshot>& snapshot, int width, int height);
    Glib::RefPtr<Gdk::Texture> chip_texture(int denom);
    std::map<int, Glib::RefPtr<Gdk::Texture>> chip_textures_;

    Cairo::RefPtr<Cairo::ImageSurface> felt_noise_;
    void draw_static(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height, double cx,
                     double cyc, double R, double banner_y);

    bool on_key(guint keyval, guint keycode, Gdk::ModifierType state);

    Glib::ustring message_;  // banner text; empty = no banner
    bool hole_revealed_ = false;

    // animation
    static constexpr double kFly = 0.30;      // seconds for a card to travel from the shoe
    static constexpr double kStagger = 0.17;  // gap between consecutive cards
    static constexpr double kFlip = 0.24;     // hole-card flip duration
    static double now();
    void animate_dealt();  // send the cards the game just dealt flying from the shoe
    void when_landed(std::function<void()> fn);
    void reveal_hole();
    void after_anims(std::function<void()> fn);
    bool betting_open() const;
    void ensure_ticking();
    bool on_tick(const Glib::RefPtr<Gdk::FrameClock>& clock);
    std::vector<CardAnim> dealer_anim_;
    double next_slot_ = 0;     // earliest time the next card may leave the shoe
    double anim_end_ = 0;      // when everything queued so far has finished moving
    double flip_start_ = -1;
    bool flip_sounded_ = true;
    bool busy_ = false;        // input locked while cards are moving
    guint tick_id_ = 0;

    Audio audio_;

    Gtk::Box root_{Gtk::Orientation::VERTICAL};
    Gtk::Overlay overlay_;
    Gtk::DrawingArea table_;
    CardLayer cards_;

    // Options: a round button in the bottom-right corner opens a large panel
    // over the table (inset so the table's edges stay visible).
    Gtk::Box options_panel_{Gtk::Orientation::VERTICAL};
    Gtk::Box options_inner_{Gtk::Orientation::VERTICAL, 14};
    Gtk::Label options_title_{"Options"};
    Gtk::Switch sound_check_;
    Gtk::DropDown surrender_drop_{std::vector<Glib::ustring>{"Off", "Late", "Early"}};
    // you plus 0–6 bots
    Gtk::DropDown players_drop_{
        std::vector<Glib::ustring>{"Just you", "2", "3", "4", "5", "6", "7"}};
    Gtk::Button resume_btn_{"Resume"};
    Gtk::Button reset_btn_{"Reset balance to $1000"};
    Gtk::Button quit_btn_{"Quit"};
    Gtk::Button options_btn_;

    // Basic strategy chart: a second round button beside the options button
    // opens a panel with the hard / soft / pairs charts.
    Gtk::Button chart_btn_;
    Gtk::Box chart_panel_{Gtk::Orientation::VERTICAL, 4};
    Gtk::Label chart_title_{"Basic Strategy"};
    Gtk::Label chart_rules_;
    Gtk::DrawingArea chart_area_;
    void build_chart_panel();
    void show_chart(bool show);
    void draw_chart(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height);
    // Decision log: a panel to the right of the table listing each move made
    // and whether it matches basic strategy.
    Gtk::Box main_{Gtk::Orientation::HORIZONTAL};
    Gtk::Box log_panel_{Gtk::Orientation::VERTICAL, 6};
    Gtk::Label log_title_{"Your decisions"};
    Gtk::Label log_summary_;
    Gtk::ScrolledWindow log_scroll_;
    Gtk::Grid log_grid_;  // row 0 is the header; the newest decision is row 1
    int log_rows_ = 0, log_matches_ = 0;
    static constexpr int kLogMax = 200;  // older rows are dropped
    void build_decision_log();
    void record_decision(strategy::Action taken);  // call before the move is made
    void update_log_summary();
    // Card count (Hi-Lo), a section at the top of the side panel. Cards are
    // counted as the player gets to see them; the numbers show only when
    // switched on (C).
    Counter counter_;
    Gtk::Box count_box_{Gtk::Orientation::VERTICAL, 6};
    Gtk::Label count_title_{"Card count"};
    Gtk::Switch count_switch_;
    Gtk::Grid count_grid_;
    Gtk::Label running_value_, true_value_, decks_value_;
    void build_count_section();
    void count_landed_cards(double t);
    void update_count_labels();
    void build_options_menu();
    void show_options(bool show);
    void reset_balance();
};
