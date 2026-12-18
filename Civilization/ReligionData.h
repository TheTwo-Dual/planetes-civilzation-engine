// ============================================================
// ReligionData.h - FR-5A3 religion archetype loading and matching
// ============================================================
#ifndef CIVILIZATION_RELIGIONDATA_H
#define CIVILIZATION_RELIGIONDATA_H

#include <array>
#include <string>
#include <vector>

#include "Constants.h"
#include "Enums.h"

struct ReligionArchetype {
    std::string id;
    std::string name;
    std::string traits;
    ReligionType family = ReligionType::PAGAN;
    std::array<double, RELIGION_DOCTRINE_DIM> values{};
    double match_radius = 0.16;
};

struct ReligionMatchResult {
    bool matched = false;
    std::string archetype_id;
    std::string name;
    double nearest_distance = 1.0e9;
    double second_distance = 1.0e9;
};

namespace ReligionData {

// Loads data/religions.txt (or CIV_RELIGIONS_PATH). Missing/invalid files
// fall back to the five built-in prototypes from the FR-5A0 document.
void load();
void reset_for_tests();

const std::vector<ReligionArchetype>& archetypes();
const ReligionArchetype* find(const std::string& id);

double distance(const std::array<double, RELIGION_DOCTRINE_DIM>& a,
                const std::array<double, RELIGION_DOCTRINE_DIM>& b);
double clamp_value(double value);
void clamp_doctrine(std::array<double, RELIGION_DOCTRINE_DIM>& doctrine);

// Nearest archetype within match_radius, with a match_margin of 0.04.
ReligionMatchResult match(
    const std::array<double, RELIGION_DOCTRINE_DIM>& doctrine);

const char* family_name(ReligionType family);
bool parse_family(const std::string& text, ReligionType& out);

}  // namespace ReligionData

#endif  // CIVILIZATION_RELIGIONDATA_H
