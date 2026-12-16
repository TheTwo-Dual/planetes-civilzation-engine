#ifndef CIVILIZATION_MEMORYUTILS_H
#define CIVILIZATION_MEMORYUTILS_H

#include <cstddef>
#include <vector>

#include "Types.h"

struct Kingdom;

// Deterministic, RNG-free memory compaction. Keeps at most `cap` entries:
//   1. strong memories (|emotion| >= MEMORY_STRONG_THRESHOLD)
//   2. one best memory per target_kingdom_id
//   3. remaining entries by |emotion|, then recency
void trim_memory_vector(std::vector<MemoryEvent>& memories, std::size_t cap);

void trim_ruler_memories(Kingdom& kingdom);
void trim_commander_memories(Commander& commander);

// Replaces the current ruler's memories with the inherited deep hatred
// (40% strength, "[传承]" prefix) from the previous ruler. Old non-hatred
// memories are discarded.
void inherit_ruler_memories(Kingdom& kingdom, int turn);

#endif // CIVILIZATION_MEMORYUTILS_H
