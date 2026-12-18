#include "ReligionSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "Common.h"
#include "CultureWeight.h"
#include "ReligionData.h"
#include "ReligionNameGenerator.h"
#include "ReligionRng.h"

namespace {

constexpr double kDoctrineMin = 0.1;
constexpr double kDoctrineMax = 0.9;
constexpr double kRuleCap = 0.006;
constexpr double kSchismRadius = 0.22;
constexpr double kReformRadius = 0.30;

std::array<double, RELIGION_DOCTRINE_DIM> family_default_doctrine(
    ReligionType family) {
    switch (family) {
        case ReligionType::MONOTHEIST:
            return {0.88, 0.82, 0.55, 0.72, 0.45, 0.85};
        case ReligionType::POLYTHEIST:
            return {0.65, 0.55, 0.70, 0.60, 0.50, 0.55};
        case ReligionType::HUMANIST:
            return {0.18, 0.35, 0.30, 0.12, 0.30, 0.65};
        default:
            return {0.35, 0.30, 0.30, 0.25, 0.45, 0.25};
    }
}

bool has_tech(const Kingdom& kingdom, TechID tech) {
    return std::find(kingdom.tech.owned.begin(), kingdom.tech.owned.end(),
                     tech) != kingdom.tech.owned.end();
}

const Settlement* find_city(const std::vector<Kingdom>& kingdoms, int city_id) {
    if (city_id < 0) return nullptr;
    for (const Kingdom& kingdom : kingdoms) {
        for (const Settlement& city : kingdom.territory.settlements) {
            if (city.id == city_id) return &city;
        }
    }
    return nullptr;
}

const Kingdom* find_kingdom(const std::vector<Kingdom>& kingdoms,
                            int kingdom_id) {
    if (kingdom_id < 0 ||
        kingdom_id >= static_cast<int>(kingdoms.size())) {
        return nullptr;
    }
    return &kingdoms[kingdom_id];
}

std::set<std::string> existing_religion_names(const GameContext& ctx) {
    std::set<std::string> names;
    for (const ReligionInstance& instance : ctx.religion_instances) {
        names.insert(instance.name);
    }
    return names;
}

int count_archetype_instances(const GameContext& ctx,
                              const std::string& archetype_id) {
    int count = 0;
    for (const ReligionInstance& instance : ctx.religion_instances) {
        if (instance.archetype_id == archetype_id) ++count;
    }
    return count;
}

std::string child_subname(const GameContext& ctx,
                          const std::vector<Kingdom>& kingdoms,
                          const ReligionInstance& parent) {
    const Settlement* city = find_city(kingdoms, parent.origin_city_id);
    if (city != nullptr && !city->name.empty()) return city->name;
    const Kingdom* kingdom = find_kingdom(kingdoms, parent.origin_kingdom_id);
    if (kingdom != nullptr && !kingdom->name.empty()) return kingdom->name;
    int children = 0;
    for (const ReligionInstance& instance : ctx.religion_instances) {
        if (instance.parent_id == parent.id) ++children;
    }
    return "第 " + std::to_string(children + 1) + " 支";
}

std::string subname_for_archetype(const GameContext& ctx,
                                  const std::vector<Kingdom>& kingdoms,
                                  const std::string& archetype_id,
                                  int origin_city_id, int origin_kingdom_id) {
    const Settlement* city = find_city(kingdoms, origin_city_id);
    if (city != nullptr && !city->name.empty()) return city->name;
    const Kingdom* kingdom = find_kingdom(kingdoms, origin_kingdom_id);
    if (kingdom != nullptr && !kingdom->name.empty()) return kingdom->name;
    return "第 " + std::to_string(
               count_archetype_instances(ctx, archetype_id) + 1) + " 支";
}

std::string unique_name(const GameContext& ctx, const std::string& base) {
    const std::set<std::string> existing = existing_religion_names(ctx);
    if (existing.count(base) == 0) return base;
    for (int index = 2; index < 10000; ++index) {
        const std::string candidate = base + "·" + std::to_string(index);
        if (existing.count(candidate) == 0) return candidate;
    }
    return base + "·新";
}

std::pair<std::string, std::string> make_name(
    const GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn,
    int religion_id,
    const std::array<double, RELIGION_DOCTRINE_DIM>& doctrine,
    bool allow_archetype, int origin_city_id, int origin_kingdom_id) {
    if (allow_archetype) {
        const ReligionMatchResult match = ReligionData::match(doctrine);
        if (match.matched) {
            std::string name = match.name;
            if (count_archetype_instances(ctx, match.archetype_id) > 0) {
                name += "·" + subname_for_archetype(
                    ctx, kingdoms, match.archetype_id, origin_city_id,
                    origin_kingdom_id);
            }
            return {name, match.archetype_id};
        }
    }
    const std::uint64_t seed = religion_seed(
        ctx.simulation_seed, turn, religion_id, 0x4E414D45ULL);
    return {ReligionNameGenerator::generate(seed, existing_religion_names(ctx)),
            ""};
}

int append_instance(GameContext& ctx, ReligionInstance instance) {
    if (instance.id < 0) instance.id = ctx.next_religion_id++;
    if (instance.id >= ctx.next_religion_id) {
        ctx.next_religion_id = instance.id + 1;
    }
    ctx.religion_instances.push_back(instance);
    return instance.id;
}

int create_from_archetype(GameContext& ctx,
                          const std::vector<Kingdom>& kingdoms,
                          const ReligionArchetype& archetype, int turn) {
    ReligionInstance instance;
    instance.id = ctx.next_religion_id++;
    instance.family = archetype.family;
    instance.doctrine = archetype.values;
    instance.birth_doctrine = archetype.values;
    instance.born_turn = 0;
    instance.parent_id = -1;

    if (ReligionSystem::naming_enabled()) {
        instance.archetype_id = archetype.id;
        instance.name = archetype.name;
        if (count_archetype_instances(ctx, archetype.id) > 0) {
            instance.name += "·" + subname_for_archetype(
                ctx, kingdoms, archetype.id, -1, -1);
        }
    } else {
        const std::uint64_t seed = religion_seed(
            ctx.simulation_seed, turn, instance.id, 0x4E414D45ULL);
        instance.name = ReligionNameGenerator::generate(
            seed, existing_religion_names(ctx));
    }
    return append_instance(ctx, instance);
}

int best_instance_for_family(
    const GameContext& ctx, ReligionType family,
    const std::array<double, RELIGION_DOCTRINE_DIM>& doctrine_hint) {
    int best_id = -1;
    double best_distance = 1.0e9;
    for (const ReligionInstance& instance : ctx.religion_instances) {
        if (instance.family != family) continue;
        const double d = ReligionData::distance(doctrine_hint,
                                                instance.doctrine);
        if (d < best_distance ||
            (std::abs(d - best_distance) < 1e-12 && instance.id < best_id)) {
            best_distance = d;
            best_id = instance.id;
        }
    }
    return best_id;
}

int best_city_for_instance(const std::vector<Kingdom>& kingdoms, int instance_id,
                           int preferred_city_id) {
    const Settlement* preferred = find_city(kingdoms, preferred_city_id);
    if (preferred != nullptr && preferred->dominant_religion_id == instance_id) {
        return preferred->id;
    }
    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        for (const Settlement& city : kingdom.territory.settlements) {
            if (city.dominant_religion_id == instance_id) return city.id;
        }
    }
    return -1;
}

