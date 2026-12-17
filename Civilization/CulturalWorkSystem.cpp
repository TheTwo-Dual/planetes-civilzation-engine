#include "CulturalWorkSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "Common.h"
#include "CultureWeight.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NameGenerator.h"
#include "NarrativeSystem.h"
#include "PersonSystem.h"
#include "ScriptHooks.h"
#include "SystemCalc.h"
#include "WarSystem.h"

namespace {

std::uint64_t stable_hash(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ULL;
    for (unsigned char c : text) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

bool has_tag(const Person& person, const char* needle) {
    for (const std::string& tag : person.traumas) {
        if (tag.find(needle) != std::string::npos) return true;
    }
    return false;
}

bool knows(const CulturalWork& work, int kingdom_id) {
    return std::find(work.known_kingdom_ids.begin(), work.known_kingdom_ids.end(),
                     kingdom_id) != work.known_kingdom_ids.end();
}

void add_known(CulturalWork& work, int kingdom_id) {
    if (kingdom_id < 0 || knows(work, kingdom_id)) return;
    work.known_kingdom_ids.push_back(kingdom_id);
}

const char* work_grammar_key(WorkType type) {
    switch (type) {
        case WorkType::EPIC: return "grammar.cultural_work.epic";
        case WorkType::POEM: return "grammar.cultural_work.poem";
        case WorkType::SCRIPTURE: return "grammar.cultural_work.scripture";
        case WorkType::SCULPTURE: return "grammar.cultural_work.sculpture";
    }
    return "grammar.cultural_work.poem";
}

std::string kingdom_name_by_id(const std::vector<Kingdom>* kingdoms, int id) {
    if (kingdoms == nullptr) return "";
    for (const Kingdom& kingdom : *kingdoms) {
        if (kingdom.id == id) return kingdom.name;
    }
    return "";
}

std::string person_name(const GameContext& ctx, int person_id) {
    const Person* person = ctx.find_person(person_id);
    return person == nullptr ? std::string() : person->name;
}

const Settlement* find_city(const Kingdom& kingdom, int city_id) {
    for (const Settlement& city : kingdom.territory.settlements) {
        if (city.id == city_id) return &city;
    }
    return nullptr;
}

Kingdom* kingdom_for_city(std::vector<Kingdom>& kingdoms, int city_id,
                          Settlement** city_out) {
    for (Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        for (Settlement& city : kingdom.territory.settlements) {
            if (city.id != city_id) continue;
            if (city_out != nullptr) *city_out = &city;
            return &kingdom;
        }
    }
    return nullptr;
}

void trigger_work_hook(GameContext& ctx, const std::string& hook,
                       const CulturalWork& work, Kingdom* kingdom) {
    const int old_id = ctx.active_cultural_work_id;
    ctx.active_cultural_work_id = work.id;
    Person* person = ctx.find_person(work.creator_id);
    ScriptHooks::trigger_hook(hook, ctx, person, kingdom);
    ctx.active_cultural_work_id = old_id;
}

void push_cultural_event(GameContext& ctx, int turn, int kingdom_id,
                         const std::string& name, const std::string& text,
                         const std::vector<int>& involved, int x, int y) {
    EventRecord event(turn, format_time(turn), EventType::CULTURAL,
                      kingdom_id, text, involved.size() > 1, x, y);
    event.name = name;
    event.involved_kingdom_ids = involved;
    ctx.push_global_event(event);
    std::cout << "[" << turn << "] " << text << std::endl;
}

void adjust_diplomacy(GameContext& ctx, int a, int b, double delta) {
    if (a < 0 || b < 0 || a == b) return;
    if (a >= static_cast<int>(ctx.diplomacyMatrix.size()) ||
        b >= static_cast<int>(ctx.diplomacyMatrix[a].size())) {
        return;
    }
    ctx.diplomacyMatrix[a][b] =
        std::max(Balance::DIPLOMACY_MIN,
                 std::min(Balance::DIPLOMACY_MAX,
                          ctx.diplomacyMatrix[a][b] + delta));
    ctx.diplomacyMatrix[b][a] =
        std::max(Balance::DIPLOMACY_MIN,
                 std::min(Balance::DIPLOMACY_MAX,
                          ctx.diplomacyMatrix[b][a] + delta));
}

}  // namespace

namespace CulturalWorkSystem {

double creation_cost(WorkType type) {
    switch (type) {
        case WorkType::EPIC: return Balance::ART_EPIC_COST;
        case WorkType::POEM: return Balance::ART_POEM_COST;
        case WorkType::SCRIPTURE: return Balance::ART_SCRIPTURE_COST;
        case WorkType::SCULPTURE: return Balance::ART_SCULPTURE_COST;
    }
    return Balance::ART_POEM_COST;
}

const char* work_type_name(WorkType type) {
    switch (type) {
        case WorkType::EPIC: return "epic";
        case WorkType::POEM: return "poem";
        case WorkType::SCRIPTURE: return "scripture";
        case WorkType::SCULPTURE: return "sculpture";
    }
    return "poem";
}

std::string work_type_display_name(WorkType type) {
    switch (type) {
        case WorkType::EPIC: return "史诗悲歌";
        case WorkType::POEM: return "长诗";
        case WorkType::SCRIPTURE: return "经书";
        case WorkType::SCULPTURE: return "雕塑";
    }
    return "作品";
}

WorkType choose_work_type(const Person& creator, const Settlement& city,
                          const Kingdom& kingdom) {
    const bool massacre_trauma =
        has_tag(creator, "屠城") || has_tag(creator, "屠杀") ||
        has_tag(creator, "焚城") || has_tag(creator, "极度血腥");
    if (massacre_trauma ||
        (!creator.traumas.empty() && creator.mood < 45)) {
        return WorkType::EPIC;
    }
    const double treasury = std::max(0.0, kingdom.economy.treasury);
    if ((creator.is_scholar || creator.education >= 0.6) &&
        treasury >= Balance::ART_SCRIPTURE_COST &&
        (kingdom.population.literacy >= 0.2 || creator.research_skill >= 45.0)) {
        return WorkType::SCRIPTURE;
    }
    if (creator.education >= 0.45 || creator.is_scholar) {
        return WorkType::POEM;
    }
    if (city.tier >= 2 && treasury >= Balance::ART_SCULPTURE_COST) {
        return WorkType::SCULPTURE;
    }
    return WorkType::POEM;
}

std::string generate_title(const Person& creator, const Settlement& city,
                           WorkType type) {
    (void)creator;
    const char* z22_type = "war";
    std::string suffix = "挽歌";
    switch (type) {
        case WorkType::EPIC:
            z22_type = "war";
            suffix = "挽歌";
            break;
        case WorkType::POEM:
            z22_type = "famine";
            suffix = "长诗";
            break;
        case WorkType::SCRIPTURE:
            z22_type = "disaster";
            suffix = "圣典";
            break;
        case WorkType::SCULPTURE:
            z22_type = "war";
            suffix = "巨像";
            break;
    }
    std::string base = NameGenerator::generate_epic_event_name(
        "", city.name.empty() ? "无名城" : city.name, z22_type);
    std::string title;
    for (char c : base) {
        if (c != '_') title.push_back(c);
    }
    if (title.empty()) title = city.name.empty() ? "无名之作" : city.name;
    return title + suffix;
}

int create_work(GameContext& ctx, Person& creator, Settlement& city,
                Kingdom& kingdom, int turn) {
    if (!creator.is_alive || !kingdom.alive || city.population <= 0 ||
        city.ruined) {
        return -1;
    }
    const WorkType type = choose_work_type(creator, city, kingdom);
    const double cost = creation_cost(type);
    if (kingdom.economy.treasury < cost) return -1;

    CulturalWork work;
    work.type = type;
    work.title = generate_title(creator, city, type);
    work.creator_id = creator.id;
    work.origin_kingdom_id = kingdom.id;
    work.city_id = city.id;
    work.turn_created = turn;
    work.owner_kingdom_id = kingdom.id;
    work.origin_religion = kingdom.politics.religion_type;
    work.origin_culture_key = kingdom.culture.key;
    work.city_name = city.name;
    work.known_kingdom_ids.push_back(kingdom.id);

    double weight = 20.0;
    switch (type) {
        case WorkType::EPIC:
            weight = 48.0 +
                     static_cast<double>(creator.traumas.size()) *
                         Balance::ART_TRAUMA_UTILITY_PER_TAG +
                     std::max(0, 50 - creator.mood) * 0.6 +
                     creator.education * 12.0;
            break;
        case WorkType::POEM:
            weight = 26.0 + creator.education * 28.0 +
                     std::max(0, creator.mood) * 0.15;
            break;
        case WorkType::SCRIPTURE:
            weight = 42.0 + creator.education * 30.0 +
                     creator.research_skill * 0.18;
            break;
        case WorkType::SCULPTURE:
            weight = 30.0 + city.tier * 8.0 +
                     std::min(20.0, kingdom.economy.treasury * 0.01);
            break;
    }
    work.cultural_weight = std::max(1.0, std::min(100.0, weight));

    kingdom.economy.treasury = std::max(0.0, kingdom.economy.treasury - cost);
    creator.mood = std::min(100, creator.mood + (type == WorkType::EPIC ? 12 : 8));
    creator.prestige = std::min(100.0, creator.prestige + 2.0);
    const int work_id = ctx.add_cultural_work(work);
    CulturalWork& stored = ctx.cultural_works.back();

    PersonSystem::append_life_event(
        ctx, creator.id,
        format_time(turn) + "【文化巨作】完成《" + stored.title + "》。");

    const std::uint64_t narrative_seed =
        stable_hash(stored.title + "|" + std::to_string(turn));
    std::map<std::string, std::string> args = {
        {"person", creator.name},
        {"kingdom", kingdom.name},
        {"settlement", city.name},
        {"city", city.name},
        {"title", stored.title},
        {"work_title", stored.title},
        {"type", work_type_display_name(type)},
        {"turn", std::to_string(turn)},
        {"dead", std::to_string(std::max(1, city.population / 10))},
        {"cost", std::to_string(static_cast<int>(cost + 0.5))},
        {"weight", std::to_string(static_cast<int>(stored.cultural_weight + 0.5))}};
    std::string narrative = NarrativeTranslator::get_narrative_random(
        work_grammar_key(type), narrative_seed, args);
    if (narrative.empty() || narrative == "An event happened.") {
        narrative = NarrativeTranslator::get_narrative_random(
            "culture.work_created", narrative_seed, args);
    }
    if (narrative.empty() || narrative == "An event happened.") {
        std::ostringstream fallback;
        fallback << "【文化巨作】" << creator.name << " 在 " << city.name
                 << " 完成了《" << stored.title << "》，这是一部"
                 << work_type_display_name(type) << "，耗费 "
                 << static_cast<int>(cost + 0.5) << " 金。";
        narrative = fallback.str();
    }
    if (narrative.rfind("【文化巨作】", 0) != 0) {
        narrative = "【文化巨作】" + narrative;
    }
    push_cultural_event(ctx, turn, kingdom.id, stored.title, narrative,
                        {kingdom.id}, city.pos.x, city.pos.y);
    trigger_work_hook(ctx, "hook_cultural_work_created", stored, &kingdom);
    return work_id;
}

void process_turn(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (turn <= 0 || turn % Balance::ART_SPREAD_INTERVAL != 0) return;

    std::map<int, Kingdom*> by_id;
    for (Kingdom& kingdom : kingdoms) {
        if (kingdom.alive) by_id[kingdom.id] = &kingdom;
    }

    for (CulturalWork& work : ctx.cultural_works) {
        if (work.is_destroyed) continue;
        Settlement* city = nullptr;
        Kingdom* owner = kingdom_for_city(kingdoms, work.city_id, &city);
        if (owner == nullptr || city == nullptr) {
            work.is_destroyed = true;
            work.destruction_reason = "城市已不存在";
            std::map<std::string, std::string> args = {
                {"person", person_name(ctx, work.creator_id)},
                {"kingdom", kingdom_name_by_id(&kingdoms, work.origin_kingdom_id)},
                {"settlement", work.city_name.empty() ? "无名之地" : work.city_name},
                {"city", work.city_name.empty() ? "无名之地" : work.city_name},
                {"title", work.title},
                {"work_title", work.title},
                {"turn", std::to_string(turn)},
                {"dead", "0"}};
            const std::uint64_t seed = stable_hash(
                std::to_string(work.id) + "|lost|" + std::to_string(turn));
            std::string text = NarrativeTranslator::get_narrative_random(
                "tpl.knowledge_destruction", seed, args);
            if (text.empty() || text == "An event happened.") {
                std::ostringstream fallback;
                fallback << "【焚书】" << work.title << " 的收藏地已经消失，"
                         << "伟大的《" << work.title << "》从此失传。";
                text = fallback.str();
            }
            if (text.rfind("【焚书】", 0) != 0) text = "【焚书】" + text;
            if (text.find("从此失传") == std::string::npos) {
                text += "。从此失传。";
            }
            push_cultural_event(ctx, turn, work.origin_kingdom_id,
                                work.title + "失传", text,
                                {work.origin_kingdom_id}, -1, -1);
            trigger_work_hook(ctx, "hook_cultural_work_destroyed", work, nullptr);
            continue;
        }

        work.owner_kingdom_id = owner->id;
        add_known(work, owner->id);
        ReligionType origin_religion = work.origin_religion;
        if (origin_religion == ReligionType::PAGAN) {
            const auto origin_it = by_id.find(work.origin_kingdom_id);
            if (origin_it != by_id.end()) {
                origin_religion = origin_it->second->politics.religion_type;
            }
        }

        int spread_count = 0;
        for (Kingdom& other : kingdoms) {
            if (!other.alive || other.id == owner->id || knows(work, other.id)) {
                continue;
            }
            if (spread_count >= 2) break;
            if (!SystemCalc::kingdoms_share_border(ctx, *owner, other)) continue;
            const std::uint64_t roll = stable_hash(
                std::to_string(work.id) + "|" + std::to_string(turn) + "|" +
                std::to_string(other.id));
            if (static_cast<double>(roll % 1000) / 1000.0 >=
                Balance::ART_SPREAD_CHANCE) {
                continue;
            }
            add_known(work, other.id);
            ++spread_count;
            const bool foreign_scripture =
                work.type == WorkType::SCRIPTURE &&
                other.politics.religion_type != origin_religion;
            std::map<std::string, std::string> spread_args = {
                {"person", person_name(ctx, work.creator_id)},
                {"kingdom", other.name},
                {"settlement", city->name},
                {"city", city->name},
                {"title", work.title},
                {"work_title", work.title},
                {"turn", std::to_string(turn)},
                {"dead", std::to_string(std::max(1, city->population / 10))}};
            const std::uint64_t spread_seed = stable_hash(
                std::to_string(work.id) + "|spread|" + std::to_string(turn) +
                "|" + std::to_string(other.id));
            std::string text;
            if (foreign_scripture) {
                text = NarrativeTranslator::get_narrative_random(
                    "grammar.culture.heresy_scroll", spread_seed, spread_args);
                if (text.empty() || text == "An event happened.") {
                    std::ostringstream fallback;
                    fallback << "【异端经卷】《" << work.title << "》传入 "
                             << other.name << "，其国教与经书原产地不同，"
                             << "祭司宣布这是需要审查的异端解读。";
                    text = fallback.str();
                }
                other.politics.has_heresy = true;
            } else if (work.type == WorkType::EPIC) {
                text = NarrativeTranslator::get_narrative_random(
                    "grammar.culture.spread_epic", spread_seed, spread_args);
                if (text.empty() || text == "An event happened.") {
                    std::ostringstream fallback;
                    fallback << "【流传】《" << work.title << "》传入 "
                             << other.name << "，抄写员与说书人开始在城市间传阅。";
                    text = fallback.str();
                }
            } else {
                std::ostringstream fallback;
                fallback << "【流传】《" << work.title << "》传入 " << other.name
                         << "，抄写员与说书人开始在城市间传阅。";
                text = fallback.str();
            }
            if (foreign_scripture && text.rfind("【异端经卷】", 0) != 0) {
                text = "【异端经卷】" + text;
            } else if (!foreign_scripture && text.rfind("【流传】", 0) != 0) {
                text = "【流传】" + text;
            }
            push_cultural_event(ctx, turn, other.id, work.title + "流传",
                                text, {owner->id, other.id},
                                city->pos.x, city->pos.y);
            trigger_work_hook(ctx, "hook_cultural_work_spread", work, &other);
        }

        if (work.type != WorkType::SCRIPTURE &&
            work.type != WorkType::EPIC && work.type != WorkType::POEM) {
            continue;
        }
        for (size_t i = 0; i < work.known_kingdom_ids.size(); ++i) {
            for (size_t j = i + 1; j < work.known_kingdom_ids.size(); ++j) {
                const int a_id = work.known_kingdom_ids[i];
                const int b_id = work.known_kingdom_ids[j];
                const auto a_it = by_id.find(a_id);
                const auto b_it = by_id.find(b_id);
                if (a_it == by_id.end() || b_it == by_id.end()) continue;
                Kingdom& a = *a_it->second;
                Kingdom& b = *b_it->second;
                const double scale = work.cultural_weight / 100.0;
                const double rate = Balance::ART_RESONANCE_CULTURE_RATE * scale;
                for (int c = 0; c < CULTURE_DIM; ++c) {
                    const double delta = (b.culture.values[c] - a.culture.values[c]) * rate;
                    a.culture.values[c] += delta;
                    b.culture.values[c] -= delta;
                }
                adjust_diplomacy(ctx, a_id, b_id,
                                 Balance::ART_RESONANCE_DIPLOMACY * scale);
            }
        }

        if (work.type != WorkType::SCRIPTURE) continue;
        for (int known_id : work.known_kingdom_ids) {
            const auto reader_it = by_id.find(known_id);
            if (reader_it == by_id.end()) continue;
            Kingdom& reader = *reader_it->second;
            if (reader.id == work.origin_kingdom_id ||
                reader.politics.religion_type == origin_religion) {
                continue;
            }
            reader.politics.has_heresy = true;
            reader.politics.stability = std::max(
                0.0, reader.politics.stability - Balance::ART_HERESY_STABILITY_HIT);
            for (Person& person : ctx.persons) {
                if (!person.is_alive || person.kingdom_id != reader.id) continue;
                person.pressure = std::min(
                    100.0, person.pressure + Balance::ART_HERESY_PRESSURE);
            }
            if (reader.politics.stability < 30.0 &&
                turn % Balance::ART_HERESY_WAR_INTERVAL == 0) {
                const auto origin_it = by_id.find(work.origin_kingdom_id);
                Kingdom* origin = origin_it == by_id.end() ? nullptr : origin_it->second;
                if (origin != nullptr && !SystemCalc::at_war(ctx, reader, *origin)) {
                    const std::uint64_t roll = stable_hash(
                        std::to_string(work.id) + "|holy_war|" +
                        std::to_string(turn) + "|" + std::to_string(reader.id));
                    if (static_cast<double>(roll % 1000) / 1000.0 <
                        Balance::ART_HERESY_WAR_CHANCE) {
                        std::map<std::string, std::string> war_args = {
                            {"person", person_name(ctx, work.creator_id)},
                            {"kingdom", reader.name},
                            {"settlement", city->name},
                            {"city", city->name},
                            {"title", work.title},
                            {"work_title", work.title},
                            {"turn", std::to_string(turn)},
                            {"dead", std::to_string(std::max(
                                         1, reader.total_population() / 100))}};
                        const std::uint64_t war_seed = stable_hash(
                            std::to_string(work.id) + "|holy_war_text|" +
                            std::to_string(turn) + "|" + std::to_string(reader.id));
                        std::string text = NarrativeTranslator::get_narrative_random(
                            "tpl.religious_war_caused_by_book", war_seed, war_args);
                        if (text.empty() || text == "An event happened.") {
                            std::ostringstream fallback;
                            fallback << "【宗教战争】" << reader.name
                                     << " 的祭司宣布《" << work.title
                                     << "》是异端经卷，对经书原产地 "
                                     << origin->name << " 发动圣战。";
                            text = fallback.str();
                        }
                        if (text.rfind("【宗教战争】", 0) != 0) {
                            text = "【宗教战争】" + text;
                        }
                        push_cultural_event(ctx, turn, reader.id,
                                            "宗教战争", text,
                                            {reader.id, origin->id}, -1, -1);
                        declare_war(ctx, reader, *origin, turn);
                    }
                }
            }
        }
    }
}

int destroy_city_works(GameContext& ctx, int city_id, int turn,
                       int destroyer_kingdom_id, const std::string& destroyer_name,
                       const std::string& city_name, const Position& pos,
                       std::vector<Kingdom>* kingdoms, int dead_count) {
    int destroyed = 0;
    for (CulturalWork& work : ctx.cultural_works) {
        if (work.is_destroyed || work.city_id != city_id) continue;
        work.is_destroyed = true;
        work.destruction_reason = city_name + " 陷落";
        const double scale = std::max(0.1, work.cultural_weight / 100.0);
        if (kingdoms != nullptr) {
            for (Kingdom& owner : *kingdoms) {
                if (!owner.alive) continue;
                if (find_city(owner, city_id) == nullptr) continue;
                owner.politics.stability =
                    std::max(0.0, owner.politics.stability - 0.8 * scale);
                owner.politics.cohesion =
                    std::max(0.0, owner.politics.cohesion - 1.2 * scale);
                owner.politics.legitimacy =
                    std::max(-100.0, owner.politics.legitimacy - 0.5 * scale);
                owner.population.literacy =
                    std::max(0.0, owner.population.literacy - 0.01 * scale);
                break;
            }
        }
        PersonSystem::add_trauma_to_city(
            ctx, city_id, "文化浩劫", 10, turn,
            std::string("亲眼看着《") + work.title + "》被焚毁");
        std::map<std::string, std::string> args = {
            {"person", destroyer_name},
            {"kingdom", kingdom_name_by_id(kingdoms, destroyer_kingdom_id)},
            {"settlement", city_name},
            {"city", city_name},
            {"title", work.title},
            {"work_title", work.title},
            {"turn", std::to_string(turn)},
            {"dead", std::to_string(std::max(0, dead_count))}};
        const std::uint64_t seed = stable_hash(
            std::to_string(work.id) + "|burn|" + std::to_string(turn));
        std::string text = NarrativeTranslator::get_narrative_random(
            "tpl.knowledge_destruction", seed, args);
        if (text.empty() || text == "An event happened.") {
            std::ostringstream fallback;
            fallback << "【焚书】" << city_name
                     << " 陷落，其图书馆与神庙被付之一炬，伟大的《"
                     << work.title << "》从此失传。城市的文化记忆出现断层。";
            text = fallback.str();
        }
        if (text.rfind("【焚书】", 0) != 0) text = "【焚书】" + text;
        if (text.find("从此失传") == std::string::npos) {
            text += "。从此失传。";
        }
        push_cultural_event(ctx, turn, destroyer_kingdom_id,
                            work.title + "失传", text,
                            {destroyer_kingdom_id, work.origin_kingdom_id},
                            pos.x, pos.y);
        trigger_work_hook(ctx, "hook_cultural_work_destroyed", work, nullptr);
        ++destroyed;
    }
    return destroyed;
}

int transfer_works(GameContext& ctx, int city_id, Kingdom& winner, int turn) {
    const Settlement* capital = CultureWeightSystem::capital_settlement(winner);
    if (capital == nullptr) return 0;
    int transferred = 0;
    for (CulturalWork& work : ctx.cultural_works) {
        if (work.is_destroyed || work.city_id != city_id) continue;
        const std::uint64_t roll = stable_hash(
            std::to_string(work.id) + "|loot|" + std::to_string(turn) + "|" +
            std::to_string(winner.id));
        if (roll % 100 >= 35) continue;
        work.city_id = capital->id;
        work.city_name = capital->name;
        work.owner_kingdom_id = winner.id;
        add_known(work, winner.id);
        std::ostringstream text;
        text << "【战利品】" << winner.name << " 的军队掠走了《"
             << work.title << "》，将其运往 " << capital->name << "。";
        push_cultural_event(ctx, turn, winner.id, work.title + "被掠",
                            text.str(), {winner.id, work.origin_kingdom_id},
                            capital->pos.x, capital->pos.y);
        trigger_work_hook(ctx, "hook_cultural_work_spread", work, &winner);
        ++transferred;
    }
    return transferred;
}

int count_active_works(const GameContext& ctx, int kingdom_id) {
    int count = 0;
    for (const CulturalWork& work : ctx.cultural_works) {
        if (work.is_destroyed) continue;
        if (work.owner_kingdom_id == kingdom_id ||
            (work.owner_kingdom_id < 0 && work.origin_kingdom_id == kingdom_id)) {
            ++count;
        }
    }
    return count;
}

}  // namespace CulturalWorkSystem
