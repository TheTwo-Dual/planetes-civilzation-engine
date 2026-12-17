// ============================================================
// CultureData.h - data-driven named culture definitions
// ============================================================
#ifndef CIVILIZATION_CULTUREDATA_H
#define CIVILIZATION_CULTUREDATA_H

#include <array>
#include <string>
#include <vector>

#include "Constants.h"

struct Kingdom;

struct CultureDefinition {
    std::string id;
    std::string name;
    std::string description;
    std::array<double, CULTURE_DIM> values{{0.5, 0.5, 0.5, 0.5}};
    double food_mod = 1.0;
    double gold_mod = 1.0;
    double military_mod = 1.0;
    double research_mod = 1.0;
    double growth_mod = 1.0;
    double diplomacy_mod = 0.0;
    double culture_change_mod = 0.0;
    std::vector<std::string> traits;
};

namespace CultureData {

// Loads data/cultures.txt or CIV_CULTURES_PATH. Missing files are tolerated.
void load(const std::string& path = "");
void reset();

const std::vector<CultureDefinition>& all();
const CultureDefinition* find(const std::string& id);
std::string display_name(const std::string& id);
std::string trait_line(const std::string& id);

// Optional feature CIV_NAMED_CULTURES: assigns a registry culture to a new
// kingdom deterministically from its generated name and id.
bool assign_initial_culture(Kingdom& kingdom);

}  // namespace CultureData

#endif  // CIVILIZATION_CULTUREDATA_H
