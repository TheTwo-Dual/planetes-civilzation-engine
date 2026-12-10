// ============================================================
// ArtifactSystem.h - artifact creation, transfer, lore and physics
// ============================================================
#ifndef CIVILIZATION_ARTIFACT_SYSTEM_H
#define CIVILIZATION_ARTIFACT_SYSTEM_H

#include <string>
#include <vector>

#include "Types.h"

struct GameContext;
struct Kingdom;

namespace ArtifactSystem {

// Create the founding crown and commander weapon for a new kingdom.
void seed_founding_artifacts(GameContext& ctx, Kingdom& k, int turn);

// Transfer a ruler's crown on normal succession.
void on_king_succession(GameContext& ctx, int old_king_id, int new_king_id,
                        const std::string& old_name, const std::string& new_name,
                        int turn);

// Transfer a ruler's crown after a revolution/coup.
void on_usurpation(GameContext& ctx, int old_king_id, int new_king_id,
                   const std::string& old_name, const std::string& new_name,
                   int turn);

// A rebel leader takes the old crown and the placeholder crown of the new state.
void on_rebel_usurpation(GameContext& ctx, Kingdom& mother, int old_king_id,
                         int generated_king_id, int rebel_person_id,
                         const std::string& old_name,
                         const std::string& generated_name,
                         const std::string& rebel_name, int turn);

// A capital falls: the defender's crown is carried away, or recovered by its home kingdom.
void on_capital_captured(GameContext& ctx, Kingdom& attacker, Kingdom& defender,
                         int turn);

// Mark all artifacts owned by a destroyed kingdom as ownerless.
void on_kingdom_destroyed(GameContext& ctx, Kingdom& k, int turn);

// Record a battlefield kill: winner's weapon gains blood lore and loots the
// defeated commander's weapon.
void on_commander_killed(GameContext& ctx, Kingdom& winner, Kingdom& loser,
                         int winner_person_id, int loser_person_id, int turn);

// A victorious commander's weapon drinks the blood of enemy soldiers.
void on_battle_blood(GameContext& ctx, int winner_person_id, double enemy_loss,
                     int turn);

// Return an existing weapon for the person, creating a simple one if needed.
int ensure_weapon(GameContext& ctx, int person_id, const std::string& person_name,
                  int turn);

bool crown_is_lost(const GameContext& ctx, const Kingdom& kingdom);
double martial_bonus_for_person(const GameContext& ctx, int person_id);

// Apply bloodthirst, crown weight and legitimacy pressure to one person.
void apply_person_effects(GameContext& ctx, Person& person, const Kingdom& k,
                          int turn, double& pressure, double& inertia);

// Apply the kingdom-level stability effect of a held or lost crown.
void apply_kingdom_crown_effects(GameContext& ctx, Kingdom& k, int turn);

// Destroy an artifact and record the event in history and legends.
void destroy_artifact(GameContext& ctx, int artifact_id, int turn);

// A holder was executed; violent states can consume their artifacts.
void on_holder_executed(GameContext& ctx, int person_id, int turn);

// A resonance coup is high violence: participant artifacts can be destroyed.
void on_resonance_coup(GameContext& ctx, Kingdom& kingdom,
                       const std::vector<int>& participants, int turn);

// Ownerless artifacts of extinct kingdoms can be lost to ash over time.
void process_metabolism(GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                        int turn);

}  // namespace ArtifactSystem

#endif  // CIVILIZATION_ARTIFACT_SYSTEM_H
