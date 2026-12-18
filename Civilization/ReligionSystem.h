// ============================================================
// ReligionSystem.h - FR-5A3 religion instances, drift, schism
// ============================================================
#ifndef CIVILIZATION_RELIGIONSYSTEM_H
#define CIVILIZATION_RELIGIONSYSTEM_H

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Constants.h"
#include "GameContext.h"
#include "Kingdom.h"

struct ReligionStats {
    std::int64_t followers = 0;
    int cities = 0;
    int kingdoms = 0;
};

namespace ReligionSystem {

bool enabled();
bool sub_enabled(const char* name);
bool drift_enabled();
bool conversion_enabled();
bool schism_enabled();
bool war_enabled();
bool modifiers_enabled();
bool naming_enabled();

void initialize(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);
void ensure_compat_instances(GameContext& ctx);
void sync_identity(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);
void sync_kingdom_identity(GameContext& ctx, Kingdom& kingdom, int turn);
void process_turn(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

void process_doctrine_drift(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                            int turn);
void apply_annual_regression(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                             int turn);
void process_schism(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                    int turn);
void update_heresy_flags(GameContext& ctx, std::vector<Kingdom>& kingdoms);
void apply_doctrine_modifiers(GameContext& ctx, Kingdom& kingdom);

ReligionInstance* find_instance(GameContext& ctx, int id);
const ReligionInstance* find_instance(const GameContext& ctx, int id);

std::string instance_name(const GameContext& ctx, int id,
                          ReligionType fallback_family);
std::string display_name(const GameContext& ctx, int id,
                         ReligionType fallback_family);
const char* family_label_cn(ReligionType family);

bool same_faith(const GameContext& ctx, int a_id, int b_id);
bool same_family(const GameContext& ctx, int a_id, int b_id);
bool is_sectarian(const GameContext& ctx, int a_id, int b_id);
double doctrine_distance(const GameContext& ctx, int a_id, int b_id);
double orthodoxy(const GameContext& ctx, int a_id, int b_id);
double opinion_penalty(const GameContext& ctx, int a_id, int b_id);

double settlement_heresy_rate(const GameContext& ctx,
                              const Settlement& settlement,
                              int official_religion_id);
bool settlement_is_heresy(const GameContext& ctx,
                          const Settlement& settlement,
                          int official_religion_id);

std::map<int, ReligionStats> collect_stats(
    const GameContext& ctx, const std::vector<Kingdom>& kingdoms);
std::int64_t world_population(const std::vector<Kingdom>& kingdoms);

std::array<double, RELIGION_DOCTRINE_DIM> culture_to_doctrine(
    const Kingdom& kingdom);
int create_independent_religion(GameContext& ctx, const Kingdom& kingdom,
                                const Settlement* origin_city, int turn,
                                ReligionType family,
                                const std::array<double, RELIGION_DOCTRINE_DIM>*
                                    doctrine_hint = nullptr);
int spawn_schism(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                 const ReligionInstance& parent, int turn);
int spawn_reform(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                 const ReligionInstance& parent, int turn);

std::string religious_war_text(const GameContext& ctx, const Kingdom& aggressor,
                               const Kingdom& target,
                               const std::string& leader_name);

}  // namespace ReligionSystem

#endif  // CIVILIZATION_RELIGIONSYSTEM_H