void convert_city_to_instance(std::vector<Kingdom>& kingdoms, int city_id,
                              int instance_id) {
    for (Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        for (Settlement& city : kingdom.territory.settlements) {
            if (city.id == city_id) {
                city.dominant_religion_id = instance_id;
                return;
            }
        }
    }
}

std::vector<const Kingdom*> member_kingdoms(
    const std::vector<Kingdom>& kingdoms, int religion_id) {
    std::vector<const Kingdom*> members;
    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        bool member = kingdom.official_religion_id == religion_id;
        if (!member) {
            for (const Settlement& city : kingdom.territory.settlements) {
                if (city.dominant_religion_id == religion_id) {
                    member = true;
                    break;
                }
            }
        }
        if (member) members.push_back(&kingdom);
    }
    return members;
}

bool recent_event_for_kingdom(const GameContext& ctx, EventType type,
                              int kingdom_id, int turn, int window) {
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.type != type) continue;
        if (turn - event.turn > window) continue;
        if (event.primary_kingdom_id == kingdom_id) return true;
        if (std::find(event.involved_kingdom_ids.begin(),
                      event.involved_kingdom_ids.end(),
                      kingdom_id) != event.involved_kingdom_ids.end()) {
            return true;
        }
    }
    return false;
}

void apply_rule(std::array<std::array<double, RELIGION_DOCTRINE_DIM>, 10>& rules,
                int rule, int dim, double value) {
    rules[rule][dim] += value;
}

void apply_conversion(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                      int turn) {
    if (!ReligionSystem::conversion_enabled() || turn % 5 != 0) return;
    for (Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        const ReligionInstance* official =
            ReligionSystem::find_instance(ctx, kingdom.official_religion_id);
        if (official == nullptr) continue;
        const double zeal = official->doctrine[5];
        if (zeal <= 0.55) continue;
        const double shift = std::min(0.02, (zeal - 0.5) * 0.02);
        if (shift <= 0.0) continue;
        for (Settlement& city : kingdom.territory.settlements) {
            if (city.local_religions.empty()) continue;
            const double current = city.local_religions[official->family];
            if (current >= 0.98) continue;
            for (auto& entry : city.local_religions) {
                entry.second *= (1.0 - shift);
            }
            city.local_religions[official->family] += shift;
            CultureWeightSystem::normalize_religion_map(city.local_religions);
        }
        CultureWeightSystem::recompute_official(kingdom);
    }
}

}  // namespace

