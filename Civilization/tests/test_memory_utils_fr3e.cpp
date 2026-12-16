#include "test_framework.h"

#include <string>
#include <vector>

#include "Constants.h"
#include "Kingdom.h"
#include "MemoryUtils.h"
#include "Types.h"

namespace {

MemoryEvent make_memory(int turn, int target, const std::string& text, double emotion) {
    MemoryEvent memory(turn, target, text, emotion);
    memory.target_name = "target_" + std::to_string(target);
    return memory;
}

}  // namespace

TEST_CASE(fr3e_trim_ruler_memories_caps_and_keeps_strongest) {
    std::vector<MemoryEvent> memories;
    for (int i = 0; i < 200; ++i) {
        memories.push_back(make_memory(i, i % 10, "weak", -1.0));
    }
    memories.push_back(make_memory(500, 42, "deep grudge", -100.0));
    memories.push_back(make_memory(501, 43, "strong grudge", -50.0));

    trim_memory_vector(memories, Balance::MEMORY_MAX_PER_RULER);

    CHECK_EQ(memories.size(), Balance::MEMORY_MAX_PER_RULER);
    bool has_deep = false;
    bool has_strong = false;
    for (const MemoryEvent& memory : memories) {
        if (memory.description == "deep grudge") has_deep = true;
        if (memory.description == "strong grudge") has_strong = true;
    }
    CHECK(has_deep);
    CHECK(has_strong);
}

TEST_CASE(fr3e_trim_prefers_distinct_targets_for_weak_memories) {
    std::vector<MemoryEvent> memories;
    memories.push_back(make_memory(1, 1, "same target 1", -10.0));
    memories.push_back(make_memory(2, 1, "same target 2", -9.0));
    memories.push_back(make_memory(3, 1, "same target 3", -8.0));
    memories.push_back(make_memory(4, 2, "other target 2", -1.0));
    memories.push_back(make_memory(5, 3, "other target 3", -2.0));

    trim_memory_vector(memories, 3);

    CHECK_EQ(memories.size(), static_cast<size_t>(3));
    bool has_target_1 = false;
    bool has_target_2 = false;
    bool has_target_3 = false;
    for (const MemoryEvent& memory : memories) {
        if (memory.target_kingdom_id == 1) has_target_1 = true;
        if (memory.target_kingdom_id == 2) has_target_2 = true;
        if (memory.target_kingdom_id == 3) has_target_3 = true;
    }
    CHECK(has_target_1);
    CHECK(has_target_2);
    CHECK(has_target_3);
}

TEST_CASE(fr3e_trim_commander_memories_caps_at_64) {
    Commander commander("Bran", 0.5, 0.5);
    for (int i = 0; i < 100; ++i) {
        commander.memories.push_back(make_memory(i, i % 5, "memory", -1.0));
    }

    trim_commander_memories(commander);

    CHECK_EQ(commander.memories.size(), Balance::MEMORY_MAX_PER_COMMANDER);
}

TEST_CASE(fr3e_inherit_replaces_old_memories_with_deep_hatred) {
    Kingdom kingdom;
    for (int i = 0; i < 150; ++i) {
        kingdom.ruler.memories.push_back(make_memory(i, 7, "old grudge", -40.0));
    }
    for (int i = 0; i < 20; ++i) {
        kingdom.ruler.memories.push_back(make_memory(i, 8, "old friendship", 10.0));
    }

    inherit_ruler_memories(kingdom, 77);

    CHECK_EQ(kingdom.ruler.memories.size(), Balance::MEMORY_MAX_PER_RULER);
    for (const MemoryEvent& memory : kingdom.ruler.memories) {
        CHECK(memory.emotion < 0.0);
        CHECK_EQ(memory.turn, 77);
        CHECK(memory.description.find("[传承]") == 0);
        CHECK_EQ(memory.target_name, std::string("target_7"));
        CHECK(memory.emotion > -16.0 - 1e-12);
        CHECK(memory.emotion < -16.0 + 1e-12);
    }
}

TEST_CASE(fr3e_inherit_is_idempotent_in_size) {
    Kingdom kingdom;
    for (int i = 0; i < 150; ++i) {
        kingdom.ruler.memories.push_back(make_memory(i, 7, "old grudge", -40.0));
    }

    inherit_ruler_memories(kingdom, 10);
    const size_t first_size = kingdom.ruler.memories.size();
    inherit_ruler_memories(kingdom, 20);

    CHECK_EQ(kingdom.ruler.memories.size(), first_size);
    CHECK(kingdom.ruler.memories.size() <= Balance::MEMORY_MAX_PER_RULER);
}
