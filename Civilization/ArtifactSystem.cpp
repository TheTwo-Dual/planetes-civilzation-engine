#include "PersonSystem.h"
#include "ArtifactSystem.h"

#include <algorithm>
#include <iostream>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "Common.h"
#include "Constants.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"

namespace ArtifactSystem {
namespace {

std::string year_prefix(int turn) {
    return "第 " + std::to_string(turn) + " 年，";
}

std::string person_name(const GameContext& ctx, int person_id,
                        const std::string& fallback = "无主") {
    const Person* person = ctx.find_person(person_id);
    return person == nullptr || !person->is_alive ? fallback : person->name;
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

void transfer_crown(GameContext& ctx, int old_owner_id, int new_owner_id,
                    const std::string& lore) {
    if (old_owner_id < 0 || new_owner_id < 0 || old_owner_id == new_owner_id) return;
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.type != "Crown" ||
            artifact.current_owner_id != old_owner_id) continue;
        artifact.current_owner_id = new_owner_id;
        artifact.lore_events.push_back(lore);
    }
}

void transfer_all(GameContext& ctx, int old_owner_id, int new_owner_id,
                  const std::string& lore) {
    if (old_owner_id < 0 || new_owner_id < 0 || old_owner_id == new_owner_id) return;
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.current_owner_id != old_owner_id) continue;
        artifact.current_owner_id = new_owner_id;
        artifact.lore_events.push_back(lore);
    }
}

void emit_event(GameContext& ctx, int turn, int kingdom_id, const std::string& text) {
    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                      kingdom_id, text, false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << text << std::endl;
}


Settlement* find_refuge_settlement(Kingdom& kingdom) {
    for (Settlement& settlement : kingdom.territory.settlements) {
        if (!settlement.is_capital) return &settlement;
    }
    return nullptr;
}

void relocate_capital(Kingdom& kingdom, Settlement& refuge) {
    for (Settlement& settlement : kingdom.territory.settlements) {
        settlement.is_capital = false;
    }
    refuge.is_capital = true;
}

bool crown_escape_roll(GameContext& ctx) {
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    return roll(ctx.global_rng) < Balance::CROWN_ESCAPE_PROB;
}

bool crown_held_by_kingdom(const GameContext& ctx, const Kingdom& kingdom) {
    for (const Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.type != "Crown" ||
            artifact.kingdom_id != kingdom.id) continue;
        const Person* owner = ctx.find_person(artifact.current_owner_id);
        if (owner != nullptr && owner->is_alive && owner->kingdom_id == kingdom.id) {
            return true;
        }
    }
    return false;
}

}  // namespace

