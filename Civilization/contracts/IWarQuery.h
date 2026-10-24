// ============================================================
// IWarQuery.h - read-only contract over war state
// Part of the contract layer introduced by the architecture
// decoupling refactor.
// ============================================================
#ifndef CIVILIZATION_IWARQUERY_H
#define CIVILIZATION_IWARQUERY_H

#include "Types.h"

class IWarQuery {
public:
    virtual ~IWarQuery() = default;

    virtual bool is_at_war(int kingdom_a, int kingdom_b) const = 0;
    virtual int war_count(int kingdom_id) const = 0;
    virtual int kingdom_count() const = 0;
    virtual const WarState& war_state(int kingdom_a, int kingdom_b) const = 0;
};

#endif // CIVILIZATION_IWARQUERY_H
