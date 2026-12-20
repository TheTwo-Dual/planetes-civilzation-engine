#include "FactionRng.h"

std::uint64_t FactionRng::next_u64() {
    state_ += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

double FactionRng::next_double() {
    return static_cast<double>(next_u64() >> 11) *
           (1.0 / 9007199254740992.0);
}

double FactionRng::uniform(double min_value, double max_value) {
    return min_value + (max_value - min_value) * next_double();
}

int FactionRng::uniform_int(int min_value, int max_value) {
    if (max_value <= min_value) return min_value;
    const std::uint64_t span =
        static_cast<std::uint64_t>(max_value - min_value + 1);
    return min_value + static_cast<int>(next_u64() % span);
}

std::uint64_t faction_seed(std::uint64_t sim_seed, int turn, int faction_id,
                           std::uint64_t purpose) {
    return sim_seed ^
           (static_cast<std::uint64_t>(turn) * 0x9E3779B97F4A7C15ULL) ^
           (static_cast<std::uint64_t>(faction_id) * 0xD1B54A32D192ED03ULL) ^
           purpose;
}
