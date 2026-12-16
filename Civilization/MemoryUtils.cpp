#include "MemoryUtils.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "Constants.h"
#include "Kingdom.h"

namespace {

struct RankedMemory {
    std::size_t index = 0;
    bool strong = false;
    double magnitude = 0.0;
    int turn = 0;
    int target = -1;
};

bool better_memory(const RankedMemory& a, const RankedMemory& b) {
    if (a.strong != b.strong) return a.strong > b.strong;
    if (a.magnitude != b.magnitude) return a.magnitude > b.magnitude;
    if (a.turn != b.turn) return a.turn > b.turn;
    if (a.target != b.target) return a.target < b.target;
    return a.index < b.index;
}

}  // namespace

void trim_memory_vector(std::vector<MemoryEvent>& memories, std::size_t cap) {
    if (cap == 0) {
        memories.clear();
        return;
    }
    if (memories.size() <= cap) return;

    std::vector<RankedMemory> ranked;
    ranked.reserve(memories.size());
    for (std::size_t i = 0; i < memories.size(); ++i) {
        const MemoryEvent& memory = memories[i];
        RankedMemory entry;
        entry.index = i;
        entry.magnitude = std::abs(memory.emotion);
        entry.strong = entry.magnitude >= Balance::MEMORY_STRONG_THRESHOLD;
        entry.turn = memory.turn;
        entry.target = memory.target_kingdom_id;
        ranked.push_back(entry);
    }

    std::vector<unsigned char> selected(memories.size(), 0);
    std::vector<std::size_t> chosen;
    chosen.reserve(cap);
    const auto take = [&](std::size_t index) {
        if (chosen.size() >= cap || selected[index]) return;
        selected[index] = 1;
        chosen.push_back(index);
    };
    const auto by_rank = [&](std::size_t a, std::size_t b) {
        return better_memory(ranked[a], ranked[b]);
    };

    std::vector<std::size_t> strong_indices;
    for (const RankedMemory& entry : ranked) {
        if (entry.strong) strong_indices.push_back(entry.index);
    }
    if (!strong_indices.empty()) {
        std::map<int, std::size_t> best_for_target;
        for (std::size_t index : strong_indices) {
            auto it = best_for_target.find(ranked[index].target);
            if (it == best_for_target.end() || by_rank(index, it->second)) {
                best_for_target[ranked[index].target] = index;
            }
        }
        std::vector<std::size_t> target_best;
        target_best.reserve(best_for_target.size());
        for (const auto& entry : best_for_target) target_best.push_back(entry.second);
        std::sort(target_best.begin(), target_best.end(), by_rank);
        for (std::size_t index : target_best) take(index);

        if (chosen.size() < cap) {
            std::sort(strong_indices.begin(), strong_indices.end(), by_rank);
            for (std::size_t index : strong_indices) take(index);
        }
    }

    if (chosen.size() < cap) {
        std::map<int, std::size_t> best_for_target;
        for (const RankedMemory& entry : ranked) {
            if (selected[entry.index]) continue;
            auto it = best_for_target.find(entry.target);
            if (it == best_for_target.end() || by_rank(entry.index, it->second)) {
                best_for_target[entry.target] = entry.index;
            }
        }
        std::vector<std::size_t> target_best;
        target_best.reserve(best_for_target.size());
        for (const auto& entry : best_for_target) target_best.push_back(entry.second);
        std::sort(target_best.begin(), target_best.end(), by_rank);
        for (std::size_t index : target_best) take(index);
    }

    if (chosen.size() < cap) {
        std::vector<std::size_t> remaining;
        for (const RankedMemory& entry : ranked) {
            if (!selected[entry.index]) remaining.push_back(entry.index);
        }
        std::sort(remaining.begin(), remaining.end(), by_rank);
        for (std::size_t index : remaining) take(index);
    }

    std::sort(chosen.begin(), chosen.end());
    std::vector<MemoryEvent> trimmed;
    trimmed.reserve(chosen.size());
    for (std::size_t index : chosen) trimmed.push_back(std::move(memories[index]));
    memories.swap(trimmed);
}

void trim_ruler_memories(Kingdom& kingdom) {
    trim_memory_vector(kingdom.ruler.memories, Balance::MEMORY_MAX_PER_RULER);
}

void trim_commander_memories(Commander& commander) {
    trim_memory_vector(commander.memories, Balance::MEMORY_MAX_PER_COMMANDER);
}

void inherit_ruler_memories(Kingdom& kingdom, int turn) {
    std::vector<MemoryEvent> inherited;
    inherited.reserve(std::min(kingdom.ruler.memories.size(),
                               Balance::MEMORY_MAX_PER_RULER));
    for (const MemoryEvent& memory : kingdom.ruler.memories) {
        if (memory.emotion >= -5.0) continue;
        MemoryEvent copy(turn, memory.target_kingdom_id,
                         "[传承]" + memory.description,
                         memory.emotion * 0.4);
        copy.target_name = memory.target_name;
        inherited.push_back(std::move(copy));
    }
    trim_memory_vector(inherited, Balance::MEMORY_MAX_PER_RULER);
    kingdom.ruler.memories.swap(inherited);
}
