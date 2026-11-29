#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <array>
#include <random>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cfloat>
#include <climits>
#include <limits>
#include <queue>
#include <unordered_set>
#include <unordered_map>
#include <memory>
#include <functional>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <map>

#include "Constants.h"
#include "contracts/BalanceTable.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "WarSystem.h"
#include "GlobalState.h"
#include "TechSystem.h"
#include "EventSystem.h"
#include "Common.h"
#include "SystemCalc.h"
#include "PoliticsSystem.h"
#include "RoadSystem.h"
#include "contracts/ContractAdapters.h"
#include "war/AttackCalc.h"
#include "war/DefenseCalc.h"
#include "war/CombatResolver.h"
#include "war/CasualtyCalc.h"
#include "war/ExhaustionUpdater.h"
#include "TradeSystem.h"

std::vector<int> get_enemy_border_tiles(GameContext& ctx, const Kingdom& attacker, const Kingdom& defender) {
    std::vector<int> enemy_tiles;
    WorldQueryAdapter world(ctx);
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    for (int idx : defender.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        for (int d = 0; d < 4; ++d) {
            int nx = x + dx[d];
            int ny = y + dy[d];
            if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
            if (world.owner_at(nx, ny) == attacker.id) {
                enemy_tiles.push_back(idx);
                break;
            }
        }
    }
    return enemy_tiles;
}
static bool capital_has_wonder(const Kingdom& k) {
    for (const auto& s : k.territory.settlements) {
        if (!s.is_capital) continue;
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt && bd.is_wonder) return true;
            }
        }
    }
    return false;
}
static bool kingdom_has_wonder(const Kingdom& k) {
    for (const auto& s : k.territory.settlements) {
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt && bd.is_wonder) return true;
            }
        }
        for (BuildingType bt : s.construction_queue) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt && bd.is_wonder) return true;
            }
        }
    }
    return false;
}



