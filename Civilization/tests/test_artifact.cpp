#include "test_framework.h"

#include <string>

#include "ArtifactSystem.h"
#include "Constants.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PersonSystem.h"
#include "NetworkSystem.h"

namespace {

Kingdom make_test_kingdom() {
    Kingdom k;
    k.id = 0;
    k.name = "测试王国";
    k.alive = true;
    k.ruler.name = "老王";
    k.ruler.age = 40;
    k.military.commanders.push_back(Commander("老将", 0.6, 0.3));
    return k;
}

const Artifact* find_artifact_by_type(const GameContext& ctx, const std::string& type) {
    for (const Artifact& artifact : ctx.artifacts) {
        if (artifact.type == type) return &artifact;
    }
    return nullptr;
}

}  // namespace

TEST_CASE(artifact_founding_creates_crown_and_weapon) {
    GameContext ctx;
    Kingdom k = make_test_kingdom();
    PersonSystem::sync_kingdom_persons(ctx, k, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, k, 0);

    CHECK_EQ(ctx.artifacts.size(), static_cast<size_t>(2));
    const Artifact* crown = find_artifact_by_type(ctx, "Crown");
    const Artifact* weapon = find_artifact_by_type(ctx, "Weapon");
    CHECK(crown != nullptr);
    CHECK(weapon != nullptr);
    if (crown != nullptr) {
        CHECK_EQ(crown->current_owner_id, k.ruler.person_id);
        CHECK_EQ(crown->creator_id, k.ruler.person_id);
        CHECK(crown->lore_events.size() == static_cast<size_t>(1));
        CHECK(crown->lore_events[0].find("第 0 年") != std::string::npos);
    }
    if (weapon != nullptr) {
        CHECK_EQ(weapon->current_owner_id, k.military.commanders[0].person_id);
        CHECK_EQ(weapon->creator_id, k.military.commanders[0].person_id);
    }
}

TEST_CASE(artifact_usurpation_transfers_crown) {
    GameContext ctx;
    Kingdom k = make_test_kingdom();
    PersonSystem::sync_kingdom_persons(ctx, k, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, k, 0);
    const int old_king_id = k.ruler.person_id;
    const std::string old_name = k.ruler.name;

    Person new_king;
    new_king.name = "新王";
    new_king.kingdom_id = k.id;
    const int new_king_id = ctx.add_person(new_king);
    ArtifactSystem::on_usurpation(ctx, old_king_id, new_king_id,
                                  old_name, new_king.name, 20);

    const Artifact* crown = find_artifact_by_type(ctx, "Crown");
    CHECK(crown != nullptr);
    if (crown != nullptr) {
        CHECK_EQ(crown->current_owner_id, new_king_id);
        CHECK(crown->lore_events.back().find("的陨落") != std::string::npos);
        CHECK(crown->lore_events.back().find("新王") != std::string::npos);
    }
}

TEST_CASE(artifact_battle_kill_adds_blood_and_loot) {
    GameContext ctx;
    Kingdom winner;
    winner.id = 0;
    winner.name = "胜国";
    Kingdom loser;
    loser.id = 1;
    loser.name = "败国";

    Person winner_person;
    winner_person.name = "胜将";
    winner_person.kingdom_id = winner.id;
    const int winner_id = ctx.add_person(winner_person);
    Person loser_person;
    loser_person.name = "败将";
    loser_person.kingdom_id = loser.id;
    const int loser_id = ctx.add_person(loser_person);

    const int winner_weapon = ArtifactSystem::ensure_weapon(ctx, winner_id, "胜将", 5);
    const int loser_weapon = ArtifactSystem::ensure_weapon(ctx, loser_id, "败将", 5);
    ArtifactSystem::on_commander_killed(ctx, winner, loser, winner_id, loser_id, 30);

    const Artifact* winner_artifact = ctx.find_artifact(winner_weapon);
    const Artifact* loser_artifact = ctx.find_artifact(loser_weapon);
    CHECK(winner_artifact != nullptr);
    CHECK(loser_artifact != nullptr);
    if (winner_artifact != nullptr) {
        bool found_blood = false;
        for (const std::string& event : winner_artifact->lore_events) {
            if (event.find("沾染了敌将 败将 的鲜血") != std::string::npos) {
                found_blood = true;
                break;
            }
        }
        CHECK(found_blood);
    }
    if (loser_artifact != nullptr) {
        CHECK_EQ(loser_artifact->current_owner_id, winner_id);
    }
}