namespace ReligionSystem {

namespace {
void sync_one_kingdom(GameContext& ctx, Kingdom& kingdom, int turn);
}

bool enabled() {
    return optional_feature_enabled("CIV_EMERGENT_RELIGIONS");
}

bool sub_enabled(const char* name) {
    const char* value = std::getenv(name);
    if (value == nullptr || value[0] == '\0') return true;
    return std::string(value) != "0";
}

bool drift_enabled() {
    return enabled() && sub_enabled("CIV_RELIGION_DRIFT");
}

bool conversion_enabled() {
    return enabled() && sub_enabled("CIV_RELIGION_CONVERSION");
}

bool schism_enabled() {
    return enabled() && sub_enabled("CIV_RELIGION_SCHISM");
}

bool war_enabled() {
    return enabled() && sub_enabled("CIV_RELIGION_WAR");
}

bool modifiers_enabled() {
    return enabled() && sub_enabled("CIV_RELIGION_MODIFIERS");
}

bool naming_enabled() {
    return enabled() && sub_enabled("CIV_RELIGION_NAMING");
}

void initialize(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (!enabled()) return;
    if (ctx.religion_instances.empty()) {
        ReligionData::load();
        ReligionNameGenerator::load();
        const std::vector<ReligionArchetype>& archetypes =
            ReligionData::archetypes();
        if (!archetypes.empty()) {
            for (const ReligionArchetype& archetype : archetypes) {
                create_from_archetype(ctx, kingdoms, archetype, turn);
            }
        } else {
            ensure_compat_instances(ctx);
        }
    }
    sync_identity(ctx, kingdoms, turn);
}

void ensure_compat_instances(GameContext& ctx) {
    if (!ctx.religion_instances.empty()) {
        for (const ReligionInstance& instance : ctx.religion_instances) {
            ctx.next_religion_id = std::max(ctx.next_religion_id,
                                            instance.id + 1);
        }
        return;
    }

    for (int i = 0; i < 4; ++i) {
        ReligionInstance instance;
        instance.id = ctx.next_religion_id++;
        instance.family = static_cast<ReligionType>(i);
        instance.doctrine = family_default_doctrine(instance.family);
        instance.birth_doctrine = instance.doctrine;
        instance.name = std::string(ReligionData::family_name(instance.family)) +
                        "_compat";
        instance.archetype_id.clear();
        instance.born_turn = 0;
        instance.parent_id = -1;
        instance.origin_city_id = -1;
        instance.origin_kingdom_id = -1;
        append_instance(ctx, instance);
    }
}

void sync_identity(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (!enabled()) return;
    if (ctx.religion_instances.empty()) {
        initialize(ctx, kingdoms, turn);
        return;
    }

    for (const ReligionInstance& instance : ctx.religion_instances) {
        ctx.next_religion_id = std::max(ctx.next_religion_id,
                                        instance.id + 1);
    }

    for (Kingdom& kingdom : kingdoms) {
        if (kingdom.alive) sync_one_kingdom(ctx, kingdom, turn);
    }
}

void sync_kingdom_identity(GameContext& ctx, Kingdom& kingdom, int turn) {
    if (!enabled() || !kingdom.alive) return;
    if (ctx.religion_instances.empty()) return;
    sync_one_kingdom(ctx, kingdom, turn);
}

namespace {

void sync_one_kingdom(GameContext& ctx, Kingdom& kingdom, int turn) {
    const std::array<double, RELIGION_DOCTRINE_DIM> culture_doctrine =
        culture_to_doctrine(kingdom);
    const ReligionInstance* official =
        find_instance(ctx, kingdom.official_religion_id);
    if (official == nullptr ||
        official->family != kingdom.politics.religion_type) {
        int chosen = best_instance_for_family(
            ctx, kingdom.politics.religion_type, culture_doctrine);
        if (chosen < 0) {
            const Settlement* capital = kingdom.territory.settlements.empty()
                ? nullptr : &kingdom.territory.settlements.front();
            chosen = create_independent_religion(
                ctx, kingdom, capital, turn, kingdom.politics.religion_type,
                &culture_doctrine);
        }
        kingdom.official_religion_id = chosen;
    }

    for (Settlement& city : kingdom.territory.settlements) {
        ReligionType local_family = kingdom.politics.religion_type;
        if (!city.local_religions.empty()) {
            local_family = CultureWeightSystem::dominant_local_religion(
                city, kingdom.politics.religion_type);
        }
        const ReligionInstance* current =
            find_instance(ctx, city.dominant_religion_id);
        if (current == nullptr || current->family != local_family) {
            const ReligionInstance* kingdom_official =
                find_instance(ctx, kingdom.official_religion_id);
            if (kingdom_official != nullptr &&
                kingdom_official->family == local_family) {
                city.dominant_religion_id = kingdom_official->id;
            } else {
                int chosen = best_instance_for_family(
                    ctx, local_family, culture_doctrine);
                if (chosen < 0) {
                    chosen = create_independent_religion(
                        ctx, kingdom, &city, turn, local_family,
                        &culture_doctrine);
                }
                city.dominant_religion_id = chosen;
            }
        }
    }

    for (Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != kingdom.id) continue;
        const Settlement* home = nullptr;
        for (const Settlement& city : kingdom.territory.settlements) {
            if (city.id == person.settlement_id) {
                home = &city;
                break;
            }
        }
        int desired = home != nullptr ? home->dominant_religion_id
                                      : kingdom.official_religion_id;
        ReligionInstance* current = find_instance(ctx, person.religion_id);
        if (current == nullptr) {
            person.religion_id = desired;
            current = find_instance(ctx, person.religion_id);
        }
        if (current != nullptr) person.religion_type = current->family;
    }
}

}  // namespace

void process_turn(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (!enabled()) return;
    initialize(ctx, kingdoms, turn);

    apply_conversion(ctx, kingdoms, turn);
    sync_identity(ctx, kingdoms, turn);

    if (drift_enabled() && turn % RELIGION_DRIFT_INTERVAL == 0) {
        process_doctrine_drift(ctx, kingdoms, turn);
    }
    // Same-tick ordering is deliberate: drift first, regression second.
    if (drift_enabled() && turn % 4 == 0) {
        apply_annual_regression(ctx, kingdoms, turn);
    }
    if (schism_enabled() && turn % RELIGION_DRIFT_INTERVAL == 0) {
        process_schism(ctx, kingdoms, turn);
    }
    sync_identity(ctx, kingdoms, turn);
    update_heresy_flags(ctx, kingdoms);
}

