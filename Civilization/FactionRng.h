// ============================================================
// FactionRng.h - FR-6A0 isolated SplitMix64 stream
// ============================================================
#ifndef CIVILIZATION_FACTIONRNG_H
#define CIVILIZATION_FACTIONRNG_H

#include <cstdint>

class FactionRng {
public:
    explicit FactionRng(std::uint64_t seed) : state_(seed) {}

    std::uint64_t next_u64();
    double next_double();
    double uniform(double min_value, double max_value);
    int uniform_int(int min_value, int max_value);

private:
    std::uint64_t state_;
};

// Derives a deterministic stream without touching GameContext::global_rng.
std::uint64_t faction_seed(std::uint64_t sim_seed, int turn, int faction_id,
                           std::uint64_t purpose);

#endif  // CIVILIZATION_FACTIONRNG_H
