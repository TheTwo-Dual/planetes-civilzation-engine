// ============================================================
// DiplomacySystem.h - DiplomacySystem
// ���������ģ���� 2.0.0��C++14�������߼����
// ============================================================
#ifndef CIVILIZATION_DIPLOMACYSYSTEM_H
#define CIVILIZATION_DIPLOMACYSYSTEM_H

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

void update_diplomacy(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);
bool has_common_enemy(GameContext& ctx, const Kingdom& a, const Kingdom& b);
void update_alliances(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);
struct EventWeight {
    std::string type;
    double weight;
};
std::vector<EventWeight> build_event_pool(const Kingdom& a, const Kingdom& b, bool at_war);
void process_international_events(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);
void process_strong_aid(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);
void update_diplomacy_values(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);
void adjust_tax_rate(GameContext& ctx, Kingdom& k);

#endif // CIVILIZATION_DIPLOMACYSYSTEM_H

