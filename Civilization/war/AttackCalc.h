#ifndef CIVILIZATION_WAR_ATTACKCALC_H
#define CIVILIZATION_WAR_ATTACKCALC_H

#include "war/CombatContext.h"

namespace war {

// Computes the attacker's effective attack power for one target tile.
double compute_attack_power(const CombatInputs& in);

} // namespace war

#endif
