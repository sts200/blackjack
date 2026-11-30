#include "model/bot.h"

strategy::Action basic_strategy_move(const Game& game) {
    using namespace strategy;
    Allowed allowed{game.can_double(), game.can_split(), game.can_surrender()};
    return best_action(chart(game.surrender_rule()), game.active_hand().cards, game.dealer()[0],
                       allowed);
}

Next make_move(Game& game, strategy::Action action) {
    switch (action) {
        case strategy::Action::Hit: return game.hit();
        case strategy::Action::Stand: return game.stand();
        case strategy::Action::Double: return game.double_down();
        case strategy::Action::Split: return game.split();
        case strategy::Action::Surrender: return game.surrender();
    }
    return game.stand();
}
