#pragma once
// Moves for a seat: the bots' choice (perfect basic strategy) and making a
// chosen move.

#include "model/game.h"
#include "model/strategy.h"

// The basic strategy move for the active hand, given what's allowed. For a
// bot's turn; also what the chart says for yours.
strategy::Action basic_strategy_move(const Game& game);

// Make `action` on the active hand.
Next make_move(Game& game, strategy::Action action);