TEST_CASE(artifact_kingdom_destruction_clears_owner) {
    GameContext ctx;
    Kingdom k = make_test_kingdom();
    PersonSystem::sync_kingdom_persons(ctx, k, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, k, 0);

    ArtifactSystem::on_kingdom_destroyed(ctx, k, 40);
    for (const Artifact& artifact : ctx.artifacts) {
        CHECK_EQ(artifact.current_owner_id, -1);
        CHECK(!artifact.lore_events.empty());
        CHECK(artifact.is_destroyed ||
              artifact.lore_events.back().find("灭亡") != std::string::npos);
    }
}

TEST_CASE(artifact_founding_has_physical_and_legitimacy_stats) {
    GameContext ctx;
    Kingdom k = make_test_kingdom();
    PersonSystem::sync_kingdom_persons(ctx, k, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, k, 0);

    const Artifact* crown = find_artifact_by_type(ctx, "Crown");
    const Artifact* weapon = find_artifact_by_type(ctx, "Weapon");
    CHECK(crown != nullptr);
    CHECK(weapon != nullptr);
    if (crown != nullptr) {
        CHECK_EQ(crown->kingdom_id, k.id);
        CHECK(crown->legitimacy_bonus > 0.0);
        CHECK(!crown->is_destroyed);
    }
    if (weapon != nullptr) {
        CHECK_EQ(weapon->kingdom_id, k.id);
        CHECK(weapon->martial_bonus > 0.0);
        CHECK_EQ(weapon->blood_soaked, 0);
    }
}

TEST_CASE(artifact_crown_grants_inertia_and_loss_adds_crisis_pressure) {
    GameContext ctx;
    Kingdom k = make_test_kingdom();
    PersonSystem::sync_kingdom_persons(ctx, k, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, k, 0);
    Person* king = ctx.find_person(k.ruler.person_id);
    CHECK(king != nullptr);
    if (king == nullptr) return;

    double pressure = 0.0;
    double inertia = 0.0;
    ArtifactSystem::apply_person_effects(ctx, *king, k, 1, pressure, inertia);
    CHECK(inertia >= Balance::ARTIFACT_CROWN_INERTIA_BONUS);

    Artifact* crown = ctx.find_artifact(ctx.artifacts[0].id);
    CHECK(crown != nullptr);
    if (crown != nullptr) crown->current_owner_id = -1;
    CHECK(ArtifactSystem::crown_is_lost(ctx, k));

    pressure = 0.0;
    inertia = 0.0;
    ArtifactSystem::apply_person_effects(ctx, *king, k, 2, pressure, inertia);
    CHECK(pressure >= Balance::ARTIFACT_CROWN_LOST_NOBLE_PRESSURE);
}

TEST_CASE(artifact_bloodthirst_raises_pressure_and_raid_preference) {
    GameContext ctx;
    Kingdom k = make_test_kingdom();
    PersonSystem::sync_kingdom_persons(ctx, k, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, k, 0);

    const int commander_id = k.military.commanders[0].person_id;
    Person* commander = ctx.find_person(commander_id);
    CHECK(commander != nullptr);
    if (commander == nullptr) return;

    Artifact* weapon = nullptr;
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.type == "Weapon") { weapon = &artifact; break; }
    }
    CHECK(weapon != nullptr);
    if (weapon == nullptr) return;
    weapon->blood_soaked = 12;

    double pressure = 0.0;
    double inertia = 0.0;
    ArtifactSystem::apply_person_effects(ctx, *commander, k, 3, pressure, inertia);
    CHECK(pressure >= 6.0);
    CHECK(commander->pref_raid > 0.0);
    CHECK(ArtifactSystem::martial_bonus_for_person(ctx, commander_id) > 0.0);
}

