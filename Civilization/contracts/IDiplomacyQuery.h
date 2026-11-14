// ============================================================
// IDiplomacyQuery.h - read-only contract over diplomatic relations
// Part of the contract layer introduced by the architecture
// decoupling refactor.
// ============================================================
#ifndef CIVILIZATION_IDIPLOMACYQUERY_H
#define CIVILIZATION_IDIPLOMACYQUERY_H

class IDiplomacyQuery {
public:
    virtual ~IDiplomacyQuery() = default;

    virtual double relation(int kingdom_a, int kingdom_b) const = 0;
    virtual bool allied(int kingdom_a, int kingdom_b) const = 0;
};

#endif // CIVILIZATION_IDIPLOMACYQUERY_H
