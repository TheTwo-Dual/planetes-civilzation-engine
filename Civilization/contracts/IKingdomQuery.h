// ============================================================
// IKingdomQuery.h - read-only contract over a single kingdom
// Part of the contract layer introduced by the architecture
// decoupling refactor. Exposes domain summaries, never the
// kingdom's mutable storage.
// ============================================================
#ifndef CIVILIZATION_IKINGDOMQUERY_H
#define CIVILIZATION_IKINGDOMQUERY_H

#include <string>
#include <unordered_set>
#include <vector>

#include "Types.h"

class IKingdomQuery {
public:
    virtual ~IKingdomQuery() = default;

    virtual int id() const = 0;
    virtual const std::string& name() const = 0;
    virtual bool alive() const = 0;

    virtual const std::unordered_set<int>& territory() const = 0;
    virtual const std::vector<Settlement>& settlements() const = 0;

    virtual int total_population() const = 0;
    virtual double army() const = 0;
    virtual double food() const = 0;
    virtual double gold() const = 0;
    virtual double stability() const = 0;
    virtual double tech_level() const = 0;
};

#endif // CIVILIZATION_IKINGDOMQUERY_H