TEST_CASE(artifact_capital_capture_transfers_crown_and_shocks_old_owner) {
    GameContext ctx;
    Kingdom attacker = make_test_kingdom();
    attacker.id = 0;
    attacker.name = "攻国";
    attacker.ruler.name = "攻王";
    attacker.military.commanders[0].name = "攻将";
    Kingdom defender = make_test_kingdom();
    defender.id = 1;
    defender.name = "守国";
    defender.ruler.name = "守王";
    defender.military.commanders[0].name = "守将";
    PersonSystem::sync_kingdom_persons(ctx, attacker, 0);
    PersonSystem::sync_kingdom_persons(ctx, defender, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, attacker, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, defender, 0);

    Artifact* defender_crown = nullptr;
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.type == "Crown" && artifact.kingdom_id == defender.id) {
            defender_crown = &artifact;
            break;
        }
    }
    CHECK(defender_crown != nullptr);
    if (defender_crown == nullptr) return;
    const int defender_king_id = defender.ruler.person_id;

    ctx.global_rng.seed(1);
    ArtifactSystem::on_capital_captured(ctx, attacker, defender, 25);
    CHECK_EQ(defender_crown->current_owner_id, attacker.ruler.person_id);
    CHECK(ArtifactSystem::crown_is_lost(ctx, defender));
    Person* old_king = ctx.find_person(defender_king_id);
    CHECK(old_king != nullptr);
    if (old_king != nullptr) {
        CHECK(old_king->crown_loss_pressure >= Balance::CROWN_LOSS_PRESSURE);
    }
    bool has_loss_event = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find("王冠") != std::string::npos &&
            event.description.find("压力暴涨") != std::string::npos) {
            has_loss_event = true;
            break;
        }
    }
    CHECK(has_loss_event);
}

TEST_CASE(artifact_recapture_restores_crown_and_clears_shock) {
    GameContext ctx;
    Kingdom home = make_test_kingdom();
    home.id = 0;
    home.name = "故国";
    home.ruler.name = "故王";
    home.military.commanders[0].name = "故将";
    Kingdom enemy = make_test_kingdom();
    enemy.id = 1;
    enemy.name = "敌国";
    enemy.ruler.name = "敌王";
    enemy.military.commanders[0].name = "敌将";
    PersonSystem::sync_kingdom_persons(ctx, home, 0);
    PersonSystem::sync_kingdom_persons(ctx, enemy, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, home, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, enemy, 0);

    Artifact* crown = nullptr;
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.type == "Crown" && artifact.kingdom_id == home.id) {
            crown = &artifact;
            break;
        }
    }
    CHECK(crown != nullptr);
    if (crown == nullptr) return;

    ctx.global_rng.seed(1);
    ArtifactSystem::on_capital_captured(ctx, enemy, home, 10);
    CHECK_EQ(crown->current_owner_id, enemy.ruler.person_id);
    Person* home_king = ctx.find_person(home.ruler.person_id);
    CHECK(home_king != nullptr);
    if (home_king != nullptr) home_king->crown_loss_pressure = 20.0;

    ArtifactSystem::on_capital_captured(ctx, home, enemy, 11);
    CHECK_EQ(crown->current_owner_id, home.ruler.person_id);
    CHECK(!ArtifactSystem::crown_is_lost(ctx, home));
    if (home_king != nullptr) CHECK_EQ(home_king->crown_loss_pressure, 0.0);
}

TEST_CASE(artifact_destruction_is_recorded_in_lore) {
    GameContext ctx;
    Kingdom k = make_test_kingdom();
    PersonSystem::sync_kingdom_persons(ctx, k, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, k, 0);
    CHECK(!ctx.artifacts.empty());
    if (ctx.artifacts.empty()) return;

    const int artifact_id = ctx.artifacts[0].id;
    ArtifactSystem::destroy_artifact(ctx, artifact_id, 50);
    const Artifact* artifact = ctx.find_artifact(artifact_id);
    CHECK(artifact != nullptr);
    if (artifact != nullptr) {
        CHECK(artifact->is_destroyed);
        CHECK_EQ(artifact->current_owner_id, -1);
        CHECK(artifact->lore_events.back().find("化为灰烬") != std::string::npos);
    }
}