void process_doctrine_drift(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                            int turn) {
    if (!drift_enabled()) return;
    const std::map<int, ReligionStats> stats = collect_stats(ctx, kingdoms);

    std::map<int, int> city_owner;
    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        for (const Settlement& city : kingdom.territory.settlements) {
            city_owner[city.id] = kingdom.id;
        }
    }

    for (ReligionInstance& instance : ctx.religion_instances) {
        const auto stat_it = stats.find(instance.id);
        if (stat_it == stats.end() || stat_it->second.followers <= 0) continue;
        const std::vector<const Kingdom*> members =
            member_kingdoms(kingdoms, instance.id);
        if (members.empty()) continue;

        std::array<std::array<double, RELIGION_DOCTRINE_DIM>, 10> rules{};

        bool long_war = false;
        for (const Kingdom* kingdom : members) {
            for (size_t enemy = 0; enemy < ctx.warMatrix.size(); ++enemy) {
                if (static_cast<int>(enemy) == kingdom->id) continue;
                if (kingdom->id < 0 ||
                    kingdom->id >= static_cast<int>(ctx.warMatrix.size())) {
                    continue;
                }
                if (ctx.warMatrix[kingdom->id][enemy] == 0) continue;
                if (enemy >= ctx.warStateMatrix[kingdom->id].size()) continue;
                const WarState& war_state =
                    ctx.warStateMatrix[kingdom->id][enemy];
                if (kingdom->war.timer >= 3 ||
                    (war_state.start_turn >= 0 &&
                     turn - war_state.start_turn >= 20)) {
                    long_war = true;
                    break;
                }
            }
            if (long_war) break;
        }
        if (long_war) {
            apply_rule(rules, 0, 3, 0.002);  // militancy
            apply_rule(rules, 0, 1, 0.001);  // exclusivity
            apply_rule(rules, 0, 5, 0.001);  // proselytism
            apply_rule(rules, 0, 4, 0.001);  // asceticism
        }

        double trade_wealth = 0.0;
        bool has_trade = false;
        for (const TradeRoute& route : ctx.trade_routes) {
            if (!route.is_active) continue;
            const auto a = city_owner.find(route.city_a);
            const auto b = city_owner.find(route.city_b);
            bool touches_member = false;
            for (const Kingdom* kingdom : members) {
                if ((a != city_owner.end() && a->second == kingdom->id) ||
                    (b != city_owner.end() && b->second == kingdom->id)) {
                    touches_member = true;
                    break;
                }
            }
            if (touches_member) {
                has_trade = true;
                trade_wealth += route.wealth;
            }
        }
        if (has_trade && trade_wealth >= 100.0) {
            apply_rule(rules, 1, 1, -0.002);  // exclusivity
            apply_rule(rules, 1, 5, 0.002);   // proselytism
            apply_rule(rules, 1, 4, -0.001);  // asceticism
        }

        bool disaster = false;
        for (const Kingdom* kingdom : members) {
            if (kingdom->population.plague_timer > 0 ||
                kingdom->population.food <
                    static_cast<double>(kingdom->total_population()) * 0.5) {
                disaster = true;
                break;
            }
            for (const Settlement& city : kingdom->territory.settlements) {
                if (city.plague_timer > 0) {
                    disaster = true;
                    break;
                }
            }
            if (disaster) break;
            if (recent_event_for_kingdom(ctx, EventType::DISASTER, kingdom->id,
                                         turn, 20)) {
                disaster = true;
                break;
            }
        }
        if (disaster) {
            apply_rule(rules, 2, 4, 0.002);  // asceticism
            apply_rule(rules, 2, 0, 0.002);  // transcendence
            apply_rule(rules, 2, 3, -0.001); // militancy
            apply_rule(rules, 2, 5, -0.001); // proselytism
        }

        bool rational = false;
        for (const Kingdom* kingdom : members) {
            if (has_tech(*kingdom, TechID::RENAISSANCE_HUMANISM) ||
                (has_tech(*kingdom, TechID::PHILOSOPHY) &&
                 has_tech(*kingdom, TechID::LOGIC) &&
                 has_tech(*kingdom, TechID::EDUCATION))) {
                rational = true;
                break;
            }
        }
        if (rational) {
            apply_rule(rules, 3, 0, -0.002);  // transcendence
            apply_rule(rules, 3, 2, -0.002);  // hierarchy
            apply_rule(rules, 3, 1, -0.002);  // exclusivity
            apply_rule(rules, 3, 5, 0.001);   // proselytism
        }

        bool hierarchy_pressure = instance.doctrine[2] > 0.6;
        if (!hierarchy_pressure) {
            for (const Kingdom* kingdom : members) {
                if (kingdom->politics.clergy_power > 45.0) {
                    hierarchy_pressure = true;
                    break;
                }
            }
        }
        if (hierarchy_pressure) {
            apply_rule(rules, 4, 2, 0.001);  // hierarchy
            apply_rule(rules, 4, 0, 0.002);  // transcendence
            apply_rule(rules, 4, 4, 0.001);  // asceticism
            apply_rule(rules, 4, 1, 0.001);  // exclusivity
        }

        bool scripture = false;
        for (const CulturalWork& work : ctx.cultural_works) {
            if (work.type != WorkType::SCRIPTURE || work.is_destroyed) continue;
            if (turn - work.turn_created > 20) continue;
            if (work.cultural_weight < 30.0) continue;
            for (const Kingdom* kingdom : members) {
                if (work.origin_kingdom_id == kingdom->id ||
                    work.owner_kingdom_id == kingdom->id) {
                    scripture = true;
                    break;
                }
            }
            if (scripture) break;
        }
        if (scripture) {
            apply_rule(rules, 5, 1, 0.002);  // exclusivity
            apply_rule(rules, 5, 2, 0.002);  // hierarchy
            apply_rule(rules, 5, 5, 0.002);  // proselytism
            apply_rule(rules, 5, 3, 0.001);  // militancy
        }

        bool war_victory = false;
        for (const Kingdom* kingdom : members) {
            if (recent_event_for_kingdom(ctx, EventType::RELIGIOUS, kingdom->id,
                                         turn, 20)) {
                war_victory = true;
                break;
            }
        }
        if (war_victory) {
            apply_rule(rules, 6, 3, 0.002);  // militancy
            apply_rule(rules, 6, 1, 0.002);  // exclusivity
            apply_rule(rules, 6, 5, 0.001);  // proselytism
        }

        bool long_peace = true;
        for (const Kingdom* kingdom : members) {
            if (kingdom->war.timer > 0 || turn - kingdom->establish_turn < 40) {
                long_peace = false;
                break;
            }
            for (size_t enemy = 0; enemy < ctx.warMatrix.size(); ++enemy) {
                if (kingdom->id >= 0 &&
                    kingdom->id < static_cast<int>(ctx.warMatrix.size()) &&
                    ctx.warMatrix[kingdom->id][enemy] != 0) {
                    long_peace = false;
                    break;
                }
            }
            if (!long_peace) break;
        }
        if (long_peace) {
            apply_rule(rules, 7, 3, -0.002); // militancy
            apply_rule(rules, 7, 4, 0.001);  // asceticism
            apply_rule(rules, 7, 2, 0.001);  // hierarchy
        }

        bool diaspora = false;
        for (const Kingdom* kingdom : members) {
            if (recent_event_for_kingdom(ctx, EventType::MIGRATION, kingdom->id,
                                         turn, 20)) {
                diaspora = true;
                break;
            }
        }
        if (!diaspora && has_trade) diaspora = true;
        if (diaspora) {
            apply_rule(rules, 8, 5, 0.002);  // proselytism
            apply_rule(rules, 8, 1, -0.002); // exclusivity
            apply_rule(rules, 8, 2, -0.001); // hierarchy
        }

        bool clergy_rising = false;
        if (instance.doctrine[2] > 0.4) {
            for (const Kingdom* kingdom : members) {
                if (kingdom->politics.clergy_power > 55.0) {
                    clergy_rising = true;
                    break;
                }
            }
        }
        if (clergy_rising) {
            apply_rule(rules, 9, 2, 0.002);  // hierarchy
            apply_rule(rules, 9, 0, 0.001);  // transcendence
            apply_rule(rules, 9, 4, 0.001);  // asceticism
        }

        for (int dim = 0; dim < RELIGION_DOCTRINE_DIM; ++dim) {
            std::vector<double> contributions;
            for (int rule = 0; rule < 10; ++rule) {
                if (std::abs(rules[rule][dim]) > 1e-12) {
                    contributions.push_back(rules[rule][dim]);
                }
            }
            std::sort(contributions.begin(), contributions.end(),
                      [](double a, double b) {
                          return std::abs(a) > std::abs(b);
                      });
            double raw = 0.0;
            for (size_t i = 0; i < contributions.size() && i < 4; ++i) {
                raw += contributions[i];
            }
            raw = std::max(-kRuleCap, std::min(kRuleCap, raw));
            instance.doctrine[dim] = std::max(
                kDoctrineMin, std::min(kDoctrineMax,
                                       instance.doctrine[dim] + raw));
        }
    }
}

