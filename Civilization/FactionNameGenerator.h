// ============================================================
// FactionNameGenerator.h - deterministic FR-6A0 faction names
// ============================================================
#ifndef CIVILIZATION_FACTIONNAMEGENERATOR_H
#define CIVILIZATION_FACTIONNAMEGENERATOR_H

#include <string>
#include <vector>

#include "Faction.h"
#include "GameContext.h"
#include "Kingdom.h"

namespace FactionNameGenerator {

std::string generate(const GameContext& ctx, const Faction& faction,
                     const std::vector<Kingdom>& kingdoms, int turn);

}  // namespace FactionNameGenerator

#endif  // CIVILIZATION_FACTIONNAMEGENERATOR_H
