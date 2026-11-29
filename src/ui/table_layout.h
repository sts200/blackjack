#pragma once

// Positions of everything on the table for a given widget size.
struct TableLayout {
    double cx, dealer_y, banner_y, player_y, bet_y, R, cyc, shoe_x, shoe_y;
};

TableLayout table_layout(int width, int height, double card_h);
