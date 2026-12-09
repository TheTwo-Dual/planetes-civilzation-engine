#include "ArtifactSystem.h"

#include <string>
#include <utility>

#include "GameContext.h"
#include "Kingdom.h"

namespace ArtifactSystem {
namespace {

std::string year_prefix(int turn) {
    return "第 " + std::to_string(turn) + " 年，";
}

int add_artifact(GameContext& ctx, const std::string& name, const std::string& type,
                 int creator_id, int owner_id, const std::string& lore) {
    Artifact artifact;
    artifact.name = name;
    artifact.type = type;
    artifact.creator_id = creator_id;
    artifact.current_owner_id = owner_id;
    if (!lore.empty()) artifact.lore_events.push_back(lore);
    return ctx.add_artifact(std::move(artifact));
}

int transfer_crown(GameContext& ctx, int old_owner_id, int new_owner_id,
                   const std::string& lore) {
    if (old_owner_id < 0 || new_owner_id < 0 || old_owner_id == new_owner_id) return 0;
    int transferred = 0;
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.type != "Crown" || artifact.current_owner_id != old_owner_id) continue;
        artifact.current_owner_id = new_owner_id;
        artifact.lore_events.push_back(lore);
        ++transferred;
    }
    return transferred;
}

void transfer_all(GameContext& ctx, int old_owner_id, int new_owner_id,
                  const std::string& lore) {
    if (old_owner_id < 0 || new_owner_id < 0 || old_owner_id == new_owner_id) return;
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.current_owner_id != old_owner_id) continue;
        artifact.current_owner_id = new_owner_id;
        artifact.lore_events.push_back(lore);
    }
}

}  // namespace

void seed_founding_artifacts(GameContext& ctx, Kingdom& k, int turn) {
    const Person* king = ctx.find_person(k.ruler.person_id);
    if (king != nullptr) {
        add_artifact(ctx, k.name + "旧王冠", "Crown", king->id, king->id,
                     year_prefix(turn) + "由 " + king->name + " 打造。");
    }

    if (!k.military.commanders.empty()) {
        const int commander_id = k.military.commanders[0].person_id;
        const Person* commander = ctx.find_person(commander_id);
        if (commander != nullptr) {
            add_artifact(ctx, k.name + "之剑", "Weapon", commander->id, commander->id,
                         year_prefix(turn) + "由 " + commander->name + " 打造。");
        }
    }
}

void on_king_succession(GameContext& ctx, int old_king_id, int new_king_id,
                        const std::string& old_name, const std::string& new_name,
                        int turn) {
    transfer_crown(ctx, old_king_id, new_king_id,
                   year_prefix(turn) + "随着 " + old_name + " 驾崩，这顶王冠由 " +
                       new_name + " 继承。");
}

void on_usurpation(GameContext& ctx, int old_king_id, int new_king_id,
                   const std::string& old_name, const std::string& new_name,
                   int turn) {
    transfer_crown(ctx, old_king_id, new_king_id,
                   year_prefix(turn) + "随着 " + old_name + " 的陨落，这顶王冠落入了 " +
                       new_name + " 手中。");
}

void on_rebel_usurpation(GameContext& ctx, Kingdom& mother, int old_king_id,
                         int generated_king_id, int rebel_person_id,
                         const std::string& old_name,
                         const std::string& generated_name,
                         const std::string& rebel_name, int turn) {
    (void)mother;
    transfer_crown(ctx, old_king_id, rebel_person_id,
                   year_prefix(turn) + "随着 " + old_name + " 的王权崩塌，这顶王冠落入了 " +
                       rebel_name + " 手中。");
    if (generated_king_id >= 0 && generated_king_id != rebel_person_id) {
        transfer_all(ctx, generated_king_id, rebel_person_id,
                     year_prefix(turn) + "随着 " + generated_name + " 的陨落，这件文物落入了 " +
                         rebel_name + " 手中。");
    }
}

void on_kingdom_destroyed(GameContext& ctx, Kingdom& k, int turn) {
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.current_owner_id < 0) continue;
        const Person* owner = ctx.find_person(artifact.current_owner_id);
        if (owner == nullptr || owner->kingdom_id != k.id) continue;
        artifact.current_owner_id = -1;
        artifact.lore_events.push_back(
            year_prefix(turn) + "随着 " + k.name + " 灭亡，这件文物失去了主人。");
    }
}

int ensure_weapon(GameContext& ctx, int person_id, const std::string& person_name,
                  int turn) {
    if (person_id < 0) return -1;
    for (const Artifact& artifact : ctx.artifacts) {
        if (artifact.type == "Weapon" && artifact.current_owner_id == person_id)
            return artifact.id;
    }
    return add_artifact(ctx, person_name + "之剑", "Weapon", person_id, person_id,
                        year_prefix(turn) + "由 " + person_name + " 打造。");
}

void on_commander_killed(GameContext& ctx, Kingdom& winner, Kingdom& loser,
                         int winner_person_id, int loser_person_id, int turn) {
    (void)winner;
    if (winner_person_id < 0 || loser_person_id < 0 ||
        winner_person_id == loser_person_id) return;
    const Person* victor = ctx.find_person(winner_person_id);
    const Person* victim = ctx.find_person(loser_person_id);
    if (victor == nullptr || victim == nullptr) return;

    const std::string victor_name = victor->name;
    const std::string victim_name = victim->name;
    const int weapon_id = ensure_weapon(ctx, winner_person_id, victor_name, turn);
    Artifact* weapon = ctx.find_artifact(weapon_id);
    if (weapon != nullptr) {
        weapon->lore_events.push_back(
            year_prefix(turn) + "此剑在战役中沾染了敌将 " + victim_name + " 的鲜血。");
    }

    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.current_owner_id != loser_person_id || artifact.type != "Weapon")
            continue;
        artifact.current_owner_id = winner_person_id;
        artifact.lore_events.push_back(
            year_prefix(turn) + "随着 " + victim_name + " 的陨落，" + victor_name +
                " 从遗体旁捡起了这把剑。");
    }
    (void)loser;
}

}  // namespace ArtifactSystem
