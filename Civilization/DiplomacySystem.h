// ============================================================
// DiplomacySystem.h - DiplomacySystem
// ============================================================
#ifndef CIVILIZATION_DIPLOMACYSYSTEM_H
#define CIVILIZATION_DIPLOMACYSYSTEM_H

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

void update_diplomacy(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);

// Z23: 条约实体。签约、信任评估、年度审查与背刺都走这些入口。
int sign_treaty(GameContext& ctx, Kingdom& a, Kingdom& b, TreatyType type, int turn,
                int duration_turns = -1);
double compute_treaty_trust(const GameContext& ctx, const Kingdom& a, const Kingdom& b);
void review_treaties(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);
bool break_treaty(GameContext& ctx, Treaty& treaty, Kingdom& breaker, Kingdom& victim,
                  int turn, bool start_war = true);
void break_treaties_for_war(GameContext& ctx, Kingdom& aggressor, Kingdom& victim, int turn);
const char* treaty_type_name(TreatyType type);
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