TEST_CASE(artifact_battle_blood_tracks_enemy_casualties) {
    GameContext ctx;
    Person commander;
    commander.name = "血将";
    commander.kingdom_id = 0;
    const int commander_id = ctx.add_person(commander);
    const int weapon_id = ArtifactSystem::ensure_weapon(ctx, commander_id, commander.name, 1);
    ArtifactSystem::on_battle_blood(ctx, commander_id, 120.0, 2);
    const Artifact* weapon = ctx.find_artifact(weapon_id);
    CHECK(weapon != nullptr);
    if (weapon != nullptr) CHECK(weapon->blood_soaked >= 10);
}

TEST_CASE(artifact_crown_loss_pressure_decays_with_network_distance) {
    GameContext ctx;
    Kingdom k = make_test_kingdom();
    PersonSystem::sync_kingdom_persons(ctx, k, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, k, 0);

    Person noble;
    noble.name = "远臣";
    noble.kingdom_id = k.id;
    noble.settlement_id = 2;
    const int noble_id = ctx.add_person(noble);
    Person* king = ctx.find_person(k.ruler.person_id);
    Person* distant = ctx.find_person(noble_id);
    CHECK(king != nullptr);
    CHECK(distant != nullptr);
    if (king == nullptr || distant == nullptr) return;

    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.type == "Crown") {
            artifact.current_owner_id = -1;
            break;
        }
    }
    CHECK(ArtifactSystem::crown_is_lost(ctx, k));

    ctx.network_distance[NetworkSystem::distance_key(king->id, distant->id)] = 10.0;
    double pressure = 0.0;
    double inertia = 0.0;
    ArtifactSystem::apply_person_effects(ctx, *distant, k, 2, pressure, inertia);
    CHECK(pressure > 0.0);
    CHECK(pressure < Balance::ARTIFACT_CROWN_LOST_NOBLE_PRESSURE);
}

TEST_CASE(artifact_capital_capture_can_escape_with_crown) {
    GameContext ctx;
    Kingdom attacker = make_test_kingdom();
    attacker.id = 0;
    attacker.name = "攻国";
    attacker.ruler.name = "攻王";
    attacker.military.commanders[0].name = "攻将";
    Kingdom defender = make_test_kingdom();
    defender.id = 1;
    defender.name = "守国";
    defender.ruler.name = "守王";
    defender.military.commanders[0].name = "守将";
    Settlement capital(0, 0, 100, true, "首都", 1.0, 1.0);
    capital.id = 10;
    Settlement refuge(1, 1, 80, false, "陪都", 0.5, 0.5);
    refuge.id = 11;
    defender.territory.settlements.push_back(capital);
    defender.territory.settlements.push_back(refuge);
    PersonSystem::sync_kingdom_persons(ctx, attacker, 0);
    PersonSystem::sync_kingdom_persons(ctx, defender, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, attacker, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, defender, 0);

    const int defender_king_id = defender.ruler.person_id;
    Person* old_king = ctx.find_person(defender_king_id);
    CHECK(old_king != nullptr);
    if (old_king == nullptr) return;
    old_king->settlement_id = capital.id;

    ctx.global_rng.seed(0);
    ArtifactSystem::on_capital_captured(ctx, attacker, defender, 25);

    CHECK(!ArtifactSystem::crown_is_lost(ctx, defender));
    CHECK_EQ(old_king->settlement_id, refuge.id);
    CHECK(defender.territory.settlements[1].is_capital);
    CHECK(!defender.territory.settlements[0].is_capital);
}

TEST_CASE(artifact_non_capital_rebellion_keeps_old_crown) {
    GameContext ctx;
    Kingdom mother = make_test_kingdom();
    PersonSystem::sync_kingdom_persons(ctx, mother, 0);
    ArtifactSystem::seed_founding_artifacts(ctx, mother, 0);
    const int old_king_id = mother.ruler.person_id;

    Person rebel;
    rebel.name = "叛军首领";
    rebel.kingdom_id = 1;
    const int rebel_id = ctx.add_person(rebel);

    ArtifactSystem::on_rebel_usurpation(
        ctx, mother, old_king_id, -1, rebel_id,
        mother.ruler.name, "", rebel.name, 10, false);

    CHECK(!ArtifactSystem::crown_is_lost(ctx, mother));
    for (const Artifact& artifact : ctx.artifacts) {
        if (artifact.type == "Crown" && artifact.kingdom_id == mother.id) {
            CHECK_EQ(artifact.current_owner_id, old_king_id);
        }
    }
}
