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
#include "AIDecision.h"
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
    // ---- ��� a �Ƿ��� b Ͷ�� ----
    bool a_surrender = false;
    // ����1�����Ӽ������ȶ��ȼ���
    if (a.military.army() < 5.0 && a.politics.stability < 20.0) a_surrender = true;
    // ����2���׶����ݣ��׶��� b ռ�죩
    Position cap_a = a.get_capital_position();
    if (cap_a.x != -1 && world.owner_at(cap_a.x, cap_a.y) == b.id) a_surrender = true;
    // ����3����սֵ���� 90
    if (war.war_state(a.id, b.id).exhaustion > 90.0) a_surrender = true;
    // ��ս���ˣ���Ѫ�ԵĹ������׶�ӵ����ۣ��ܾ�Ͷ��
    if (a.personality.caution < 0.4 || capital_has_wonder(a)) {
        a_surrender = false;
    }

    if (a_surrender) {
        // ---- ִ��Ͷ�� ----
        ctx.warMatrix[a.id][b.id] = 0;
        ctx.warMatrix[b.id][a.id] = 0;
        ctx.warStateMatrix[a.id][b.id] = WarState();
        ctx.warStateMatrix[b.id][a.id] = WarState();

        // ���� 10% ������ʤ���������ѡȡ��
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
        // ���� a ת�� 100 ��Ҹ� b����������ȫ��ת�ƣ�
        double transfer_gold = std::min(100.0, a.economy.gold);
        a.economy.gold -= transfer_gold;
        b.economy.gold += transfer_gold;

        // �ȶ��Ȼָ���Ͷ�����ȶ��Ȼ�����
        a.politics.stability = std::min(MAX_STABILITY, a.politics.stability + 15.0);

        // ��¼�¼�
        std::ostringstream oss;
        oss << a.name << " �� " << b.name << " Ͷ�������� " << tiles_to_lose << " ����������� " << transfer_gold << " ��ҡ�";
        EventRecord event(turn, format_time(turn), EventType::WAR, a.id, oss.str(), true);
        event.involved_kingdom_ids = {a.id, b.id};
        ctx.globalEventLog.push_back(event);
        apply_surrender_diplomatic_penalty(ctx, a, b, turn);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
        return;  // ����ս���ѽ��������ټ�鷴��
    }

    // ---- ��� b �Ƿ��� a Ͷ�����Գ��߼��� ----
    bool b_surrender = false;
    if (b.military.army() < 5.0 && b.politics.stability < 20.0) b_surrender = true;
    Position cap_b = b.get_capital_position();
    if (cap_b.x != -1 && world.owner_at(cap_b.x, cap_b.y) == a.id) b_surrender = true;
    if (war.war_state(b.id, a.id).exhaustion > 90.0) b_surrender = true;
    // ��ս���ˣ���Ѫ�ԵĹ������׶�ӵ����ۣ��ܾ�Ͷ��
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
        oss << b.name << " �� " << a.name << " Ͷ�������� " << tiles_to_lose << " ����������� " << transfer_gold << " ��ҡ�";
        EventRecord event(turn, format_time(turn), EventType::WAR, b.id, oss.str(), true);
        event.involved_kingdom_ids = {a.id, b.id};
        ctx.globalEventLog.push_back(event);
        apply_surrender_diplomatic_penalty(ctx, b, a, turn);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }
}
void process_support_arrivals(GameContext& ctx, Kingdom& k, int turn) {
    for (auto& s : k.territory.settlements) {
        // ����Ƿ���֧Ԯ�ڱ��غϵ���
        if (s.support_arrival_turn == turn && s.support_source_settlement_id >= 0) {
            int src_id = s.support_source_settlement_id;
            Settlement* src_ptr = find_settlement_by_id(k, src_id);
            if (src_ptr != nullptr) {
                Settlement& src = *src_ptr;
                // ת��֧Ԯ������Դפ����һ�룬���������� GARRISON_SOURCE_MIN��
                double transfer = src.garrison * kBalanceDefinitions.at(BalanceKey::SUPPORT_TRANSFER_RATIO);
                // ȷ��Դ���ӵ����ٱ�����Сפ��
                transfer = std::min(transfer, src.garrison - kBalanceDefinitions.at(BalanceKey::GARRISON_SOURCE_MIN));
                if (transfer > 0.1) {
                    src.garrison -= transfer;
                    s.garrison += transfer;
                    // ��¼�¼�����ѡ��
                    std::ostringstream oss;
                    oss << k.name << " �Ķ��ӵ� " << s.name 
                        << " �յ����� " << src.name << " ��֧Ԯ��" 
                        << std::fixed << std::setprecision(0) << transfer << " ��������";
                    EventRecord event(turn, format_time(turn), EventType::WAR, 
                                      k.id, oss.str(), false, s.pos.x, s.pos.y);
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
            }
            // ���֧Ԯ��ǣ�����Դ�Ƿ��Դ��ڣ�
            s.support_arrival_turn = -1;
            s.support_source_settlement_id = -1;
        }
    }
}
static const char* dominant_troop_name(double inf, double cav, double arc) {
    if (inf >= cav && inf >= arc) return "infantry";
    if (cav >= arc) return "cavalry";
    return "archers";
}
static const char* religion_display_name(ReligionType t) {
    switch (t) {
        case ReligionType::POLYTHEIST: return "�����";
        case ReligionType::MONOTHEIST: return "һ���";
        case ReligionType::HUMANIST: return "��������";
        default: return "������";
    }
}

void process_wars(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    size_t n = kingdoms.size();
    if (n < 2) return;

    WorldQueryAdapter world_q(ctx);
    WarQueryAdapter war(ctx);

    // �ռ�����ս����
    std::vector<std::pair<int,int>> war_pairs;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            if (war.is_at_war(static_cast<int>(i), static_cast<int>(j))) {
                war_pairs.push_back({static_cast<int>(i), static_cast<int>(j)});
            }
        }
    }
	
	
    // ��ÿ��ս��˫��
    for (auto& wp : war_pairs) {
        // �����������������ط���ģ��˫��ս��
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
        
        // ===== ����ս��ǰ�������������ڼ�����ʧ������ =====
		double initial_atk_army = attacker.military.army();
		double initial_def_army = defender.military.army();

        // ��ȡ˫���׶�λ�ã����ھ�����㣩
        Position atk_cap = attacker.get_capital_position();
        Position def_cap = defender.get_capital_position();
        if (atk_cap.x == -1 || def_cap.x == -1) continue; // ���׶����޷���ս

        // Get the defender border tiles.
        // Only the defender's border tiles are needed (attack target selection).
        // Whether the kingdoms share a border is decided by
        // SystemCalc::kingdoms_share_border, equivalent to the old
        // attacker_border.empty() check without building the unused vector.
        std::vector<int> defender_border = get_enemy_border_tiles(ctx, attacker, defender);
        // Per the #4 equivalence argument defender_border is non-empty whenever
        // the kingdoms share a border; kept as a defensive precondition.
        if (!SystemCalc::kingdoms_share_border(ctx, attacker, defender) || defender_border.empty()) continue;

        // ���ѡ�����5��Ŀ�����й���
        int max_attacks = std::min(5, static_cast<int>(defender_border.size()));
        std::shuffle(defender_border.begin(), defender_border.end(), ctx.global_rng);

        for (int k = 0; k < max_attacks; ++k) {
            int target_idx = defender_border[k];
            int tx = target_idx % WORLD_WIDTH;
            int ty = target_idx / WORLD_WIDTH;

            // ---------- 1. ���㹥������Ч��������AttackCalc�� ----------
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

            // ---------- 2. ������ط���Ч��������DefenseCalc�� ----------
            // ����Ŀ����Ƿ�����ĳ�����ӵ�
            int settlement_idx = -1;
            double garrison_at_target = 0.0;
            for (size_t si = 0; si < defender.territory.settlements.size(); ++si) {
                const auto& s = defender.territory.settlements[si];
                if (s.pos.x == tx && s.pos.y == ty) {
                    settlement_idx = static_cast<int>(si);
                    // ʹ�øö��ӵ��פ��
                    garrison_at_target = s.garrison;
                    break;
                }
            }
			
			// ---------- [����] פ��֧Ԯ���� ----------
			if (settlement_idx != -1) {
			    Settlement& target_sett = defender.territory.settlements[settlement_idx];
			    // ���ö��ӵ��Ƿ�����֧Ԯ��·��
    			if (target_sett.support_arrival_turn == -1) {
        			// פ��������ֵʱ����֧Ԯ����
        			if (target_sett.garrison < kBalanceDefinitions.at(BalanceKey::GARRISON_SUPPORT_THRESHOLD)) {
        			    // Ѱ������ġ�פ������Ķ��ӵ���Ϊ֧ԮԴ
        			    int best_src_idx = -1;
        			    double best_dist = 1e9;
            			for (size_t si = 0; si < defender.territory.settlements.size(); ++si) {
                			if (si == static_cast<size_t>(settlement_idx)) continue;
                			const Settlement& src = defender.territory.settlements[si];
                			// Դ���ӵ�������㹻��פ��
                			if (src.garrison < kBalanceDefinitions.at(BalanceKey::GARRISON_SOURCE_MIN) + 10.0) continue;
                			// ������루�����پ��룩
                			double dist = std::abs(src.pos.x - target_sett.pos.x) 
                			            + std::abs(src.pos.y - target_sett.pos.y);
                			if (dist < best_dist && dist < kBalanceCounts.at(BalanceCountKey::SUPPORT_MAX_SEARCH_RADIUS)) {
                			    best_dist = dist;
                			    best_src_idx = static_cast<int>(si);
                			}
        			    }
        			    if (best_src_idx != -1) {
        			        // �����о��غ���������1�غϣ�
        			        int travel_turns = std::max(1, static_cast<int>(std::ceil(best_dist / kBalanceDefinitions.at(BalanceKey::SUPPORT_TRAVEL_SPEED))));
        			        target_sett.support_arrival_turn = turn + travel_turns;
        			        target_sett.support_source_settlement_id = defender.territory.settlements[best_src_idx].id;
        			        // ��ѡ����¼�����¼���Ϊ�˼�����־��������ʱ����¼��
            			}
		        }
		    }
		}
		// ---------- ֧Ԯ���Ƚ��� ----------
			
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

            // ---------- 3. ս���ж���CombatResolver�� ----------
            war::CombatResult combat = war::resolve_combat(atk_power, def_power, in.road, ctx.global_rng);
            double effective_atk = combat.effective_attack;
            double effective_def = combat.effective_defense;

            // ս�����
            if (combat.attacker_wins) {
                // �����ɹ�
                double control_change = combat.control_change;
                double new_control = world_q.control_at(tx, ty) - control_change;

                if (new_control <= 0.0) {
                    // ---------- �������� ----------
                    new_control = 0.0;
                    // �����Ƴ�
                    defender.territory.tiles.erase(target_idx);
                    // ����ռ��
                    ctx.ownerMap[ty][tx] = attacker.id;
                    ctx.controlMap[ty][tx] = 0.5;
                    ctx.cultureMap[ty][tx] = attacker.culture.values;
                    attacker.territory.tiles.insert(target_idx);

                    // �����ط��ڸø��Ƿ��в���վ���������Ƴ�
                    destroy_supply_station_if_occupied(ctx, defender, world, tx, ty, turn);

                    // ---------- ���ø��Ƿ��Ƕ��ӵ�λ�ã���������Ƴ����ӵ� ----------
                    std::string captured_settlement;
                    bool captured_capital = false;
                    int captured_pop = 0;
                    if (settlement_idx != -1) {
                        captured_settlement = defender.territory.settlements[settlement_idx].name;
                        captured_capital = defender.territory.settlements[settlement_idx].is_capital;
                        captured_pop = defender.territory.settlements[settlement_idx].population;

                        // ���ݺ����߳�����ۣ���������ռ��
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
                            woss << attacker.name << " ���� " << captured_settlement
                                 << "������� " << building_name(wt) << " ��Ϊ���У�";
                            EventRecord wev(turn, format_time(turn), EventType::WAR, attacker.id, woss.str(), true);
                            wev.involved_kingdom_ids = {attacker.id, defender.id};
                            wev.x = tx;
                            wev.y = ty;
                            ctx.globalEventLog.push_back(wev);
                        }
                                                // ---------- ���񳱣�ʧ���� 30% �˿����� ----------
                        int fallen_pop = defender.territory.settlements[settlement_idx].population;
                        // U2: if the attacker's king harbors deep hatred, order a massacre of the city
                        if (AIDecision::king_memory_hatred(attacker, defender.id) < Balance::MEMORY_REVENGE_HATRED_THRESHOLD) {
                            int killed = fallen_pop * 30 / 100;
                            if (killed > 0) {
                                defender.territory.settlements[settlement_idx].population = std::max(1, fallen_pop - killed);
                                fallen_pop -= killed;
                                std::ostringstream moss;
                                moss << attacker.ruler.name << " 为了发泄多年前的仇恨，下令血洗了 " << captured_settlement << "。";
                                EventRecord mev(turn, format_time(turn), EventType::WAR, attacker.id, moss.str(), true);
                                mev.involved_kingdom_ids = {attacker.id, defender.id};
                                mev.x = tx;
                                mev.y = ty;
                                ctx.globalEventLog.push_back(mev);
                                std::cout << "[" << turn << "] " << moss.str() << std::endl;
                            }
                        }
                        int refugee_loss = fallen_pop * 30 / 100;
                        if (refugee_loss > 0) {
                            int refugees = refugee_loss / 2;
                            Kingdom* refuge_target = nullptr;
                            bool cultural_asylum = false;
                            // ���ȣ�ͬ���ҷǽ�ս���ڹ�
                            for (auto& nk : kingdoms) {
                                if (!nk.alive) continue;
                                if (nk.id == defender.id || nk.id == attacker.id) continue;
                                if (nk.politics.religion_type != defender.politics.religion_type) continue;
                                if (SystemCalc::at_war(ctx, defender, nk)) continue;
                                if (!SystemCalc::kingdoms_share_border(ctx, defender, nk)) continue;
                                refuge_target = &nk;
                                break;
                            }
                            // ��ѡ���Ļ����ƶ� > 0.5 �Ľ����ڹ������ƽ�ս��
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
                                ross << defender.name << " �����������񳱣�";
                                if (cultural_asylum) {
                                    ross << "���񲻹�ս��ӿ�� " << refuge_target->name << "��";
                                } else {
                                    ross << "��������ӿ�� " << refuge_target->name << "��";
                                }
                                EventRecord rev(turn, format_time(turn), EventType::POLITICAL, refuge_target->id, ross.str(), true);
                                rev.involved_kingdom_ids = {defender.id, refuge_target->id};
                                rev.x = tx;
                                rev.y = ty;
                                ctx.globalEventLog.push_back(rev);
                            } else if (refuge_target == nullptr) {
                                // ���ף�30% �˿������ù�������δ���ݵĳ��У���������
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
                                    doss << defender.name << " �����������񳱣��������������������С�";
                                    EventRecord dev(turn, format_time(turn), EventType::POLITICAL, defender.id, doss.str(), true);
                                    dev.involved_kingdom_ids = {defender.id};
                                    dev.x = tx;
                                    dev.y = ty;
                                    ctx.globalEventLog.push_back(dev);
                                }
                            }
                        }

// ---------- ������ϴ�����ռ��ǿ��ת�� ----------
                        if (attacker.politics.religion_type != defender.politics.religion_type) {
                            attacker.politics.stability = std::max(MIN_STABILITY, attacker.politics.stability - 5.0);
                            std::ostringstream poss;
                            poss << attacker.name << " �� " << captured_settlement << " ǿ������ "
                                 << religion_display_name(attacker.politics.religion_type) << "��������Ѫ��ͻ��";
                            EventRecord pev(turn, format_time(turn), EventType::POLITICAL, attacker.id, poss.str(), true);
                            pev.involved_kingdom_ids = {attacker.id, defender.id};
                            pev.x = tx;
                            pev.y = ty;
                            ctx.globalEventLog.push_back(pev);
                        }
                        // �Ƴ��ö��ӵ�
                        defender.territory.settlements.erase(defender.territory.settlements.begin() + settlement_idx);
                        defender.update_cached_effects(ctx);

                        // U1/U2: defender king & commanders remember hatred toward the attacker.
                        // Capital fall or a huge city loss is an undying grudge (-50); a normal city is -20.
                        double conquest_hatred = (captured_capital || captured_pop >= Balance::MEMORY_HATRED_LARGE_CITY_POP)
                            ? Balance::MEMORY_HATRED_CAPITAL : Balance::MEMORY_HATRED_CONQUEST;
                        MemoryEvent hatred_mem(turn, attacker.id,
                            attacker.name + " 掠夺了我们的 " + captured_settlement, conquest_hatred);
                        hatred_mem.target_name = attacker.name;
                        defender.ruler.memories.push_back(hatred_mem);
                        for (auto& dc : defender.military.commanders) {
                            if (dc.active) dc.memories.push_back(hatred_mem);
                        }
                        // U2: a massacre deepens the blood feud into a generational vendetta
                        if (AIDecision::king_memory_hatred(attacker, defender.id) < Balance::MEMORY_REVENGE_HATRED_THRESHOLD) {
                            MemoryEvent feud_mem(turn, attacker.id,
                                attacker.name + " 血洗了 " + captured_settlement + "，血海深仇", -40.0);
                            feud_mem.target_name = attacker.name;
                            defender.ruler.memories.push_back(feud_mem);
                            for (auto& dc : defender.military.commanders) {
                                if (dc.active) dc.memories.push_back(feud_mem);
                            }
                        }
                        
                        // T2: ����ָ�ӹ�ս��±
                        if (!attacker.military.commanders.empty() && 
                            attacker.active_cmd_index >= 0 && 
                            attacker.active_cmd_index < static_cast<int>(attacker.military.commanders.size())) {
                            Commander& cmd = attacker.military.commanders[attacker.active_cmd_index];
                            cmd.battles_won++;
                            
                            // 名字段: 记录指挥官参战
                            if (cmd.birth_turn == 0) {
                                cmd.birth_turn = turn;
                            }
                            
                            // 常胜称号: 3 次战功自动授予
                            if (cmd.battles_won >= 3 && cmd.epithet.empty()) {
                                cmd.epithet = "常胜";
                                EventRecord event(turn, format_time(turn), EventType::WAR, attacker.id,
                                                cmd.name + "因战功卓著，被尊称为常胜将军！", false);
                                ctx.globalEventLog.push_back(event);
                                std::cout << "[" << turn << "] " << cmd.name + "因战功卓著，被尊称为常胜将军！" << std::endl;
                            }
                        }
                    }

                    // U2: 边境地块被攻占（非城池）产生 -2 持续摩擦仇恨
                    if (settlement_idx == -1) {
                        MemoryEvent friction_mem(turn, attacker.id,
                            attacker.name + " 蚕食了我们的边境", Balance::MEMORY_HATRED_BORDER_TILE);
                        friction_mem.target_name = attacker.name;
                        defender.ruler.memories.push_back(friction_mem);
                        for (auto& dc : defender.military.commanders) {
                            if (dc.active) dc.memories.push_back(friction_mem);
                        }
                    }

                    if (!reported_capture) {
                        std::ostringstream oss;
                        std::string commander_prefix = "";
                        
                        // T2: 如果进攻方有指挥官，在战报中加入指挥官信息
                        if (!attacker.military.commanders.empty() && 
                            attacker.active_cmd_index >= 0 && 
                            attacker.active_cmd_index < static_cast<int>(attacker.military.commanders.size())) {
                            const Commander& cmd = attacker.military.commanders[attacker.active_cmd_index];
                            commander_prefix = "[" + cmd.name + "] ";
                        }
                        
                        oss << commander_prefix << attacker.name << " 的 "
                            << dominant_troop_name(attacker.military.infantry, attacker.military.cavalry, attacker.military.archers)
                            << " 军团 击溃了 "
                            << defender.name << " 的 "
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

                    // ---------- ������ʧ������ֵ + ��̬ս��ȣ�CasualtyCalc�� ----------
                    war::CasualtyInputs cin;
                    cin.attacker_wins = true;
                    cin.attack_power = effective_atk;
                    cin.defense_power = effective_def;
                    cin.attacker_army = attacker.military.army();
                    cin.defender_army = defender.military.army();
                    war::CasualtyResult cas = war::compute_casualties(cin, ctx.global_rng);

                    defender.military.infantry = std::max(0.0, defender.military.infantry - cas.defender_loss - cas.defender_percent_loss);
                    attacker.military.infantry = std::max(0.0, attacker.military.infantry - cas.attacker_loss - cas.attacker_percent_loss);

                    // �˿���ģ�������ģ�
                    // ���ط��˿ڿ۳�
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
                    // �������˿ڿ۳�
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

                    // ս�����������ģ����裩
                    defender.economy.gold = std::max(0.0, defender.economy.gold + cas.defender_gold_delta);
                    attacker.economy.gold = std::max(0.0, attacker.economy.gold + cas.attacker_gold_delta);

                } else {
                    // δռ�죬�����ƶ��½�
                    ctx.controlMap[ty][tx] = new_control;
                    defender.economy.gold = std::max(0.0, defender.economy.gold - 10.0);
                    attacker.economy.gold = std::max(0.0, attacker.economy.gold - 10.0);
                }
            } else {
                // ����ʧ�ܣ�CasualtyCalc��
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

            // ȷ�����ӷǸ�
            attacker.military.infantry = std::max(0.0, attacker.military.infantry);
            defender.military.infantry = std::max(0.0, defender.military.infantry);
        }
		

		// [����] ��ȷ������սֵ������ExhaustionUpdater��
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

		// �ֱ��ۼӵ�����˫������սֵ�� (˫��������ͬ�����ɷֱ��ۻ��������ȱ���һ��)
		ctx.warStateMatrix[attacker.id][defender.id].exhaustion += delta_exhaustion;
		ctx.warStateMatrix[defender.id][attacker.id].exhaustion += delta_exhaustion;

		// �ضϵ� [0, 100] ����
		ctx.warStateMatrix[attacker.id][defender.id].exhaustion = std::min(100.0, ctx.warStateMatrix[attacker.id][defender.id].exhaustion);
		ctx.warStateMatrix[defender.id][attacker.id].exhaustion = std::min(100.0, ctx.warStateMatrix[defender.id][attacker.id].exhaustion);

		
        // ս����ʱ���ۼ�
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
        // ���ط�����
                for (int ally_id : kingdoms[defender_id].diplomacy.allies) {
            if (ally_id == attacker_id || ally_id == defender_id) continue;
            if (!kingdoms[ally_id].alive) continue;
            if (!war.is_at_war(ally_id, attacker_id)) {
                std::uniform_real_distribution<double> prob(0.0, 1.0);
                // ��ʶ��̬�ж�������������ط���ʶ��̬��ͬ������������ط�ͬ��ʶ��̬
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
                        oss << kingdoms[ally_id].name << " ����ʶ��̬��ͻԮ�� "
                            << kingdoms[defender_id].name << " �Կ� " << kingdoms[attacker_id].name << " ��";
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
                        oss << kingdoms[ally_id].name << " ��Ϊ���Ѽ���ս����֧�� "
                            << kingdoms[defender_id].name << " �Կ� " << kingdoms[attacker_id].name << " ��";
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

        // ����������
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
                    oss << kingdoms[ally_id].name << " ��Ϊ���Ѽ���ս������ "
                        << kingdoms[defender_id].name << " ��ս��";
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
    // ���ټ�¼�¼������޸��κα��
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
    oss << loser.name << " �� " << winner.name << " Ͷ����˫���⽻��ϵ���ض񻯡�";
    EventRecord event(turn, format_time(turn), EventType::INTERNATIONAL, loser_id, oss.str(), true);
    event.involved_kingdom_ids = {loser_id, winner_id};
    ctx.globalEventLog.push_back(event);
}