void apply_annual_regression(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                             int turn) {
    (void)kingdoms;
    (void)turn;
    if (!drift_enabled()) return;
    for (ReligionInstance& instance : ctx.religion_instances) {
        for (double& value : instance.doctrine) {
            value += (0.5 - value) * 0.003;
            value = std::max(kDoctrineMin, std::min(kDoctrineMax, value));
        }
    }
}

void process_schism(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                    int turn) {
    if (!schism_enabled()) return;
    const std::map<int, ReligionStats> stats = collect_stats(ctx, kingdoms);
    const std::int64_t population = world_population(kingdoms);
    const std::int64_t follower_threshold =
        std::max<std::int64_t>(500, population / 100);

    const size_t initial_size = ctx.religion_instances.size();
    for (size_t i = 0; i < initial_size; ++i) {
        ReligionInstance& instance = ctx.religion_instances[i];
        const double distance = ReligionData::distance(
            instance.doctrine, instance.birth_doctrine);
        if (distance >= kSchismRadius) {
            ++instance.schism_pressure;
        } else {
            instance.schism_pressure = std::max(0, instance.schism_pressure - 1);
        }

        const auto stat_it = stats.find(instance.id);
        const std::int64_t followers =
            stat_it == stats.end() ? 0 : stat_it->second.followers;
        if (instance.schism_pressure < RELIGION_SCHISM_SUSTAIN_TICKS ||
            followers < follower_threshold) {
            continue;
        }

        ReligionInstance parent = instance;
        instance.schism_pressure = 0;
        if (distance >= kReformRadius) {
            spawn_reform(ctx, kingdoms, parent, turn);
        } else {
            spawn_schism(ctx, kingdoms, parent, turn);
        }
    }
}

