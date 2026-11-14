#include "test_framework.h"

#include <map>
#include <set>
#include <string>
#include <vector>

#include "DataRegistry.h"

namespace {

bool g_inited = false;

void ensure_data() {
    if (!g_inited) {
        init_data_registry();
        g_inited = true;
    }
}

bool dfs_has_cycle(int u, const std::vector<std::vector<int>>& adj, std::vector<int>& color) {
    color[u] = 1;
    for (int v : adj[u]) {
        if (color[v] == 1) return true;
        if (color[v] == 0 && dfs_has_cycle(v, adj, color)) return true;
    }
    color[u] = 2;
    return false;
}

} // namespace

TEST_CASE(tech_tree_integrity) {
    ensure_data();
    CHECK(!globalTechPool.empty());

    std::set<int> ids;
    for (const TechNode& t : globalTechPool) {
        int id = static_cast<int>(t.id);
        CHECK(id < static_cast<int>(TechID::NUM_TECHS));
        CHECK(ids.insert(id).second);
    }

    std::map<int, std::set<int>> conflicts;
    std::set<std::string> produced_flags;
    for (const TechNode& t : globalTechPool) {
        for (TechID p : t.prerequisites) {
            CHECK(ids.count(static_cast<int>(p)) == 1);
            CHECK(static_cast<int>(p) != static_cast<int>(t.id));
        }
        for (TechID c : t.conflicts) {
            conflicts[static_cast<int>(t.id)].insert(static_cast<int>(c));
        }
        for (const Effect& e : t.effects) {
            if (e.stat == EffectStat::UNLOCK_FLAG && !e.tag.empty()) {
                produced_flags.insert(e.tag);
            }
        }
    }

    for (const auto& kv : conflicts) {
        for (int c : kv.second) {
            CHECK(conflicts[c].count(kv.first) == 1);
        }
    }

    for (const TechNode& t : globalTechPool) {
        for (const std::string& flag : t.required_flags) {
            CHECK(produced_flags.count(flag) == 1);
        }
    }
}

TEST_CASE(tech_tree_prerequisites_acyclic) {
    ensure_data();
    int n = static_cast<int>(TechID::NUM_TECHS);
    std::vector<std::vector<int>> adj(n);
    for (const TechNode& t : globalTechPool) {
        for (TechID p : t.prerequisites) {
            adj[static_cast<int>(t.id)].push_back(static_cast<int>(p));
        }
    }
    std::vector<int> color(n, 0);
    bool cyclic = false;
    for (int i = 0; i < n && !cyclic; ++i) {
        if (color[i] == 0 && dfs_has_cycle(i, adj, color)) cyclic = true;
    }
    CHECK(!cyclic);
}