void check_surrender(GameContext& ctx, Kingdom& a, Kingdom& b, int turn) {
    WorldQueryAdapter world(ctx);
    WarQueryAdapter war(ctx);
    // ---- 检查 a 是否向 b 投降 ----
    bool a_surrender = false;
    // 条件1：军队极少且稳定度极低
    if (a.military.army() < 5.0 && a.politics.stability < 20.0) a_surrender = true;
    // 条件2：首都沦陷（首都格被 b 占领）
    Position cap_a = a.get_capital_position();
    if (cap_a.x != -1 && world.owner_at(cap_a.x, cap_a.y) == b.id) a_surrender = true;
    // 条件3：厌战值超过 90
    if (war.war_state(a.id, b.id).exhaustion > 90.0) a_surrender = true;
    // 死战不退：有血性的国王或首都拥有奇观，拒绝投降
    if (a.personality.caution < 0.4 || capital_has_wonder(a)) {
        a_surrender = false;
    }

    if (a_surrender) {
        // ---- 执行投降 ----
        ctx.warMatrix[a.id][b.id] = 0;
        ctx.warMatrix[b.id][a.id] = 0;
        ctx.warStateMatrix[a.id][b.id] = WarState();
        ctx.warStateMatrix[b.id][a.id] = WarState();

        // 割让 10% 领土给胜利方（随机选取）
        int tiles_to_lose = static_cast<int>(a.territory.tiles.size() * 0.1);
        if (tiles_to_lose > 0) {
            std::vector<int> tiles(a.territory.tiles.begin(), a.territory.tiles.end());
            std::shuffle(tiles.begin(), tiles.end(), ctx.global_rng);
            for (int i = 0; i < tiles_to_lose && i < (int)tiles.size(); ++i) {
                int idx = tiles[i];
                int x = idx % WORLD_WIDTH, y = idx / WORLD_WIDTH;
                ctx.ownerMap[y][x] = b.id;
                ctx.controlMap[y][x] = 0.5;
                ctx.cultureMap[y][x] = b.culture.values;
                a.territory.tiles.erase(idx);
                b.territory.tiles.insert(idx);
                for (int si = 0; si < (int)a.territory.settlements.size(); ++si) {
                    if (a.territory.settlements[si].pos.x == x && a.territory.settlements[si].pos.y == y) {
                        a.territory.settlements.erase(a.territory.settlements.begin() + si);
                        a.update_cached_effects(ctx);
                        break;
                    }
                }
            }
        }
        // 赔款（从 a 转移 100 金币给 b，若不足则全部转移）
        double transfer_gold = std::min(100.0, a.economy.gold);
        a.economy.gold -= transfer_gold;
        b.economy.gold += transfer_gold;

        // 稳定度恢复（投降方稳定度回升）
        a.politics.stability = std::min(MAX_STABILITY, a.politics.stability + 15.0);

        // 记录事件
        std::ostringstream oss;
        oss << a.name << " 向 " << b.name << " 投降！割让 " << tiles_to_lose << " 格领土，赔款 " << transfer_gold << " 金币。";
        EventRecord event(turn, format_time(turn), EventType::WAR, a.id, oss.str(), true);
        event.involved_kingdom_ids = {a.id, b.id};
        ctx.globalEventLog.push_back(event);
        apply_surrender_diplomatic_penalty(ctx, a, b, turn);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
        return;  // 本对战争已结束，不再检查反向
    }

    // ---- 检查 b 是否向 a 投降（对称逻辑） ----
    bool b_surrender = false;
    if (b.military.army() < 5.0 && b.politics.stability < 20.0) b_surrender = true;
    Position cap_b = b.get_capital_position();
    if (cap_b.x != -1 && world.owner_at(cap_b.x, cap_b.y) == a.id) b_surrender = true;
    if (war.war_state(b.id, a.id).exhaustion > 90.0) b_surrender = true;
    // 死战不退：有血性的国王或首都拥有奇观，拒绝投降
    if (b.personality.caution < 0.4 || capital_has_wonder(b)) {
        b_surrender = false;
    }

    if (b_surrender) {
        ctx.warMatrix[a.id][b.id] = 0;
        ctx.warMatrix[b.id][a.id] = 0;
        ctx.warStateMatrix[a.id][b.id] = WarState();
        ctx.warStateMatrix[b.id][a.id] = WarState();

        int tiles_to_lose = static_cast<int>(b.territory.tiles.size() * 0.1);
        if (tiles_to_lose > 0) {
            std::vector<int> tiles(b.territory.tiles.begin(), b.territory.tiles.end());
            std::shuffle(tiles.begin(), tiles.end(), ctx.global_rng);
            for (int i = 0; i < tiles_to_lose && i < (int)tiles.size(); ++i) {
                int idx = tiles[i];
                int x = idx % WORLD_WIDTH, y = idx / WORLD_WIDTH;
                ctx.ownerMap[y][x] = a.id;
                ctx.controlMap[y][x] = 0.5;
                ctx.cultureMap[y][x] = a.culture.values;
                b.territory.tiles.erase(idx);
                a.territory.tiles.insert(idx);
                for (int si = 0; si < (int)b.territory.settlements.size(); ++si) {
                    if (b.territory.settlements[si].pos.x == x && b.territory.settlements[si].pos.y == y) {
                        b.territory.settlements.erase(b.territory.settlements.begin() + si);
                        b.update_cached_effects(ctx);
                        break;
                    }
                }
            }
        }
        double transfer_gold = std::min(100.0, b.economy.gold);
        b.economy.gold -= transfer_gold;
        a.economy.gold += transfer_gold;
        b.politics.stability = std::min(MAX_STABILITY, b.politics.stability + 15.0);

        std::ostringstream oss;
        oss << b.name << " 向 " << a.name << " 投降！割让 " << tiles_to_lose << " 格领土，赔款 " << transfer_gold << " 金币。";
        EventRecord event(turn, format_time(turn), EventType::WAR, b.id, oss.str(), true);
        event.involved_kingdom_ids = {a.id, b.id};
        ctx.globalEventLog.push_back(event);
        apply_surrender_diplomatic_penalty(ctx, b, a, turn);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }
}
void process_support_arrivals(GameContext& ctx, Kingdom& k, int turn) {
    for (auto& s : k.territory.settlements) {
        // 检查是否有支援在本回合到达
        if (s.support_arrival_turn == turn && s.support_source_settlement_id >= 0) {
            int src_id = s.support_source_settlement_id;
            Settlement* src_ptr = find_settlement_by_id(k, src_id);
            if (src_ptr != nullptr) {
                Settlement& src = *src_ptr;
                // 转移支援兵力（源驻军的一半，但保留至少 GARRISON_SOURCE_MIN）
                double transfer = src.garrison * kBalanceDefinitions.at(BalanceKey::SUPPORT_TRANSFER_RATIO);
                // 确保源定居点至少保留最小驻军
                transfer = std::min(transfer, src.garrison - kBalanceDefinitions.at(BalanceKey::GARRISON_SOURCE_MIN));
                if (transfer > 0.1) {
                    src.garrison -= transfer;
                    s.garrison += transfer;
                    // 记录事件（可选）
                    std::ostringstream oss;
                    oss << k.name << " 的定居点 " << s.name 
                        << " 收到来自 " << src.name << " 的支援（" 
                        << std::fixed << std::setprecision(0) << transfer << " 兵力）。";
                    EventRecord event(turn, format_time(turn), EventType::WAR, 
                                      k.id, oss.str(), false, s.pos.x, s.pos.y);
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
            }
            // 清除支援标记（无论源是否仍存在）
            s.support_arrival_turn = -1;
            s.support_source_settlement_id = -1;
        }
    }
}
static const char* dominant_troop_name(double inf, double cav, double arc) {
    if (inf >= cav && inf >= arc) return "步兵";
    if (cav >= arc) return "骑兵";
    return "弓兵";
}
static const char* religion_display_name(ReligionType t) {
    switch (t) {
        case ReligionType::POLYTHEIST: return "多神教";
        case ReligionType::MONOTHEIST: return "一神教";
        case ReligionType::HUMANIST: return "人文主义";
        default: return "泛灵论";
    }
}

void process_wars(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    size_t n = kingdoms.size();
    if (n < 2) return;

    WorldQueryAdapter world_q(ctx);
    WarQueryAdapter war(ctx);

    // 收集所有战争对
    std::vector<std::pair<int,int>> war_pairs;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            if (war.is_at_war(static_cast<int>(i), static_cast<int>(j))) {
                war_pairs.push_back({static_cast<int>(i), static_cast<int>(j)});
            }
        }
    }
	
	
    // 对每对战争双方
    for (auto& wp : war_pairs) {
        // 随机决定进攻方与防守方，模拟双向战争
        Kingdom* attacker_ptr = &kingdoms[wp.first];
        Kingdom* defender_ptr = &kingdoms[wp.second];
        std::uniform_real_distribution<double> swap_prob(0.0, 1.0);
        if (swap_prob(ctx.global_rng) < 0.5) {
            std::swap(attacker_ptr, defender_ptr);
        }
        Kingdom& attacker = *attacker_ptr;
        Kingdom& defender = *defender_ptr;
        if (!attacker.alive || !defender.alive) continue;
        bool reported_capture = false;
        
        // ===== 保存战斗前军队数量（用于计算损失比例） =====
		double initial_atk_army = attacker.military.army();
		double initial_def_army = defender.military.army();

        // 获取双方首都位置（用于距离计算）
        Position atk_cap = attacker.get_capital_position();
        Position def_cap = defender.get_capital_position();
        if (atk_cap.x == -1 || def_cap.x == -1) continue; // 无首都则无法作战

        // Get the defender border tiles.
        // Only the defender's border tiles are needed (attack target selection).
        // Whether the kingdoms share a border is decided by
        // SystemCalc::kingdoms_share_border, equivalent to the old
        // attacker_border.empty() check without building the unused vector.
        std::vector<int> defender_border = get_enemy_border_tiles(ctx, attacker, defender);
        // Per the #4 equivalence argument defender_border is non-empty whenever
        // the kingdoms share a border; kept as a defensive precondition.
        if (!SystemCalc::kingdoms_share_border(ctx, attacker, defender) || defender_border.empty()) continue;

        // 随机选择最多5个目标格进行攻击
        int max_attacks = std::min(5, static_cast<int>(defender_border.size()));
        std::shuffle(defender_border.begin(), defender_border.end(), ctx.global_rng);

        for (int k = 0; k < max_attacks; ++k) {
            int target_idx = defender_border[k];
            int tx = target_idx % WORLD_WIDTH;
            int ty = target_idx / WORLD_WIDTH;

            // ---------- 1. 计算攻击方有效攻击力（AttackCalc） ----------
            war::CombatInputs in;
            in.tile_x = tx;
            in.tile_y = ty;
            in.terrain = static_cast<int>(world.get(LAYER_TERRAIN, tx, ty));
            in.coast = static_cast<int>(world.get(LAYER_COASTTYPE, tx, ty));
            in.road = (world_q.road_at(tx, ty) != 0);
            in.attacker_army = attacker.military.army();
            in.attacker_infantry = attacker.military.infantry;
            in.attacker_cavalry = attacker.military.cavalry;
            in.attacker_archers = attacker.military.archers;
            in.defender_infantry = defender.military.infantry;
            in.defender_cavalry = defender.military.cavalry;
            in.defender_archers = defender.military.archers;
            in.attacker_aggression = 0.5;
            if (!attacker.military.commanders.empty() && attacker.active_cmd_index >= 0 &&
                attacker.active_cmd_index < static_cast<int>(attacker.military.commanders.size())) {
                in.attacker_aggression = attacker.military.commanders[attacker.active_cmd_index].aggression;
            }
            in.attacker_military_mod = attacker.mods.military_mod;
            in.attacker_attack_bonus = attacker.mods.attack_bonus;
            in.attacker_capital_x = atk_cap.x;
            in.attacker_capital_y = atk_cap.y;
            double atk_power = war::compute_attack_power(in);

            // ---------- 2. 计算防守方有效防御力（DefenseCalc） ----------
            // 查找目标格是否属于某个定居点
            int settlement_idx = -1;
            double garrison_at_target = 0.0;
            for (size_t si = 0; si < defender.territory.settlements.size(); ++si) {
                const auto& s = defender.territory.settlements[si];
                if (s.pos.x == tx && s.pos.y == ty) {
                    settlement_idx = static_cast<int>(si);
                    // 使用该定居点的驻军
                    garrison_at_target = s.garrison;
                    break;
                }
            }
			
			// ---------- [新增] 驻军支援调度 ----------
			if (settlement_idx != -1) {
			    Settlement& target_sett = defender.territory.settlements[settlement_idx];
			    // 检查该定居点是否已有支援在路上
    			if (target_sett.support_arrival_turn == -1) {
        			// 驻军低于阈值时触发支援请求
        			if (target_sett.garrison < kBalanceDefinitions.at(BalanceKey::GARRISON_SUPPORT_THRESHOLD)) {
        			    // 寻找最近的、驻军充足的定居点作为支援源
        			    int best_src_idx = -1;
        			    double best_dist = 1e9;
            			for (size_t si = 0; si < defender.territory.settlements.size(); ++si) {
                			if (si == static_cast<size_t>(settlement_idx)) continue;
                			const Settlement& src = defender.territory.settlements[si];
                			// 源定居点必须有足够的驻军
                			if (src.garrison < kBalanceDefinitions.at(BalanceKey::GARRISON_SOURCE_MIN) + 10.0) continue;
                			// 计算距离（曼哈顿距离）
                			double dist = std::abs(src.pos.x - target_sett.pos.x) 
                			            + std::abs(src.pos.y - target_sett.pos.y);
                			if (dist < best_dist && dist < kBalanceCounts.at(BalanceCountKey::SUPPORT_MAX_SEARCH_RADIUS)) {
                			    best_dist = dist;
                			    best_src_idx = static_cast<int>(si);
                			}
        			    }
        			    if (best_src_idx != -1) {
        			        // 计算行军回合数（至少1回合）
        			        int travel_turns = std::max(1, static_cast<int>(std::ceil(best_dist / kBalanceDefinitions.at(BalanceKey::SUPPORT_TRAVEL_SPEED))));
        			        target_sett.support_arrival_turn = turn + travel_turns;
        			        target_sett.support_source_settlement_id = defender.territory.settlements[best_src_idx].id;
        			        // 可选：记录调度事件（为了减少日志噪音，暂时不记录）
            			}
		        }
		    }
		}
		// ---------- 支援调度结束 ----------
			
            in.defender_army = defender.military.army();
            in.on_settlement = (settlement_idx != -1);
            in.defender_garrison = garrison_at_target;
            in.defender_caution = 0.5;
            if (!defender.military.commanders.empty() && defender.active_cmd_index >= 0 &&
                defender.active_cmd_index < static_cast<int>(defender.military.commanders.size())) {
                in.defender_caution = defender.military.commanders[defender.active_cmd_index].caution;
            }
            in.defender_military_mod = defender.mods.military_mod;
            in.defender_defense_bonus = defender.mods.defense_bonus;
            in.defender_capital_x = def_cap.x;
            in.defender_capital_y = def_cap.y;
            double def_power = war::compute_defense_power(in);
            if (defender.personality.caution > 0.7) {
                def_power *= 1.2;
            }

            // ---------- 3. 战斗判定（CombatResolver） ----------
            war::CombatResult combat = war::resolve_combat(atk_power, def_power, in.road, ctx.global_rng);
            double effective_atk = combat.effective_attack;
            double effective_def = combat.effective_defense;

            // 战斗结果
            if (combat.attacker_wins) {
                // 攻击成功
                double control_change = combat.control_change;
                double new_control = world_q.control_at(tx, ty) - control_change;

                if (new_control <= 0.0) {
                    // ---------- 格子易主 ----------
                    new_control = 0.0;
                    // 旧主移除
                    defender.territory.tiles.erase(target_idx);
                    // 新主占领
                    ctx.ownerMap[ty][tx] = attacker.id;
                    ctx.controlMap[ty][tx] = 0.5;
                    ctx.cultureMap[ty][tx] = attacker.culture.values;
                    attacker.territory.tiles.insert(target_idx);

                    // 检查防守方在该格是否有补给站，若有则移除
                    destroy_supply_station_if_occupied(ctx, defender, world, tx, ty, turn);

                    // ---------- 检查该格是否是定居点位置，如果是则移除定居点 ----------
                    std::string captured_settlement;
                    if (settlement_idx != -1) {
                        captured_settlement = defender.territory.settlements[settlement_idx].name;

                        // 城陷后掠走城内奇观，易主给攻占方
                        std::vector<BuildingType> captured_wonders;
                        for (BuildingType bt : defender.territory.settlements[settlement_idx].buildings) {
                            for (const auto& bd : globalBuildingData) {
                                if (bd.type == bt && bd.is_wonder) { captured_wonders.push_back(bt); break; }
                            }
                        }
                        for (BuildingType bt : defender.territory.settlements[settlement_idx].construction_queue) {
                            for (const auto& bd : globalBuildingData) {
                                if (bd.type == bt && bd.is_wonder) { captured_wonders.push_back(bt); break; }
                            }
                        }
                        for (BuildingType wt : captured_wonders) {
                            auto& def_w = defender.territory.wonders_built;
                            def_w.erase(std::remove(def_w.begin(), def_w.end(), wt), def_w.end());
                            attacker.territory.wonders_built.push_back(wt);
                            std::ostringstream woss;
                            woss << attacker.name << " 攻陷 " << captured_settlement
                                 << "，将奇观 " << building_name(wt) << " 掠为己有！";
                            EventRecord wev(turn, format_time(turn), EventType::WAR, attacker.id, woss.str(), true);
                            wev.involved_kingdom_ids = {attacker.id, defender.id};
                            wev.x = tx;
                            wev.y = ty;
                            ctx.globalEventLog.push_back(wev);
                        }
                                                // ---------- 难民潮：失城者 30% 人口逃亡 ----------
                        int fallen_pop = defender.territory.settlements[settlement_idx].population;
                        int refugee_loss = fallen_pop * 30 / 100;
                        if (refugee_loss > 0) {
                            int refugees = refugee_loss / 2;
                            Kingdom* refuge_target = nullptr;
                            bool cultural_asylum = false;
                            // 优先：同教且非交战的邻国
                            for (auto& nk : kingdoms) {
                                if (!nk.alive) continue;
                                if (nk.id == defender.id || nk.id == attacker.id) continue;
                                if (nk.politics.religion_type != defender.politics.religion_type) continue;
                                if (SystemCalc::at_war(ctx, defender, nk)) continue;
                                if (!SystemCalc::kingdoms_share_border(ctx, defender, nk)) continue;
                                refuge_target = &nk;
                                break;
                            }
                            // 次选：文化相似度 > 0.5 的接壤邻国（不计交战）
                            if (refuge_target == nullptr) {
                                for (auto& nk : kingdoms) {
                                    if (!nk.alive) continue;
                                    if (nk.id == defender.id || nk.id == attacker.id) continue;
                                    if (!SystemCalc::kingdoms_share_border(ctx, defender, nk)) continue;
                                    if (cosine_similarity(defender.culture.values, nk.culture.values) <= 0.5) continue;
                                    refuge_target = &nk;
                                    cultural_asylum = true;
                                    break;
                                }
                            }
                            if (refuge_target != nullptr && refugees > 0 &&
                                    !refuge_target->territory.settlements.empty()) {
                                std::uniform_int_distribution<size_t> city_dist(0, refuge_target->territory.settlements.size() - 1);
                                Settlement& dest = refuge_target->territory.settlements[city_dist(ctx.global_rng)];
                                if (dest.age_groups.empty()) {
                                    dest.population = std::max(Balance::MIN_SETTLEMENT_POP, dest.population + refugees);
                                } else {
                                    dest.age_groups[0] += refugees;
                                    dest.population = dest.get_total_pop();
                                }
                                double stability_loss = cultural_asylum ? -3.0 : -2.0;
                                refuge_target->politics.stability = std::max(MIN_STABILITY, refuge_target->politics.stability + stability_loss);
                                std::ostringstream ross;
                                ross << defender.name << " 陷落引发难民潮，";
                                if (cultural_asylum) {
                                    ross << "难民不顾战火涌入 " << refuge_target->name << "。";
                                } else {
                                    ross << "大量难民涌入 " << refuge_target->name << "。";
                                }
                                EventRecord rev(turn, format_time(turn), EventType::POLITICAL, refuge_target->id, ross.str(), true);
                                rev.involved_kingdom_ids = {defender.id, refuge_target->id};
                                rev.x = tx;
                                rev.y = ty;
                                ctx.globalEventLog.push_back(rev);
                            } else if (refuge_target == nullptr) {
                                // 兜底：30% 人口滞留该国其他尚未沦陷的城市（国内难民）
                                std::vector<Settlement*> domestic;
                                for (size_t si = 0; si < defender.territory.settlements.size(); ++si) {
                                    if (si == static_cast<size_t>(settlement_idx)) continue;
                                    domestic.push_back(&defender.territory.settlements[si]);
                                }
                                if (!domestic.empty()) {
                                    int domestic_refugees = refugee_loss;
                                    int per_city = domestic_refugees / static_cast<int>(domestic.size());
                                    int remainder = domestic_refugees % static_cast<int>(domestic.size());
                                    for (size_t di = 0; di < domestic.size(); ++di) {
                                        Settlement& dst = *domestic[di];
                                        int add = per_city + (di < static_cast<size_t>(remainder) ? 1 : 0);
                                        if (dst.age_groups.empty()) {
                                            dst.population = std::max(Balance::MIN_SETTLEMENT_POP, dst.population + add);
                                        } else {
                                            dst.age_groups[0] += add;
                                            dst.population = dst.get_total_pop();
                                        }
                                    }
                                    std::ostringstream doss;
                                    doss << defender.name << " 陷落引发难民潮，难民滞留国内其他城市。";
                                    EventRecord dev(turn, format_time(turn), EventType::POLITICAL, defender.id, doss.str(), true);
                                    dev.involved_kingdom_ids = {defender.id};
                                    dev.x = tx;
                                    dev.y = ty;
                                    ctx.globalEventLog.push_back(dev);
                                }
                            }
                        }

// ---------- 信仰清洗：异端占领强制转化 ----------
                        if (attacker.politics.religion_type != defender.politics.religion_type) {
                            attacker.politics.stability = std::max(MIN_STABILITY, attacker.politics.stability - 5.0);
                            std::ostringstream poss;
                            poss << attacker.name << " 在 " << captured_settlement << " 强行推行 "
                                 << religion_display_name(attacker.politics.religion_type) << "，引发流血冲突。";
                            EventRecord pev(turn, format_time(turn), EventType::POLITICAL, attacker.id, poss.str(), true);
                            pev.involved_kingdom_ids = {attacker.id, defender.id};
                            pev.x = tx;
                            pev.y = ty;
                            ctx.globalEventLog.push_back(pev);
                        }
                        // 移除该定居点
                        defender.territory.settlements.erase(defender.territory.settlements.begin() + settlement_idx);
                        defender.update_cached_effects(ctx);
                    }

                    if (!reported_capture) {
                        std::ostringstream oss;
                        oss << attacker.name << " 的 "
                            << dominant_troop_name(attacker.military.infantry, attacker.military.cavalry, attacker.military.archers)
                            << " 军团 击溃了 " << defender.name << " 的 "
                            << dominant_troop_name(defender.military.infantry, defender.military.cavalry, defender.military.archers)
                            << " 防线，成功攻占 (" << tx << ", " << ty << ")。";
                        if (!captured_settlement.empty()) {
                            oss << "定居点 " << captured_settlement << " 遭到洗劫！";
                        }
                        EventRecord event(turn, format_time(turn), EventType::WAR, attacker.id, oss.str(), true);
                        event.involved_kingdom_ids = {attacker.id, defender.id};
                        event.x = tx;
                        event.y = ty;
                        ctx.globalEventLog.push_back(event);
                        reported_capture = true;
                    }

                    // ---------- 兵力损失（绝对值 + 动态战损比，CasualtyCalc） ----------
                    war::CasualtyInputs cin;
                    cin.attacker_wins = true;
                    cin.attack_power = effective_atk;
                    cin.defense_power = effective_def;
                    cin.attacker_army = attacker.military.army();
                    cin.defender_army = defender.military.army();
                    war::CasualtyResult cas = war::compute_casualties(cin, ctx.global_rng);

                    defender.military.infantry = std::max(0.0, defender.military.infantry - cas.defender_loss - cas.defender_percent_loss);
                    attacker.military.infantry = std::max(0.0, attacker.military.infantry - cas.attacker_loss - cas.attacker_percent_loss);

                    // 人口损耗（征兵损耗）
                    // 防守方人口扣除
                    if (!defender.territory.settlements.empty()) {
                        int total_pop = defender.total_population();
                        if (total_pop > 0) {
                            double ratio_pop = std::min(0.2, static_cast<double>(cas.defender_pop_loss) / total_pop);
                            for (auto& s : defender.territory.settlements) {
                                s.population = std::max(kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP),
                                                        s.population - static_cast<int>(s.population * ratio_pop));
                            }
                        }
                    }
                    // 攻击方人口扣除
                    if (!attacker.territory.settlements.empty()) {
                        int total_pop = attacker.total_population();
                        if (total_pop > 0) {
                            double ratio_pop = std::min(0.2, static_cast<double>(cas.attacker_pop_loss) / total_pop);
                            for (auto& s : attacker.territory.settlements) {
                                s.population = std::max(kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP),
                                                        s.population - static_cast<int>(s.population * ratio_pop));
                            }
                        }
                    }

                    // 战争额外金币消耗（军需）
                    defender.economy.gold = std::max(0.0, defender.economy.gold + cas.defender_gold_delta);
                    attacker.economy.gold = std::max(0.0, attacker.economy.gold + cas.attacker_gold_delta);

                } else {
                    // 未占领，但控制度下降
                    ctx.controlMap[ty][tx] = new_control;
                    defender.economy.gold = std::max(0.0, defender.economy.gold - 10.0);
                    attacker.economy.gold = std::max(0.0, attacker.economy.gold - 10.0);
                }
            } else {
                // 攻击失败（CasualtyCalc）
                war::CasualtyInputs cin;
                cin.attacker_wins = false;
                cin.attacker_army = attacker.military.army();
                cin.defender_army = defender.military.army();
                war::CasualtyResult cas = war::compute_casualties(cin, ctx.global_rng);

                attacker.military.infantry = std::max(0.0, attacker.military.infantry - cas.attacker_loss - cas.attacker_percent_loss);
                defender.military.infantry = std::max(0.0, defender.military.infantry - cas.defender_loss - cas.defender_percent_loss);

                attacker.economy.gold = std::max(0.0, attacker.economy.gold + cas.attacker_gold_delta);
                defender.economy.gold = std::max(0.0, defender.economy.gold + cas.defender_gold_delta);
            }

            // 确保军队非负
            attacker.military.infantry = std::max(0.0, attacker.military.infantry);
            defender.military.infantry = std::max(0.0, defender.military.infantry);
        }
		

		// [新增] 精确计算厌战值增量（ExhaustionUpdater）
		war::ExhaustionInputs ein;
		ein.turn = turn;
		ein.war_start_turn = war.war_state(attacker.id, defender.id).start_turn;
		ein.attacker_army_before = initial_atk_army;
		ein.attacker_army_after = attacker.military.army();
		ein.defender_army_before = initial_def_army;
		ein.defender_army_after = defender.military.army();
		ein.attacker_stability = attacker.politics.stability;
		ein.defender_stability = defender.politics.stability;
		ein.attacker_aggression = attacker.personality.aggression;
		ein.defender_aggression = defender.personality.aggression;
		double delta_exhaustion = war::compute_exhaustion_delta(ein, ctx.global_rng);

		// 分别累加到攻守双方的厌战值上 (双方感受相同，但可分别累积，这里先保持一致)
		ctx.warStateMatrix[attacker.id][defender.id].exhaustion += delta_exhaustion;
		ctx.warStateMatrix[defender.id][attacker.id].exhaustion += delta_exhaustion;

		// 截断到 [0, 100] 区间
		ctx.warStateMatrix[attacker.id][defender.id].exhaustion = std::min(100.0, ctx.warStateMatrix[attacker.id][defender.id].exhaustion);
		ctx.warStateMatrix[defender.id][attacker.id].exhaustion = std::min(100.0, ctx.warStateMatrix[defender.id][attacker.id].exhaustion);

		
        // 战争计时器累加
        attacker.war.timer++;
        defender.war.timer++;
    }
}
void ally_join_wars(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (!FeatureToggle::ALLIANCES) return;
    size_t n = kingdoms.size();
    if (n < 2) return;

    WarQueryAdapter war(ctx);

    std::vector<std::pair<int,int>> war_pairs;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            if (war.is_at_war(static_cast<int>(i), static_cast<int>(j))) war_pairs.push_back({static_cast<int>(i), static_cast<int>(j)});
        }
    }

    for (auto& wp : war_pairs) {
        int attacker_id = wp.first;
        int defender_id = wp.second;
        // 防守方盟友
                for (int ally_id : kingdoms[defender_id].diplomacy.allies) {
            if (ally_id == attacker_id || ally_id == defender_id) continue;
            if (!kingdoms[ally_id].alive) continue;
            if (!war.is_at_war(ally_id, attacker_id)) {
                std::uniform_real_distribution<double> prob(0.0, 1.0);
                // 意识形态判定：进攻方与防守方意识形态不同，且盟友与防守方同意识形态
                bool attacker_diff_ideology = (kingdoms[attacker_id].politics.religion_type != kingdoms[defender_id].politics.religion_type);
                bool ally_same_ideology = (kingdoms[ally_id].politics.religion_type == kingdoms[defender_id].politics.religion_type) &&
                                          (kingdoms[ally_id].politics.religion_type == ReligionType::MONOTHEIST ||
                                           kingdoms[ally_id].politics.religion_type == ReligionType::HUMANIST);
                if (attacker_diff_ideology && ally_same_ideology) {
                    double bonus_prob = kingdom_has_wonder(kingdoms[defender_id]) ? 1.0 : Balance::IDEOLOGY_ALLY_WAR_BONUS_PROB;
                    if (prob(ctx.global_rng) < bonus_prob) {
                        ctx.warMatrix[ally_id][attacker_id] = 1;
                        ctx.warMatrix[attacker_id][ally_id] = 1;
                        kingdoms[ally_id].war.timer = 0;
                        kingdoms[attacker_id].war.timer = 0;
                        std::ostringstream oss;
                        oss << kingdoms[ally_id].name << " 因意识形态冲突援救 "
                            << kingdoms[defender_id].name << " 对抗 " << kingdoms[attacker_id].name << " 。";
                        EventRecord event(turn, format_time(turn),
                                          EventType::WAR, ally_id, oss.str(), true);
                        event.involved_kingdom_ids.clear();
                        event.involved_kingdom_ids.push_back(ally_id);
                        event.involved_kingdom_ids.push_back(attacker_id);
                        event.involved_kingdom_ids.push_back(defender_id);
                        ctx.globalEventLog.push_back(event);
                        std::cout << "[" << turn << "] " << oss.str() << std::endl;
                    }
                } else {
                    if (prob(ctx.global_rng) < kBalanceDefinitions.at(BalanceKey::ALLY_JOIN_WAR_PROB)) {
                        ctx.warMatrix[ally_id][attacker_id] = 1;
                        ctx.warMatrix[attacker_id][ally_id] = 1;
                        kingdoms[ally_id].war.timer = 0;
                        kingdoms[attacker_id].war.timer = 0;
                        std::ostringstream oss;
                        oss << kingdoms[ally_id].name << " 作为盟友加入战争，支持 "
                            << kingdoms[defender_id].name << " 对抗 " << kingdoms[attacker_id].name << " 。";
                        EventRecord event(turn, format_time(turn),
                                          EventType::WAR, ally_id, oss.str(), true);
                        event.involved_kingdom_ids.clear();
                        event.involved_kingdom_ids.push_back(ally_id);
                        event.involved_kingdom_ids.push_back(attacker_id);
                        event.involved_kingdom_ids.push_back(defender_id);
                        ctx.globalEventLog.push_back(event);
                        std::cout << "[" << turn << "] " << oss.str() << std::endl;
                    }
                }
            }
        }

        // 攻击方盟友
        for (int ally_id : kingdoms[attacker_id].diplomacy.allies) {
            if (ally_id == attacker_id || ally_id == defender_id) continue;
            if (!kingdoms[ally_id].alive) continue;
            if (!war.is_at_war(ally_id, defender_id)) {
                std::uniform_real_distribution<double> prob(0.0, 1.0);
                if (prob(ctx.global_rng) < kBalanceDefinitions.at(BalanceKey::ALLY_JOIN_WAR_PROB)) {
                    ctx.warMatrix[ally_id][defender_id] = 1;
                    ctx.warMatrix[defender_id][ally_id] = 1;
                    kingdoms[ally_id].war.timer = 0;
                    kingdoms[defender_id].war.timer = 0;
                    std::ostringstream oss;
                    oss << kingdoms[ally_id].name << " 作为盟友加入战争，向 "
                        << kingdoms[defender_id].name << " 宣战！";
                    EventRecord event(turn, format_time(turn),
                                      EventType::WAR, ally_id, oss.str(), true);
                    event.involved_kingdom_ids = {ally_id, attacker_id, defender_id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
            }
        }
    }
}
void check_world_war(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    size_t n = kingdoms.size();
    if (n < WORLD_WAR_MIN_PARTICIPANTS) return;
    WarQueryAdapter war(ctx);
    std::vector<int> participants;
    for (size_t i = 0; i < n; ++i) {
        if (!kingdoms[i].alive) continue;
        for (size_t j = 0; j < n; ++j) {
            if (i != j && war.is_at_war(static_cast<int>(i), static_cast<int>(j))) {
                participants.push_back((int)i);
                break;
            }
        }
    }
    if ((int)participants.size() < WORLD_WAR_MIN_PARTICIPANTS) return;
    constexpr int MIN_WAR_TURNS_FOR_WORLD_WAR = 3;
    for (int pid : participants) {
        for (int other : participants) {
            if (pid == other) continue;
            if (war.is_at_war(pid, other)) {
                int start = war.war_state(pid, other).start_turn;
                if (start == -1 || (turn - start) < MIN_WAR_TURNS_FOR_WORLD_WAR) {
                    return;
                }
            }
        }
    }
    // 不再记录事件，不修改任何标记
}
void apply_surrender_diplomatic_penalty(GameContext& ctx, Kingdom& loser, Kingdom& winner, int turn) {
    auto& diplomacy = ctx.diplomacyMatrix;
    DiplomacyQueryAdapter diplo(ctx);
    int loser_id = loser.id, winner_id = winner.id;
    if (loser_id < 0 || loser_id >= (int)diplomacy.size() || winner_id < 0 || winner_id >= (int)diplomacy.size()) return;
    double penalty = -30.0;
    double new_val = diplo.relation(loser_id, winner_id) + penalty;
    new_val = std::max(kBalanceDefinitions.at(BalanceKey::DIPLOMACY_MIN), std::min(kBalanceDefinitions.at(BalanceKey::DIPLOMACY_MAX), new_val));
    diplomacy[loser_id][winner_id] = new_val;
    diplomacy[winner_id][loser_id] = new_val;
    std::ostringstream oss;
    oss << loser.name << " 向 " << winner.name << " 投降后，双方外交关系严重恶化。";
    EventRecord event(turn, format_time(turn), EventType::INTERNATIONAL, loser_id, oss.str(), true);
    event.involved_kingdom_ids = {loser_id, winner_id};
    ctx.globalEventLog.push_back(event);
}
