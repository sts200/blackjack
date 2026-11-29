#include "ui/table_layout.h"

#include <algorithm>

TableLayout table_layout(int width, int height, double card_h) {
    TableLayout L;
    L.cx = width / 2.0;
    L.dealer_y = 100;
    L.banner_y = L.dealer_y + card_h + 28;
    double extra = std::max(0, height - 640);
    L.player_y = 386 + extra * 0.45;
    double rail_inner_bottom = height - 26;
    L.bet_y = (L.player_y + card_h + rail_inner_bottom) / 2.0 + 4;
    // The table is a big half-circle: the dealer stands at the straight top
    // edge and the padded rail curves around the player's side.
    L.R = std::max(width * 0.78, height * 1.05);
    L.cyc = rail_inner_bottom - L.R;
    L.shoe_x = width - 165;  // just in front of the shoe's mouth
    L.shoe_y = 60;
    return L;
}
