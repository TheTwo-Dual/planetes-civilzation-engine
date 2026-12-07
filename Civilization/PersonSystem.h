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

struct WarLeader {
    int person_id = -1;
    std::string name;
    bool private_grudge = false;
};

// 创建或刷新国王对应的人物记录。返回 PersonID；名称为空时返回 -1。
int sync_ruler_person(GameContext& ctx, Kingdom& k, int turn);

// 创建或刷新指挥官对应的人物记录。返回 PersonID；名称为空时返回 -1。
int sync_commander_person(GameContext& ctx, Kingdom& k, Commander& c, int turn);

// 同步一个王国的国王与全部指挥官，并刷新 notable_people。幂等。
void sync_kingdom_persons(GameContext& ctx, Kingdom& k, int turn);

// 从 GameContext::persons 重建本国人物名册（含已故者，供 legends 使用）。
void refresh_notable_people(GameContext& ctx, Kingdom& k);

// 建国时生成国王、2 名贵族、1 名将领。每个王国只执行一次。
void seed_founding_people(GameContext& ctx, Kingdom& k, int turn);

// 国王年龄 +1，并把 Person 的权威数据同步回 RulerState 缓存。
void advance_kingdom_age(GameContext& ctx, Kingdom& k, int turn);

// 选择对敌国作战的统帅：notable_people 中 martial 最高的存活者。
WarLeader choose_warlord(GameContext& ctx, Kingdom& k, int enemy_id, int turn);

// 宣战时为双方写入统帅与私仇标记，返回侵略方统帅。
WarLeader prepare_war(GameContext& ctx, Kingdom& aggressor, Kingdom& target, int turn);

// 标准宣战文案：在 [将军] 的煽动下，[国王] 下令对 [敌国] 宣战。
std::string war_declaration_text(const Kingdom& aggressor, const Kingdom& target,
                                 const WarLeader& leader);

// 寻找 ambition > 80 且 loyalty < 20 的叛变发起者；没有则返回 -1。
int find_rebel_candidate(GameContext& ctx, Kingdom& k);

// 把人物从母国转入叛军新国，并让其成为新国国王。
bool promote_rebel(GameContext& ctx, Kingdom& mother, Kingdom& rebel, int person_id, int turn);

// 老王死亡/被推翻时调用：标记人物死亡并断开 ruler.person_id。
void retire_ruler_person(GameContext& ctx, Kingdom& k, int turn, const std::string& reason);

// 王国灭亡时调用：国王与所有指挥官一并标记死亡。
void retire_kingdom_persons(GameContext& ctx, Kingdom& k, int turn, const std::string& reason);

// 追加一条个人传记；person_id 无效时静默忽略。
void append_life_event(GameContext& ctx, int person_id, const std::string& text);

}  // namespace PersonSystem

#endif  // CIVILIZATION_PERSONSYSTEM_H