void seed_founding_artifacts(GameContext& ctx, Kingdom& k, int turn) {
    const Person* king = ctx.find_person(k.ruler.person_id);
    if (king != nullptr) {
        const int crown_id = add_artifact(
            ctx, k.name + "旧王冠", "Crown", king->id, king->id,
            year_prefix(turn) + "由 " + king->name + " 打造。");
        Artifact* crown = ctx.find_artifact(crown_id);
        if (crown != nullptr) {
            crown->kingdom_id = k.id;
            crown->legitimacy_bonus = 20.0;
        }
    }

    if (!k.military.commanders.empty()) {
        const int commander_id = k.military.commanders[0].person_id;
        const Person* commander = ctx.find_person(commander_id);
        if (commander != nullptr) {
            const int weapon_id = add_artifact(
                ctx, k.name + "之剑", "Weapon", commander->id, commander->id,
                year_prefix(turn) + "由 " + commander->name + " 打造。");
            Artifact* weapon = ctx.find_artifact(weapon_id);
            if (weapon != nullptr) {
                weapon->kingdom_id = k.id;
            }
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
                         const std::string& rebel_name, int turn,
                         bool captured_capital) {
    if (captured_capital) {
        Settlement* refuge = find_refuge_settlement(mother);
        Person* old_person = ctx.find_person(old_king_id);
        if (old_person != nullptr && old_person->is_alive && crown_escape_roll(ctx)) {
            const std::string refuge_name =
                refuge == nullptr ? std::string("流亡途中") : refuge->name;
            old_person->settlement_id = refuge == nullptr ? -1 : refuge->id;
            if (refuge != nullptr) relocate_capital(mother, *refuge);
            for (Artifact& artifact : ctx.artifacts) {
                if (artifact.is_destroyed || artifact.type != "Crown" ||
                    artifact.kingdom_id != mother.id ||
                    artifact.current_owner_id != old_king_id) continue;
                artifact.lore_events.push_back(
                    year_prefix(turn) + "王冠随 " + old_name + " 撤往 " + refuge_name + "。");
                const std::string text = NarrativeTranslator::get_narrative(
                    "artifact.crown_escaped",
                    {{"kingdom", mother.name},
                     {"crown", artifact.name},
                     {"king", old_name},
                     {"city", refuge_name}});
                emit_event(ctx, turn, mother.id, text);
                break;
            }
        } else {
            transfer_crown(ctx, old_king_id, rebel_person_id,
                           year_prefix(turn) + "随着 " + old_name + " 的王权崩塌，这顶王冠落入了 " +
                               rebel_name + " 手中。");
            for (const Artifact& artifact : ctx.artifacts) {
                if (artifact.is_destroyed || artifact.type != "Crown" ||
                    artifact.kingdom_id != mother.id ||
                    artifact.current_owner_id != rebel_person_id) continue;
                Person* old_person_after = ctx.find_person(old_king_id);
                if (old_person_after != nullptr && old_person_after->is_alive) {
                    PersonSystem::push_life_event(*old_person_after,
                        year_prefix(turn) + "王冠 " + artifact.name + " 被夺走，朝中贵族开始重新权衡效忠。");
                }
                const std::string text = NarrativeTranslator::get_narrative(
                    "artifact.crown_lost",
                    {{"kingdom", mother.name},
                     {"crown", artifact.name},
                     {"old_owner", old_name},
                     {"new_owner", rebel_name}});
                emit_event(ctx, turn, mother.id, text);
                break;
            }
        }
    }
    if (generated_king_id >= 0 && generated_king_id != rebel_person_id) {
        transfer_all(ctx, generated_king_id, rebel_person_id,
                     year_prefix(turn) + "随着 " + generated_name + " 的陨落，这件文物落入了 " +
                         rebel_name + " 手中。");
    }
}

void on_capital_captured(GameContext& ctx, Kingdom& attacker, Kingdom& defender,
                         int turn) {
    const int new_owner_id = attacker.ruler.person_id;
    const std::string new_owner = person_name(ctx, new_owner_id, attacker.ruler.name);
    Settlement* refuge = find_refuge_settlement(defender);
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.type != "Crown") continue;
        Person* crown_owner = ctx.find_person(artifact.current_owner_id);
        const bool held_by_defender =
            crown_owner != nullptr && crown_owner->is_alive &&
            crown_owner->kingdom_id == defender.id;
        const bool ownerless_defender_crown =
            artifact.current_owner_id < 0 && artifact.kingdom_id == defender.id;
        if (!held_by_defender && !ownerless_defender_crown) continue;

        const int old_owner_id = artifact.current_owner_id;
        const std::string old_owner = person_name(ctx, old_owner_id);

        if (attacker.id == artifact.kingdom_id) {
            artifact.current_owner_id = new_owner_id;
            const std::string text = NarrativeTranslator::get_narrative(
                "artifact.crown_recovered",
                {{"kingdom", attacker.name},
                 {"crown", artifact.name},
                 {"king", new_owner}});
            artifact.lore_events.push_back(year_prefix(turn) + text);
            attacker.politics.stability = std::min(
                MAX_STABILITY, attacker.politics.stability + 10.0);
            emit_event(ctx, turn, attacker.id, text);
            continue;
        }
        if (defender.id != artifact.kingdom_id) {
            artifact.current_owner_id = new_owner_id;
            artifact.lore_events.push_back(
                year_prefix(turn) + "这顶王冠在战火中被 " + new_owner + " 夺走。");
            continue;
        }

        Person* old_person = ctx.find_person(old_owner_id);
        const bool escaped =
            crown_owner != nullptr && crown_owner->is_alive && crown_escape_roll(ctx);
        if (escaped) {
            const std::string refuge_name =
                refuge == nullptr ? std::string("流亡途中") : refuge->name;
            crown_owner->settlement_id = refuge == nullptr ? -1 : refuge->id;
            if (refuge != nullptr) relocate_capital(defender, *refuge);
            const std::string text = NarrativeTranslator::get_narrative(
                "artifact.crown_escaped",
                {{"kingdom", defender.name},
                 {"crown", artifact.name},
                 {"king", old_owner},
                 {"city", refuge_name}});
            artifact.lore_events.push_back(year_prefix(turn) + text);
            if (old_person != nullptr && old_person->is_alive) {
                PersonSystem::push_life_event(*old_person, year_prefix(turn) + text);
            }
            emit_event(ctx, turn, defender.id, text);
            continue;
        }

        artifact.current_owner_id = new_owner_id;
        if (old_person != nullptr && old_person->is_alive) {
            PersonSystem::push_life_event(*old_person,
                year_prefix(turn) + "王冠 " + artifact.name + " 被夺走，朝中贵族开始重新权衡效忠。");
        }
        defender.politics.stability = std::max(
            MIN_STABILITY, defender.politics.stability - 5.0);
        const std::string text = NarrativeTranslator::get_narrative(
            "artifact.crown_lost",
            {{"kingdom", defender.name},
             {"crown", artifact.name},
             {"old_owner", old_owner},
             {"new_owner", new_owner}});
        artifact.lore_events.push_back(year_prefix(turn) + text);
        emit_event(ctx, turn, defender.id, text);
    }
}

