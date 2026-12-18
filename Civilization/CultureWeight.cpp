#include "CultureWeight.h"

#include <algorithm>
#include <cmath>

#include "ReligionSystem.h"
#include <cstdint>
#include <vector>

#include "Kingdom.h"

namespace {

constexpr double kEliteCapitalMultiplier = 1.5;
constexpr double kEliteRulerMultiplier = 0.75;
constexpr double kEliteNobleMultiplier = 0.2;
constexpr double kSeparatistWeight = 5000.0;

bool has_culture(const Settlement& settlement) {
    double total = 0.0;
    for (double value : settlement.local_culture) total += std::abs(value);
    return total > 1e-9;
}

double religion_total(const std::map<ReligionType, double>& religions) {
    double total = 0.0;
    for (const auto& entry : religions) total += std::max(0.0, entry.second);
    return total;
}

const Settlement* find_settlement(const Kingdom& kingdom, int settlement_id) {
    if (settlement_id < 0) return nullptr;
    for (const Settlement& settlement : kingdom.territory.settlements) {
        if (settlement.id == settlement_id) return &settlement;
    }
    return nullptr;
}

void add_culture(std::array<double, CULTURE_DIM>& total,
                 const std::array<double, CULTURE_DIM>& values, double weight) {
    for (int i = 0; i < CULTURE_DIM; ++i) total[i] += values[i] * weight;
}

void add_religions(std::map<ReligionType, double>& total,
                   const std::map<ReligionType, double>& values,
                   double weight) {
    for (const auto& entry : values) {
        total[entry.first] += std::max(0.0, entry.second) * weight;
    }
}

}  // namespace

double CultureWeightSystem::settlement_weight(const Settlement& settlement) {
    return static_cast<double>(settlement.population) *
           (1.0 + static_cast<double>(settlement.tier) * 0.5);
}

double CultureWeightSystem::elite_settlement_weight(const Settlement& settlement) {
    return settlement_weight(settlement) *
           (settlement.is_capital ? kEliteCapitalMultiplier : 1.0);
}

double CultureWeightSystem::religion_share(const Settlement& settlement,
                                           ReligionType religion) {
    const auto it = settlement.local_religions.find(religion);
    if (it == settlement.local_religions.end()) return 0.0;
    const double total = religion_total(settlement.local_religions);
    return total > 1e-9 ? std::max(0.0, it->second) / total : 0.0;
}

double CultureWeightSystem::dominant_local_religion_share(const Settlement& settlement) {
    double best = 0.0;
    for (const auto& entry : settlement.local_religions) {
        best = std::max(best, entry.second);
    }
    const double total = religion_total(settlement.local_religions);
    return total > 1e-9 ? best / total : 0.0;
}

ReligionType CultureWeightSystem::dominant_local_religion(
    const Settlement& settlement, ReligionType fallback) {
    ReligionType best = fallback;
    double best_share = -1.0;
    for (int i = 0; i < 4; ++i) {
        const ReligionType religion = static_cast<ReligionType>(i);
        const double share = religion_share(settlement, religion);
        if (share > best_share) {
            best_share = share;
            best = religion;
        }
    }
    return best_share > 1e-9 ? best : fallback;
}

double CultureWeightSystem::heresy_rate(const Settlement& settlement,
                                        ReligionType official) {
    if (settlement.local_religions.empty()) return 0.0;
    const double share = religion_share(settlement, official);
    return std::max(0.0, std::min(1.0, 1.0 - share));
}

double CultureWeightSystem::heresy_rate(const GameContext& ctx,
                                        const Settlement& settlement,
                                        int official_religion_id) {
    return ReligionSystem::settlement_heresy_rate(
        ctx, settlement, official_religion_id);
}

double CultureWeightSystem::culture_difference(
    const std::array<double, CULTURE_DIM>& a,
    const std::array<double, CULTURE_DIM>& b) {
    double diff = 0.0;
    for (int i = 0; i < CULTURE_DIM; ++i) diff += std::abs(a[i] - b[i]);
    return std::max(0.0, std::min(1.0, diff));
}

const Settlement* CultureWeightSystem::capital_settlement(const Kingdom& kingdom) {
    for (const Settlement& settlement : kingdom.territory.settlements) {
        if (settlement.is_capital) return &settlement;
    }
    return kingdom.territory.settlements.empty() ? nullptr
                                                  : &kingdom.territory.settlements.front();
}

double CultureWeightSystem::culture_diff_to_capital(const Kingdom& kingdom,
                                                    const Settlement& settlement) {
    const Settlement* capital = capital_settlement(kingdom);
    if (capital == nullptr) return 0.0;
    if (capital == &settlement) return 0.0;

    const std::array<double, CULTURE_DIM> capital_culture =
        has_culture(*capital) ? capital->local_culture : kingdom.culture.values;
    const std::array<double, CULTURE_DIM> local_culture =
        has_culture(settlement) ? settlement.local_culture : kingdom.culture.values;
    const double base = culture_difference(local_culture, capital_culture);

    double total_weight = 0.0;
    for (const Settlement& city : kingdom.territory.settlements) {
        total_weight += settlement_weight(city);
    }
    const double average_weight = kingdom.territory.settlements.empty()
        ? 1.0
        : total_weight / static_cast<double>(kingdom.territory.settlements.size());
    const double factor = std::max(
        0.5, std::min(2.0, settlement_weight(settlement) / std::max(1.0, average_weight)));
    return std::max(0.0, std::min(1.0, base * factor));
}

