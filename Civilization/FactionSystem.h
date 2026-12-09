// ============================================================
// FactionSystem.h - social contact network and emergent factions
// ============================================================
#ifndef CIVILIZATION_FACTIONSYSTEM_H
#define CIVILIZATION_FACTIONSYSTEM_H

#include <string>
#include <vector>

struct GameContext;
struct Kingdom;
enum class Policy : int;

namespace FactionSystem {

// Contact-frequency matrix helpers. The key is order-independent.
int contact_key(int a, int b);
double contact_frequency(const GameContext& ctx, int a, int b);
double social_distance(const GameContext& ctx, int a, int b);

// Every turn: high-level people in the same kingdom become more familiar.
void update_contacts(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn);

// Rebuild hidden faction tags from close, equally pressured people.
void rebuild_factions(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn);

void update_social_network(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn);

// The largest faction by member count, then military weight.
bool dominant_faction(const GameContext& ctx, const Kingdom& k, int& faction_id,
                      int& policy, std::vector<int>& members, std::string& type);

// Trigger a collective coup when an out-of-power faction is under pressure.
void process_faction_actions(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

std::string faction_type_for_policy(Policy policy);

}  // namespace FactionSystem

#endif  // CIVILIZATION_FACTIONSYSTEM_H
