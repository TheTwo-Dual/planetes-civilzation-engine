// ============================================================
// NetworkSystem.h - multidimensional distance and pressure resonance
// ============================================================
#ifndef CIVILIZATION_NETWORKSYSTEM_H
#define CIVILIZATION_NETWORKSYSTEM_H

#include <cstdint>
#include <string>
#include <vector>

#include "Types.h"

struct GameContext;
struct Kingdom;
struct WorldData;

namespace NetworkSystem {

std::int64_t distance_key(int a, int b);

double physical_distance(const Person& a, const Person& b);
double social_distance(const Person& a, const Person& b);
double cultural_distance(const Person& a, const Person& b);

double total_distance(const GameContext& ctx, int a, int b);

// Recompute d_ij for every living pair. Cross-kingdom pairs are invisible.
void update_distances(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn);

// Propagate pressure through dangerous pairs closer than the resonance radius.
void apply_pressure_resonance(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn);

// Find one connected dangerous group that satisfies the collective threshold.
bool find_resonance_group(const GameContext& ctx, const Kingdom& kingdom,
                          std::vector<int>& members);

// Update distances, propagate pressure, then let one qualifying group rebel.
void process_resonance(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                       const WorldData& world, int turn);

std::string resonance_cause(const GameContext& ctx, const Kingdom& kingdom,
                            const std::vector<int>& members);

}  // namespace NetworkSystem

#endif  // CIVILIZATION_NETWORKSYSTEM_H
