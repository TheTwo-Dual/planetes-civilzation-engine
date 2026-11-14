#include "war/ExhaustionUpdater.h"

namespace war {

double compute_exhaustion_delta(const ExhaustionInputs& in, std::mt19937& rng) {
    return detail::compute_exhaustion_delta_impl(in, rng);
}

} // namespace war
