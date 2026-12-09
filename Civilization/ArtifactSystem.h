// ============================================================
// ArtifactSystem.h - artifact creation, transfer, and lore
// ============================================================
#ifndef CIVILIZATION_ARTIFACT_SYSTEM_H
#define CIVILIZATION_ARTIFACT_SYSTEM_H

#include <string>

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

// Mark all artifacts owned by a destroyed kingdom as ownerless.
void on_kingdom_destroyed(GameContext& ctx, Kingdom& k, int turn);

// Record a battlefield kill: winner's weapon gains blood lore and loots the
// defeated commander's weapon.
void on_commander_killed(GameContext& ctx, Kingdom& winner, Kingdom& loser,
                         int winner_person_id, int loser_person_id, int turn);

// Return an existing weapon for the person, creating a simple one if needed.
int ensure_weapon(GameContext& ctx, int person_id, const std::string& person_name,
                  int turn);

}  // namespace ArtifactSystem

#endif  // CIVILIZATION_ARTIFACT_SYSTEM_H
