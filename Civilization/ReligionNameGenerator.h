// ============================================================
// ReligionNameGenerator.h - FR-5A3 unmatched religion names
// ============================================================
#ifndef CIVILIZATION_RELIGIONNAMEGENERATOR_H
#define CIVILIZATION_RELIGIONNAMEGENERATOR_H

#include <cstdint>
#include <set>
#include <string>

namespace ReligionNameGenerator {

void load();
void reset_for_tests();

// Deterministic: same seed + same existing set produces the same name.
std::string generate(std::uint64_t seed, const std::set<std::string>& existing);

bool loaded_from_file();

}  // namespace ReligionNameGenerator

#endif  // CIVILIZATION_RELIGIONNAMEGENERATOR_H
