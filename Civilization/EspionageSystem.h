#ifndef CIVILIZATION_ESPIONAGE_SYSTEM_H
#define CIVILIZATION_ESPIONAGE_SYSTEM_H

#include <vector>

#include "GameContext.h"
#include "Kingdom.h"

void refresh_counter_intel(Kingdom& k);
void gain_espionage_points(Kingdom& k);
bool attempt_espionage_mission(GameContext& ctx, Kingdom& source, Kingdom& target,
                               int turn, int action_kind, bool consume_points);
void update_espionage(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

#endif