void on_kingdom_destroyed(GameContext& ctx, Kingdom& k, int turn,
                          const std::vector<Kingdom>* kingdoms) {
    const Kingdom* heir = nullptr;
    if (kingdoms != nullptr) {
        for (int idx : k.territory.tiles) {
            const int x = idx % WORLD_WIDTH;
            const int y = idx / WORLD_WIDTH;
            const int dx[4] = {1, -1, 0, 0};
            const int dy[4] = {0, 0, 1, -1};
            for (int d = 0; d < 4; ++d) {
                const int nx = x + dx[d];
                const int ny = y + dy[d];
                if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
                const int owner_id = ctx.ownerMap[ny][nx];
                if (owner_id < 0 || owner_id == k.id) continue;
                for (const Kingdom& candidate : *kingdoms) {
                    if (candidate.id == owner_id && candidate.alive) {
                        heir = &candidate;
                        break;
                    }
                }
                if (heir != nullptr) break;
            }
            if (heir != nullptr) break;
        }
        if (heir == nullptr) {
            for (const Kingdom& candidate : *kingdoms) {
                if (!candidate.alive || candidate.id == k.id) continue;
                if (heir == nullptr ||
                    candidate.territory.tiles.size() > heir->territory.tiles.size()) {
                    heir = &candidate;
                }
            }
        }
    }

    int heir_person_id = -1;
    std::string heir_name;
    if (heir != nullptr) {
        const Person* heir_ruler = ctx.find_person(heir->ruler.person_id);
        if (heir_ruler != nullptr && heir_ruler->is_alive) {
            heir_person_id = heir_ruler->id;
            heir_name = heir->name;
        }
    }

    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.current_owner_id < 0) continue;
        const Person* owner = ctx.find_person(artifact.current_owner_id);
        if (owner == nullptr || owner->kingdom_id != k.id) continue;
        if (heir_person_id >= 0) {
            artifact.current_owner_id = heir_person_id;
            const std::string text = NarrativeTranslator::get_narrative(
                "artifact.looted",
                {{"kingdom", k.name}, {"artifact", artifact.name}, {"heir", heir_name}});
            artifact.lore_events.push_back(year_prefix(turn) + text);
            emit_event(ctx, turn, heir->id, text);
        } else {
            artifact.current_owner_id = -1;
            const std::string text = NarrativeTranslator::get_narrative(
                "artifact.archived", {{"kingdom", k.name}, {"artifact", artifact.name}});
            artifact.lore_events.push_back(year_prefix(turn) + text);
            emit_event(ctx, turn, k.id, text);
        }
    }
}

void on_city_sacked(GameContext& ctx, Kingdom& defender,
                    const Settlement& settlement, int turn) {
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.current_owner_id < 0) continue;
        const Person* owner = ctx.find_person(artifact.current_owner_id);
        if (owner == nullptr || !owner->is_alive || owner->kingdom_id != defender.id ||
            owner->settlement_id != settlement.id) continue;
        if (roll(ctx.global_rng) < Balance::ARTIFACT_SACK_DESTROY_PROB) {
            destroy_artifact(ctx, artifact.id, turn);
        }
    }
}

