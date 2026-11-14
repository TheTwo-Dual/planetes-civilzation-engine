// ============================================================
// GameCommandAdapter.h - IGameCommand implementation over GameContext
//
// The adapter is the access layer's writable door. It validates ids and
// arguments, mutates only the addressed kingdom's state, and leaves the
// state untouched when a command is rejected.
// ============================================================
#ifndef CIVILIZATION_GAMECOMMANDADAPTER_H
#define CIVILIZATION_GAMECOMMANDADAPTER_H

#include <vector>

#include "contracts/IGameCommand.h"
#include "GameContext.h"
#include "Kingdom.h"

class GameCommandAdapter : public IGameCommand {
public:
    GameCommandAdapter(GameContext& ctx, std::vector<Kingdom>& kingdoms)
        : ctx_(ctx), kingdoms_(kingdoms) {}

    CommandResult set_tax_rate(int kingdom_id, double rate) override;
    CommandResult recruit(int kingdom_id, int count,
                          TroopType type = TroopType::INFANTRY) override;
    CommandResult research(int kingdom_id, TechID tech_id) override;
    CommandResult declare_war(int attacker_id, int defender_id, int turn) override;
    CommandResult make_peace(int kingdom_a, int kingdom_b, int turn) override;
    CommandResult establish_trade_route(int from_id, int to_id, int turn) override;

private:
    Kingdom* find(int kingdom_id);
    bool valid_pair(int a, int b) const;

    GameContext& ctx_;
    std::vector<Kingdom>& kingdoms_;
};

#endif // CIVILIZATION_GAMECOMMANDADAPTER_H