int spawn_schism(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                 const ReligionInstance& parent_ref, int turn) {
    const ReligionInstance parent = parent_ref;
    ReligionInstance child;
    child.id = ctx.next_religion_id++;
    child.family = parent.family;
    child.parent_id = parent.id;
    child.born_turn = turn;
    child.origin_city_id = parent.origin_city_id;
    child.origin_kingdom_id = parent.origin_kingdom_id;
    child.is_heresy = true;
    child.is_reform = false;

    ReligionRng rng(religion_seed(ctx.simulation_seed, turn, child.id,
                                  0x53434849ULL));
    child.doctrine = parent.doctrine;
    const int first = rng.uniform_int(0, RELIGION_DOCTRINE_DIM - 1);
    int second = rng.uniform_int(0, RELIGION_DOCTRINE_DIM - 2);
    if (second >= first) ++second;
    for (int dim = 0; dim < RELIGION_DOCTRINE_DIM; ++dim) {
        child.doctrine[dim] += rng.uniform(-0.05, 0.05);
    }
    child.doctrine[first] = parent.doctrine[first] +
                            (rng.next_double() < 0.5 ? -1.0 : 1.0) *
                                rng.uniform(0.03, 0.05);
    child.doctrine[second] = parent.doctrine[second] +
                             (rng.next_double() < 0.5 ? -1.0 : 1.0) *
                                 rng.uniform(0.03, 0.05);
    ReligionData::clamp_doctrine(child.doctrine);
    child.birth_doctrine = child.doctrine;

    child.name = parent.name + "·" + child_subname(ctx, kingdoms, parent);
    if (naming_enabled()) {
        const ReligionMatchResult match = ReligionData::match(child.doctrine);
        if (match.matched) child.archetype_id = match.archetype_id;
    }
    const Kingdom* origin_kingdom =
        find_kingdom(kingdoms, child.origin_kingdom_id);
    if (origin_kingdom != nullptr) {
        child.founder_person_id = origin_kingdom->ruler.person_id;
    }
    append_instance(ctx, child);

    const int city_id = best_city_for_instance(
        kingdoms, parent.id, parent.origin_city_id);
    if (city_id >= 0) convert_city_to_instance(kingdoms, city_id, child.id);

    std::ostringstream text;
    text << "【宗教分裂】" << parent.name << " 中分裂出 " << child.name
         << "，新教派拒绝母教的正统解释。";
    EventRecord event(turn, format_time(turn), EventType::RELIGIOUS,
                      child.origin_kingdom_id, text.str(), true);
    ctx.push_global_event(event);
    std::cout << "[" << turn << "] " << text.str() << std::endl;
    return child.id;
}

int spawn_reform(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                 const ReligionInstance& parent_ref, int turn) {
    const ReligionInstance parent = parent_ref;
    ReligionInstance child;
    child.id = ctx.next_religion_id++;
    child.family = parent.family;
    child.parent_id = parent.id;
    child.born_turn = turn;
    child.origin_city_id = parent.origin_city_id;
    child.origin_kingdom_id = parent.origin_kingdom_id;
    child.is_heresy = false;
    child.is_reform = true;

    ReligionRng rng(religion_seed(ctx.simulation_seed, turn, child.id,
                                  0x5245464FULL));
    child.doctrine = parent.doctrine;
    std::array<int, 3> dims = {{0, 1, 2}};
    for (int i = 0; i < 3; ++i) {
        int index = rng.uniform_int(i, RELIGION_DOCTRINE_DIM - 1);
        std::swap(dims[i], dims[index]);
    }
    for (int i = 0; i < 3; ++i) {
        const int dim = dims[i];
        if (dim == 2 && parent.doctrine[2] > 0.55) {
            child.doctrine[dim] = rng.uniform(0.2, 0.5);
        } else {
            child.doctrine[dim] = parent.doctrine[dim] +
                                  (rng.next_double() < 0.5 ? -1.0 : 1.0) *
                                      rng.uniform(0.08, 0.10);
        }
    }
    ReligionData::clamp_doctrine(child.doctrine);
    child.birth_doctrine = child.doctrine;

    child.name = unique_name(ctx, parent.name + "·改革宗");
    if (naming_enabled()) {
        const ReligionMatchResult match = ReligionData::match(child.doctrine);
        if (match.matched) child.archetype_id = match.archetype_id;
    }
    const Kingdom* origin_kingdom =
        find_kingdom(kingdoms, child.origin_kingdom_id);
    if (origin_kingdom != nullptr) {
        child.founder_person_id = origin_kingdom->ruler.person_id;
    }
    append_instance(ctx, child);

    const int city_id = best_city_for_instance(
        kingdoms, parent.id, parent.origin_city_id);
    if (city_id >= 0) convert_city_to_instance(kingdoms, city_id, child.id);

    std::ostringstream text;
    text << "【宗教改革】" << parent.name << " 爆发改革运动，"
         << child.name << " 由此诞生。";
    EventRecord event(turn, format_time(turn), EventType::RELIGIOUS,
                      child.origin_kingdom_id, text.str(), true);
    ctx.push_global_event(event);
    std::cout << "[" << turn << "] " << text.str() << std::endl;
    return child.id;
}

void update_heresy_flags(GameContext& ctx, std::vector<Kingdom>& kingdoms) {
    if (!enabled()) return;
    for (Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        const ReligionInstance* official =
            find_instance(ctx, kingdom.official_religion_id);
        if (official == nullptr) continue;
        if (official->family == ReligionType::HUMANIST) {
            kingdom.politics.has_heresy = false;
            continue;
        }
        bool heresy = false;
        const double threshold = culture_weight_separatist_threshold(kingdom);
        for (const Settlement& city : kingdom.territory.settlements) {
            if (CultureWeightSystem::settlement_weight(city) < threshold) {
                continue;
            }
            if (settlement_is_heresy(ctx, city, official->id)) {
                heresy = true;
                break;
            }
        }
        kingdom.politics.has_heresy = heresy;
    }
}

