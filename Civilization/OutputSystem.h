// ============================================================
// OutputSystem.h - OutputSystem
// ============================================================
#ifndef CIVILIZATION_OUTPUTSYSTEM_H
#define CIVILIZATION_OUTPUTSYSTEM_H

#include <string>

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "GameContext.h"

double economy_rating(const Kingdom& k);
double tech_rating(const Kingdom& k);
double military_rating(const Kingdom& k);
double political_rating(const Kingdom& k);
void write_kingdom_file(GameContext& ctx, const Kingdom& k, const std::string& dir);
void write_fallen_kingdoms_file(const std::vector<Kingdom>& all_kingdoms,
                                const std::string& dir);
void write_international_events_file(GameContext& ctx, const std::vector<EventRecord>& events,
                                       const std::string& dir);
void write_roads_file(GameContext& ctx, const std::vector<Kingdom>& kingdoms, const std::string& dir);
void write_territory_file(const std::vector<Kingdom>& kingdoms, const std::string& dir);
void write_history_file(const std::vector<EventRecord>& events, const std::string& dir);
void write_chronicle_file(const std::vector<EventRecord>& events, const std::string& dir);
void write_legends_file(GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                        const std::string& dir);
void append_world_stability_assessment(GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                                       const std::string& dir);

#endif // CIVILIZATION_OUTPUTSYSTEM_H

