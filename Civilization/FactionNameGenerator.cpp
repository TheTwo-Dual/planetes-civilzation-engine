#include "FactionNameGenerator.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "FactionRng.h"
#include "ReligionData.h"
#include "ReligionSystem.h"

namespace {

const char* pick_suffix(FactionCharter charter, FactionRng& rng) {
    static const std::array<const char*, 4> trade = {
        "商盟", "贸易同盟", "商路同盟", "自由港联合"};
    static const std::array<const char*, 4> defense = {
        "防御盟约", "共同防御同盟", "边关同盟", "守望同盟"};
    static const std::array<const char*, 4> balance = {
        "制衡同盟", "平衡同盟", "均势盟约", "抗衡同盟"};
    static const std::array<const char*, 4> culture = {
        "文化同盟", "学者同盟", "文教盟约", "书院同盟"};
    static const std::array<const char*, 4> mixed = {
        "同盟", "联合", "盟约", "共同体"};

    const std::array<const char*, 4>* pool = &mixed;
    switch (charter) {
        case FactionCharter::TRADE: pool = &trade; break;
        case FactionCharter::DEFENSE: pool = &defense; break;
        case FactionCharter::BALANCE: pool = &balance; break;
        case FactionCharter::CULTURE: pool = &culture; break;
        case FactionCharter::MIXED: break;
    }
    const int index = static_cast<int>(rng.uniform(0.0, 4.0));
    return (*pool)[std::min(3, index)];
}

const char* religion_label(const GameContext& ctx, const Kingdom& kingdom) {
    const ReligionInstance* instance =
        ReligionSystem::find_instance(ctx, kingdom.official_religion_id);
    if (instance != nullptr) return ReligionData::family_name(instance->family);
    return ReligionData::family_name(kingdom.politics.religion_type);
}

const char* numeral(int value) {
    static const std::array<const char*, 10> values = {
        "一", "二", "三", "四", "五", "六", "七", "八", "九", "十"};
    if (value < 1) return values[0];
    if (value > 10) return "";
    return values[value - 1];
}

const Kingdom* find_kingdom(const std::vector<Kingdom>& kingdoms, int id) {
    for (const Kingdom& kingdom : kingdoms) {
        if (kingdom.id == id) return &kingdom;
    }
    return nullptr;
}

}  // namespace

namespace FactionNameGenerator {

std::string generate(const GameContext& ctx, const Faction& faction,
                     const std::vector<Kingdom>& kingdoms, int turn) {
    const Kingdom* leader = find_kingdom(kingdoms, faction.leader_kingdom_id);
    std::string region = "大陆";
    if (leader != nullptr) {
        region = leader->name;
        for (const Settlement& settlement : leader->territory.settlements) {
            if (settlement.is_capital && !settlement.name.empty()) {
                region = settlement.name;
                break;
            }
        }
    }

    FactionRng rng(faction_seed(ctx.simulation_seed, turn, faction.id,
                               0x4E414D45ULL));
    std::string name = region + pick_suffix(faction.charter, rng);

    std::string label;
    if (leader != nullptr) {
        label = leader->culture.key;
        if (label.empty()) label = religion_label(ctx, *leader);
    }
    if (!label.empty() && label != "大陆") {
        name += "·" + label;
    }

    int suffix = 1;
    bool duplicate = true;
    while (duplicate && suffix <= 20) {
        duplicate = false;
        for (const Faction& existing : ctx.factions) {
            if (existing.id == faction.id) continue;
            if (existing.name == name) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            name = region + pick_suffix(faction.charter, rng);
            const char* number = numeral(suffix);
            name += number[0] != '\0' ? number : std::to_string(suffix);
            ++suffix;
        }
    }
    return name;
}

}  // namespace FactionNameGenerator
