// ============================================================
// IWorldQuery.h - read-only contract over the shared world maps
// Part of the contract layer introduced by the architecture
// decoupling refactor. Implemented by adapters, not by systems.
// ============================================================
#ifndef CIVILIZATION_IWORLDQUERY_H
#define CIVILIZATION_IWORLDQUERY_H

#include <array>

#include "Constants.h"

class IWorldQuery {
public:
    virtual ~IWorldQuery() = default;

    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual bool inside(int x, int y) const = 0;

    virtual int owner_at(int x, int y) const = 0;
    virtual double control_at(int x, int y) const = 0;
    virtual int road_at(int x, int y) const = 0;
    virtual std::array<double, CULTURE_DIM> culture_at(int x, int y) const = 0;
};

#endif // CIVILIZATION_IWORLDQUERY_H
