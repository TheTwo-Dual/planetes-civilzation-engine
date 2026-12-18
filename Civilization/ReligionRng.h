// ============================================================
// ReligionRng.h - FR-5A3 isolated SplitMix64 stream
// ============================================================
#ifndef CIVILIZATION_RELIGIONRNG_H
#define CIVILIZATION_RELIGIONRNG_H

#include <cstdint>

class ReligionRng {
public:
    explicit ReligionRng(std::uint64_t seed) : state_(seed) {}

    std::uint64_t next_u64();
    double next_double();
    double uniform(double min_value, double max_value);
    int uniform_int(int min_value, int max_value);

private:
    std::uint64_t state_;
};

// Derives a deterministic stream without touching GameContext::global_rng.
std::uint64_t religion_seed(std::uint64_t sim_seed, int turn, int religion_id,
                            std::uint64_t event_tag);

#endif  // CIVILIZATION_RELIGIONRNG_H
