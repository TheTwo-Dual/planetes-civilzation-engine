#include "war/CasualtyCalc.h"

namespace war {

CasualtyResult compute_casualties(const CasualtyInputs& in, std::mt19937& rng) {
    return detail::compute_casualties_impl(in, rng);
}

} // namespace war