void CultureWeightSystem::normalize_religion_map(
    std::map<ReligionType, double>& religions) {
    double total = 0.0;
    for (const auto& entry : religions) total += std::max(0.0, entry.second);
    if (total <= 1e-9) {
        religions.clear();
        return;
    }
    for (auto& entry : religions) {
        entry.second = std::max(0.0, entry.second) / total;
    }
}

void CultureWeightSystem::initialize_settlement_culture(Settlement& settlement,
                                                        const Kingdom& kingdom) {
    settlement.local_culture = kingdom.culture.values;
    settlement.local_religions.clear();
    settlement.local_religions[kingdom.politics.religion_type] = 1.0;
}

void CultureWeightSystem::initialize_new_settlement_culture(Settlement& settlement,
                                                            const Kingdom& kingdom) {
    if (kingdom.territory.settlements.empty()) {
        initialize_settlement_culture(settlement, kingdom);
        return;
    }

    const Settlement* nearest = nullptr;
    double best_distance = 1e18;
    const Settlement* capital = capital_settlement(kingdom);
    for (const Settlement& city : kingdom.territory.settlements) {
        const double distance =
            std::abs(settlement.pos.x - city.pos.x) +
            std::abs(settlement.pos.y - city.pos.y);
        if (distance < best_distance) {
            best_distance = distance;
            nearest = &city;
        }
    }

    settlement.local_culture = nearest != nullptr && has_culture(*nearest)
        ? nearest->local_culture : kingdom.culture.values;
    settlement.local_religions = nearest != nullptr
        ? nearest->local_religions : std::map<ReligionType, double>();
    if (settlement.local_religions.empty()) {
        settlement.local_religions[kingdom.politics.religion_type] = 1.0;
    }

    const double capital_distance = capital == nullptr ? 0.0
        : static_cast<double>(std::abs(settlement.pos.x - capital->pos.x) +
                              std::abs(settlement.pos.y - capital->pos.y));
    const double drift = std::min(0.35, 0.04 + capital_distance * 0.004);
    const std::uint32_t hash = static_cast<std::uint32_t>(settlement.pos.x) * 73856093u ^
                               static_cast<std::uint32_t>(settlement.pos.y) * 19349663u;
    for (int i = 0; i < CULTURE_DIM; ++i) {
        const double noise = (static_cast<double>((hash >> (i * 5)) & 0xFFu) / 255.0) - 0.5;
        settlement.local_culture[i] = std::max(
            0.0, std::min(1.0, settlement.local_culture[i] + noise * 2.0 * drift));
    }

    const unsigned roll = hash % 100u;
    if (roll < 28u) {
        const ReligionType minority = static_cast<ReligionType>((hash / 100u) % 4u);
        if (minority != kingdom.politics.religion_type) {
            settlement.local_religions.clear();
            if (roll < 10u) {
                // 远离首都的宗教边疆：异端占多数，足以形成地方正统。
                settlement.local_religions[kingdom.politics.religion_type] = 0.42;
                settlement.local_religions[minority] = 0.58;
            } else {
                settlement.local_religions[kingdom.politics.religion_type] = 0.75;
                settlement.local_religions[minority] = 0.25;
            }
        }
    }
    normalize_religion_map(settlement.local_religions);
}

std::map<ReligionType, double> CultureWeightSystem::weighted_religion_totals(
    const Kingdom& kingdom) {
    std::map<ReligionType, double> totals;
    if (kingdom.territory.settlements.empty()) return totals;

    for (const Settlement& settlement : kingdom.territory.settlements) {
        const double weight = elite_settlement_weight(settlement);
        if (settlement.local_religions.empty()) {
            totals[kingdom.politics.religion_type] += weight;
        } else {
            add_religions(totals, settlement.local_religions, weight);
        }
    }

    for (const Person& person : kingdom.notable_people) {
        if (!person.is_alive || person.kingdom_id != kingdom.id) continue;
        const Settlement* home = find_settlement(kingdom, person.settlement_id);
        if (home == nullptr) continue;
        const double elite = person.id == kingdom.ruler.person_id
            ? kEliteRulerMultiplier : (person.is_commoner ? 0.0 : kEliteNobleMultiplier);
        if (elite <= 0.0) continue;
        if (home->local_religions.empty()) {
            totals[kingdom.politics.religion_type] += settlement_weight(*home) * elite;
        } else {
            add_religions(totals, home->local_religions, settlement_weight(*home) * elite);
        }
    }
    return totals;
}