void apply_doctrine_modifiers(GameContext& ctx, Kingdom& kingdom) {
    if (!modifiers_enabled()) return;
    const ReligionInstance* instance =
        find_instance(ctx, kingdom.official_religion_id);
    if (instance == nullptr) return;

    const auto& d = instance->doctrine;
    const double hierarchy = d[2] - 0.5;
    const double militancy = d[3] - 0.5;
    const double asceticism = d[4] - 0.5;
    const double proselytism = d[5] - 0.5;
    const double transcendence = d[0] - 0.5;

    const auto bounded = [](double value) {
        return std::max(0.85, std::min(1.15, value));
    };
    const auto explicit_on = [](const char* name) {
        const char* value = std::getenv(name);
        return value != nullptr && std::string(value) == "1";
    };
    // Tax/military effects stay opt-in: even a ~1% economy shift changes
    // long-run war outcomes and collapses the 500-turn population.
    if (explicit_on("CIV_RELIGION_MOD_TAX")) {
        kingdom.mods.tax_mod *= bounded(1.0 + hierarchy * 0.06);
        kingdom.mods.gold_mod *= bounded(1.0 - hierarchy * 0.03);
    }
    if (explicit_on("CIV_RELIGION_MOD_MILITARY")) {
        kingdom.mods.military_mod *= bounded(1.0 + militancy * 0.04);
    }
    if (sub_enabled("CIV_RELIGION_MOD_RESEARCH")) {
        kingdom.mods.research_mod *=
            bounded(1.0 + (asceticism + transcendence) * 0.04);
    }
    if (sub_enabled("CIV_RELIGION_MOD_CULTURE")) {
        kingdom.mods.culture_change_mod += proselytism * 0.02;
    }
}

ReligionInstance* find_instance(GameContext& ctx, int id) {
    if (id < 0) return nullptr;
    for (ReligionInstance& instance : ctx.religion_instances) {
        if (instance.id == id) return &instance;
    }
    return nullptr;
}

const ReligionInstance* find_instance(const GameContext& ctx, int id) {
    if (id < 0) return nullptr;
    for (const ReligionInstance& instance : ctx.religion_instances) {
        if (instance.id == id) return &instance;
    }
    return nullptr;
}

std::string instance_name(const GameContext& ctx, int id,
                          ReligionType fallback_family) {
    const ReligionInstance* instance = find_instance(ctx, id);
    return instance != nullptr ? instance->name : family_label_cn(fallback_family);
}

std::string display_name(const GameContext& ctx, int id,
                         ReligionType fallback_family) {
    const ReligionInstance* instance = find_instance(ctx, id);
    if (instance == nullptr) return family_label_cn(fallback_family);
    return instance->name + "（" + family_label_cn(instance->family) + "）";
}

const char* family_label_cn(ReligionType family) {
    switch (family) {
        case ReligionType::POLYTHEIST: return "多神教";
        case ReligionType::MONOTHEIST: return "一神教";
        case ReligionType::HUMANIST: return "人文主义";
        default: return "泛灵论";
    }
}

bool same_faith(const GameContext& ctx, int a_id, int b_id) {
    return a_id >= 0 && a_id == b_id &&
           find_instance(ctx, a_id) != nullptr;
}

bool same_family(const GameContext& ctx, int a_id, int b_id) {
    const ReligionInstance* a = find_instance(ctx, a_id);
    const ReligionInstance* b = find_instance(ctx, b_id);
    return a != nullptr && b != nullptr && a->family == b->family;
}

bool is_sectarian(const GameContext& ctx, int a_id, int b_id) {
    return !same_faith(ctx, a_id, b_id) && same_family(ctx, a_id, b_id);
}

double doctrine_distance(const GameContext& ctx, int a_id, int b_id) {
    const ReligionInstance* a = find_instance(ctx, a_id);
    const ReligionInstance* b = find_instance(ctx, b_id);
    if (a == nullptr || b == nullptr) return 1.0;
    return ReligionData::distance(a->doctrine, b->doctrine);
}

double orthodoxy(const GameContext& ctx, int a_id, int b_id) {
    const ReligionInstance* a = find_instance(ctx, a_id);
    const ReligionInstance* b = find_instance(ctx, b_id);
    if (a == nullptr || b == nullptr) return 0.5;
    return (a->doctrine[1] + b->doctrine[1]) * 0.5;
}

double opinion_penalty(const GameContext& ctx, int a_id, int b_id) {
    if (same_faith(ctx, a_id, b_id)) return 0.0;
    const double orth = orthodoxy(ctx, a_id, b_id);
    if (same_family(ctx, a_id, b_id)) {
        return -10.0 - 20.0 * orth;
    }
    return -10.0 - 15.0 * orth;
}

double settlement_heresy_rate(const GameContext& ctx,
                              const Settlement& settlement,
                              int official_religion_id) {
    const ReligionInstance* official =
        find_instance(ctx, official_religion_id);
    if (official == nullptr) return 0.0;

    double official_share = 0.0;
    if (!settlement.local_religions.empty()) {
        const auto it = settlement.local_religions.find(official->family);
        if (it != settlement.local_religions.end()) {
            official_share = std::max(0.0, it->second);
        }
    } else {
        official_share = 1.0;
    }

    const ReligionInstance* dominant =
        find_instance(ctx, settlement.dominant_religion_id);
    if (dominant != nullptr && dominant->id != official->id) {
        if (dominant->family == official->family) return 1.0;
        return std::max(0.5, 1.0 - official_share);
    }
    return std::max(0.0, 1.0 - official_share);
}

bool settlement_is_heresy(const GameContext& ctx,
                          const Settlement& settlement,
                          int official_religion_id) {
    return settlement_heresy_rate(ctx, settlement, official_religion_id) > 0.5;
}

