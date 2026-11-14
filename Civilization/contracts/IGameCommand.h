// ============================================================
// IGameCommand.h - write-side contract for the game/access layer
//
// Commands are the only sanctioned way for the access layer to change
// state. Each command validates its arguments and preconditions and
// returns a CommandResult; a rejected command changes nothing.
// ============================================================
#ifndef CIVILIZATION_IGAMECOMMAND_H
#define CIVILIZATION_IGAMECOMMAND_H

#include <string>

#include "Enums.h"

enum class CommandStatus {
    Ok,
    Rejected,
    InvalidArgument,
    UnknownKingdom
};

struct CommandResult {
    CommandStatus status;
    std::string reason;

    // Defaults to Rejected: a command that forgot to set a result must never
    // be mistaken for success by the caller.
    CommandResult() : status(CommandStatus::Rejected), reason("unspecified") {}
    CommandResult(CommandStatus s, const std::string& r) : status(s), reason(r) {}

    static CommandResult ok() { return CommandResult(CommandStatus::Ok, ""); }
    static CommandResult rejected(const std::string& reason) {
        return CommandResult(CommandStatus::Rejected, reason);
    }
    static CommandResult invalid(const std::string& reason) {
        return CommandResult(CommandStatus::InvalidArgument, reason);
    }
    static CommandResult unknown_kingdom() {
        return CommandResult(CommandStatus::UnknownKingdom, "unknown kingdom");
    }

    bool success() const { return status == CommandStatus::Ok; }
};

class IGameCommand {
public:
    virtual ~IGameCommand() = default;

    virtual CommandResult set_tax_rate(int kingdom_id, double rate) = 0;
    virtual CommandResult recruit(int kingdom_id, int count,
                                  TroopType type = TroopType::INFANTRY) = 0;
    virtual CommandResult research(int kingdom_id, TechID tech_id) = 0;
    virtual CommandResult declare_war(int attacker_id, int defender_id, int turn) = 0;
    virtual CommandResult make_peace(int kingdom_a, int kingdom_b, int turn) = 0;
    virtual CommandResult establish_trade_route(int from_id, int to_id, int turn) = 0;
};

#endif // CIVILIZATION_IGAMECOMMAND_H