ReligionType CultureWeightSystem::dominant_religion(const Kingdom& kingdom) {
    const auto totals = weighted_religion_totals(kingdom);
    if (totals.empty()) return kingdom.politics.religion_type;
    ReligionType best = kingdom.politics.religion_type;
    double best_weight = -1.0;
    for (int i = 0; i < 4; ++i) {
        const ReligionType religion = static_cast<ReligionType>(i);
        const auto it = totals.find(religion);
        const double weight = it == totals.end() ? 0.0 : it->second;
        if (weight > best_weight) {
            best_weight = weight;
            best = religion;
        }
    }
    return best;
}

void CultureWeightSystem::recompute_official(Kingdom& kingdom) {
    if (kingdom.territory.settlements.empty()) return;

    double total_weight = 0.0;
    std::array<double, CULTURE_DIM> culture_total{};
    std::map<ReligionType, double> religion_totals;

    for (const Settlement& settlement : kingdom.territory.settlements) {
        const double weight = elite_settlement_weight(settlement);
        total_weight += weight;
        const std::array<double, CULTURE_DIM> local_culture =
            has_culture(settlement) ? settlement.local_culture : kingdom.culture.values;
        add_culture(culture_total, local_culture, weight);
        if (settlement.local_religions.empty()) {
            religion_totals[kingdom.politics.religion_type] += weight;
        } else {
            add_religions(religion_totals, settlement.local_religions, weight);
        }
    }

    for (const Person& person : kingdom.notable_people) {
        if (!person.is_alive || person.kingdom_id != kingdom.id) continue;
        const Settlement* home = find_settlement(kingdom, person.settlement_id);
        if (home == nullptr) continue;
        const double elite = person.id == kingdom.ruler.person_id
            ? kEliteRulerMultiplier : (person.is_commoner ? 0.0 : kEliteNobleMultiplier);
        if (elite <= 0.0) continue;
        const double weight = settlement_weight(*home) * elite;
        total_weight += weight;
        const std::array<double, CULTURE_DIM> local_culture =
            has_culture(*home) ? home->local_culture : kingdom.culture.values;
        add_culture(culture_total, local_culture, weight);
        if (home->local_religions.empty()) {
            religion_totals[kingdom.politics.religion_type] += weight;
        } else {
            add_religions(religion_totals, home->local_religions, weight);
        }
    }

    if (total_weight > 1e-9) {
        for (int i = 0; i < CULTURE_DIM; ++i) {
            kingdom.culture.values[i] =
                std::max(0.0, std::min(1.0, culture_total[i] / total_weight));
        }
    }
    if (!religion_totals.empty()) {
        ReligionType best = kingdom.politics.religion_type;
        double best_weight = -1.0;
        for (int i = 0; i < 4; ++i) {
            const ReligionType religion = static_cast<ReligionType>(i);
            const auto it = religion_totals.find(religion);
            const double weight = it == religion_totals.end() ? 0.0 : it->second;
            if (weight > best_weight) {
                best_weight = weight;
                best = religion;
            }
        }
        kingdom.politics.religion_type = best;
    }

    bool heresy = false;
    if (kingdom.politics.religion_type != ReligionType::HUMANIST) {
        const double major_threshold = culture_weight_separatist_threshold(kingdom);
        for (const Settlement& settlement : kingdom.territory.settlements) {
            if (settlement_weight(settlement) >= major_threshold &&
                heresy_rate(settlement, kingdom.politics.religion_type) > 0.5) {
                heresy = true;
                break;
            }
        }
    }
    kingdom.politics.has_heresy = heresy;
}

void CultureWeightSystem::blend_local_culture(
    Kingdom& kingdom, const std::array<double, CULTURE_DIM>& target, double rate) {
    rate = std::max(0.0, std::min(1.0, rate));
    if (kingdom.territory.settlements.empty()) {
        for (int i = 0; i < CULTURE_DIM; ++i) {
            kingdom.culture.values[i] = std::max(
                0.0, std::min(1.0, kingdom.culture.values[i] * (1.0 - rate) +
                                   target[i] * rate));
        }
        return;
    }
    for (Settlement& settlement : kingdom.territory.settlements) {
        for (int i = 0; i < CULTURE_DIM; ++i) {
            settlement.local_culture[i] = std::max(
                0.0, std::min(1.0, settlement.local_culture[i] * (1.0 - rate) +
                                   target[i] * rate));
        }
    }
    recompute_official(kingdom);
}

double culture_weight_separatist_threshold() {
    return kSeparatistWeight;
}

double culture_weight_separatist_threshold(const Kingdom& kingdom) {
    if (kingdom.territory.settlements.empty()) return kSeparatistWeight;
    double total = 0.0;
    for (const Settlement& settlement : kingdom.territory.settlements) {
        total += CultureWeightSystem::settlement_weight(settlement);
    }
    const double average = total / static_cast<double>(kingdom.territory.settlements.size());
    return std::max(120.0, average * 1.25);
}
