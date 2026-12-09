#include "test_framework.h"

#include <string>

#include "ArtifactSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PersonSystem.h"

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
        CHECK(artifact.lore_events.back().find("灭亡") != std::string::npos);
    }
}
