#ifndef CIVILIZATION_ITRADEQUERY_H
#define CIVILIZATION_ITRADEQUERY_H

#include "TradeState.h"

class ITradeQuery {
public:
    virtual ~ITradeQuery() = default;

    virtual int route_count() const = 0;
    virtual int settlement_count() const = 0;
    virtual const TradeRoute* route_between(int from_id, int to_id) const = 0;
    virtual const SettlementRecord* settlement(int id) const = 0;
};

#endif
