// ============================================================
// PersonSystem.h - 微观人物实体库
//
// V1 只建立人物记录与王国现有 ruler/commander 的稳定关联：
//   - Person 是权威记录，ruler.person_id / commander.person_id 指向它；
//   - 所有函数不消耗 RNG，保证 500 回合基线可复现；
//   - 人物记录暂不进入 kingdom_*.txt，避免改变现有 golden。
// ============================================================
#ifndef CIVILIZATION_PERSONSYSTEM_H
#define CIVILIZATION_PERSONSYSTEM_H

#include <string>

#include "Types.h"

struct GameContext;
struct Kingdom;
struct Commander;

namespace PersonSystem {

// 创建或刷新国王对应的人物记录。返回 PersonID；名称为空时返回 -1。
int sync_ruler_person(GameContext& ctx, Kingdom& k, int turn);

// 创建或刷新指挥官对应的人物记录。返回 PersonID；名称为空时返回 -1。
int sync_commander_person(GameContext& ctx, Kingdom& k, Commander& c, int turn);

// 同步一个王国的国王与全部指挥官。幂等，不产生重复记录。
void sync_kingdom_persons(GameContext& ctx, Kingdom& k, int turn);

// 老王死亡/被推翻时调用：标记人物死亡并断开 ruler.person_id。
void retire_ruler_person(GameContext& ctx, Kingdom& k, int turn, const std::string& reason);

// 王国灭亡时调用：国王与所有指挥官一并标记死亡。
void retire_kingdom_persons(GameContext& ctx, Kingdom& k, int turn, const std::string& reason);

// 追加一条个人传记；person_id 无效时静默忽略。
void append_life_event(GameContext& ctx, int person_id, const std::string& text);

}  // namespace PersonSystem

#endif  // CIVILIZATION_PERSONSYSTEM_H
