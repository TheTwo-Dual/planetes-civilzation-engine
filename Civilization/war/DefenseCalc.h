#ifndef CIVILIZATION_WAR_DEFENSECALC_H
#define CIVILIZATION_WAR_DEFENSECALC_H

#include "war/CombatContext.h"

namespace war {

// Computes the defender's effective defense power for one target tile.
double compute_defense_power(const CombatInputs& in);

} // namespace war

#endif