std::map<int, ReligionStats> collect_stats(
    const GameContext& ctx, const std::vector<Kingdom>& kingdoms) {
    std::map<int, ReligionStats> stats;
    for (const ReligionInstance& instance : ctx.religion_instances) {
        stats[instance.id] = ReligionStats();
    }
    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        const int official = kingdom.official_religion_id;
        if (stats.count(official) != 0) ++stats[official].kingdoms;
        for (const Settlement& city : kingdom.territory.settlements) {
            int id = city.dominant_religion_id;
            if (stats.count(id) == 0) id = official;
            if (stats.count(id) == 0) continue;
            stats[id].followers += city.population;
            ++stats[id].cities;
        }
    }
    return stats;
}

std::int64_t world_population(const std::vector<Kingdom>& kingdoms) {
    std::int64_t total = 0;
    for (const Kingdom& kingdom : kingdoms) {
        if (kingdom.alive) total += kingdom.total_population();
    }
    return total;
}

std::array<double, RELIGION_DOCTRINE_DIM> culture_to_doctrine(
    const Kingdom& kingdom) {
    const double authority = kingdom.culture.values[0];
    const double community = kingdom.culture.values[1];
    const double openness = kingdom.culture.values[2];
    const double martial = kingdom.culture.values[3];

    std::array<double, RELIGION_DOCTRINE_DIM> doctrine{};
    doctrine.fill(0.5);
    doctrine[0] = 0.5;  // transcendence: no direct culture axis
    doctrine[1] = 0.5 + (community - 0.5) * 0.10 -
                  (openness - 0.5) * 0.10;  // exclusivity
    doctrine[2] = 0.5 + (authority - 0.5) * 0.10;  // hierarchy
    doctrine[3] = 0.5 + (martial - 0.5) * 0.10;    // militancy
    doctrine[4] = 0.5;  // asceticism: no direct culture axis
    doctrine[5] = 0.5 + (community - 0.5) * 0.10 +
                  (openness - 0.5) * 0.10;  // proselytism

    if (has_tech(kingdom, TechID::MONOTHEISM)) {
        doctrine[1] += 0.02;
        doctrine[2] += 0.02;
    }
    if (has_tech(kingdom, TechID::POLYTHEISM)) {
        doctrine[1] -= 0.01;
        doctrine[5] += 0.01;
    }
    if (has_tech(kingdom, TechID::RENAISSANCE_HUMANISM)) {
        doctrine[0] -= 0.02;
        doctrine[2] -= 0.02;
    }

    if (!kingdom.territory.settlements.empty()) {
        const Biome biome = static_cast<Biome>(
            kingdom.territory.settlements.front().terrain_type);
        switch (biome) {
            case Biome::DECID_FOREST:
            case Biome::MIXED_FOREST:
            case Biome::BOREAL_FOREST:
            case Biome::RAINFOREST:
                doctrine[0] += 0.02;
                doctrine[4] += 0.02;
                break;
            case Biome::DESERT:
            case Biome::SAVANNA:
            case Biome::GRASSLAND:
                doctrine[3] += 0.02;
                break;
            default:
                break;
        }
    }
    ReligionData::clamp_doctrine(doctrine);
    return doctrine;
}

int create_independent_religion(GameContext& ctx, const Kingdom& kingdom,
                                const Settlement* origin_city, int turn,
                                ReligionType family,
                                const std::array<double, RELIGION_DOCTRINE_DIM>*
                                    doctrine_hint) {
    ReligionInstance instance;
    instance.id = ctx.next_religion_id++;
    instance.family = family;
    instance.born_turn = turn;
    instance.origin_city_id = origin_city != nullptr ? origin_city->id : -1;
    instance.origin_kingdom_id = kingdom.id;
    instance.founder_person_id = kingdom.ruler.person_id;

    std::array<double, RELIGION_DOCTRINE_DIM> doctrine =
        doctrine_hint != nullptr ? *doctrine_hint
                                 : culture_to_doctrine(kingdom);
    ReligionRng rng(religion_seed(ctx.simulation_seed, turn, instance.id,
                                  0x42495254ULL));
    for (double& value : doctrine) {
        value += rng.uniform(-0.03, 0.03);
    }
    ReligionData::clamp_doctrine(doctrine);
    instance.doctrine = doctrine;
    instance.birth_doctrine = doctrine;

    const std::pair<std::string, std::string> named = make_name(
        ctx, std::vector<Kingdom>(), turn, instance.id, doctrine,
        naming_enabled(), instance.origin_city_id, instance.origin_kingdom_id);
    instance.name = named.first;
    instance.archetype_id = named.second;
    return append_instance(ctx, instance);
}

std::string religious_war_text(const GameContext& ctx, const Kingdom& aggressor,
                               const Kingdom& target,
                               const std::string& leader_name) {
    const std::string leader =
        leader_name.empty() ? aggressor.ruler.name : leader_name;
    const std::string a_name = instance_name(
        ctx, aggressor.official_religion_id, aggressor.politics.religion_type);
    const std::string b_name = instance_name(
        ctx, target.official_religion_id, target.politics.religion_type);
    std::ostringstream text;
    if (same_family(ctx, aggressor.official_religion_id,
                    target.official_religion_id) &&
        !same_faith(ctx, aggressor.official_religion_id,
                    target.official_religion_id)) {
        text << "【同教相残】" << aggressor.name << " 的 " << a_name
             << " 斥 " << target.name << " 的 " << b_name
             << " 为异端，" << leader << " 率军讨伐。";
    } else {
        text << "【圣战】" << aggressor.name << " 的 " << a_name << " 与 "
             << target.name << " 的 " << b_name << " 势不两立，" << leader
             << " 下令宣战。";
    }
    return text.str();
}

}  // namespace ReligionSystem