int ensure_weapon(GameContext& ctx, int person_id, const std::string& person_name,
                  int turn) {
    if (person_id < 0) return -1;
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.type != "Weapon" ||
            artifact.current_owner_id != person_id) continue;
        return artifact.id;
    }
    const int weapon_id = add_artifact(
        ctx, person_name + "之剑", "Weapon", person_id, person_id,
        year_prefix(turn) + "由 " + person_name + " 打造。");
    Artifact* weapon = ctx.find_artifact(weapon_id);
    if (weapon != nullptr) {
        const Person* person = ctx.find_person(person_id);
        weapon->kingdom_id = person == nullptr ? -1 : person->kingdom_id;
    }
    return weapon_id;
}

void on_battle_blood(GameContext& ctx, int winner_person_id, double enemy_loss,
                     int turn) {
    if (winner_person_id < 0 || enemy_loss <= 0.0) return;
    const Person* winner = ctx.find_person(winner_person_id);
    if (winner == nullptr || !winner->is_alive) return;
    const int weapon_id = ensure_weapon(ctx, winner_person_id, winner->name, turn);
    Artifact* weapon = ctx.find_artifact(weapon_id);
    if (weapon == nullptr) return;
    const int blood = std::max(1, static_cast<int>(enemy_loss / 10.0));
    weapon->blood_soaked += blood;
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
        // 敌将本人倒在剑下；亲卫队的伤亡由战斗结算另行计入。
        ++weapon->blood_soaked;
        weapon->lore_events.push_back(
            year_prefix(turn) + "此剑在战役中沾染了敌将 " + victim_name + " 的鲜血。");
    }

    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.current_owner_id != loser_person_id ||
            artifact.type != "Weapon") continue;
        artifact.current_owner_id = winner_person_id;
        artifact.lore_events.push_back(
            year_prefix(turn) + "随着 " + victim_name + " 的陨落，" + victor_name +
                " 从遗体旁捡起了这把剑。");
    }
    (void)loser;
}

bool crown_is_lost(const GameContext& ctx, const Kingdom& kingdom) {
    bool has_crown = false;
    for (const Artifact& artifact : ctx.artifacts) {
        if (artifact.type != "Crown" || artifact.kingdom_id != kingdom.id) continue;
        has_crown = true;
        if (artifact.is_destroyed) continue;
        const Person* owner = ctx.find_person(artifact.current_owner_id);
        if (owner != nullptr && owner->is_alive && owner->kingdom_id == kingdom.id) {
            return false;
        }
    }
    return has_crown;
}

void apply_kingdom_crown_effects(GameContext& ctx, Kingdom& k, int turn) {
    (void)turn;
    if (crown_is_lost(ctx, k)) {
        k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 0.5);
        k.politics.legitimacy = std::max(-100.0, k.politics.legitimacy - 0.5);
        return;
    }
    if (!crown_held_by_kingdom(ctx, k)) return;
    k.politics.legitimacy = std::min(100.0, k.politics.legitimacy + 0.2);
    for (const Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.type != "Crown" ||
            artifact.kingdom_id != k.id) continue;
        k.politics.stability = std::min(
            MAX_STABILITY, k.politics.stability + 0.2 + artifact.legitimacy_bonus * 0.005);
        break;
    }
}

void apply_person_effects(GameContext& ctx, const Person& person, const Kingdom& k,
                          int turn, double& pressure, double& inertia) {
    (void)turn;
    (void)pressure;
    if (crown_is_lost(ctx, k)) {
        inertia = std::max(0.0, inertia - Balance::CROWN_LOST_INERTIA_PENALTY);
    }
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.current_owner_id != person.id) continue;
        if (artifact.type == "Crown") {
            inertia += Balance::ARTIFACT_CROWN_INERTIA_BONUS +
                       artifact.legitimacy_bonus * 0.2;
        }
    }
}

void destroy_artifact(GameContext& ctx, int artifact_id, int turn) {
    Artifact* artifact = ctx.find_artifact(artifact_id);
    if (artifact == nullptr || artifact->is_destroyed) return;
    artifact->is_destroyed = true;
    artifact->current_owner_id = -1;
    const std::string text = NarrativeTranslator::get_narrative(
        "artifact.destroyed", {{"name", artifact->name}});
    artifact->lore_events.push_back(year_prefix(turn) + text);
    emit_event(ctx, turn, artifact->kingdom_id, text);
}

}  // namespace ArtifactSystem
