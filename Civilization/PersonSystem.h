// ============================================================
// PersonSystem.h - 微观人物实体库
//
// V2 在 V1 的人物注册表上加入家族、繁衍、成年继承与死亡传承：
//   - Person 是权威记录，ruler.person_id / commander.person_id 指向它；
//   - 只有 annual_reproduction 消耗 RNG，且统一走 ctx.global_rng；
//   - 人物记录不进入 kingdom_*.txt，避免改变既有输出格式。
// ============================================================
#ifndef CIVILIZATION_PERSONSYSTEM_H
#define CIVILIZATION_PERSONSYSTEM_H

#include <string>
#include <vector>

#include "Types.h"

struct GameContext;
struct Kingdom;
struct Commander;
enum class Policy : int;

namespace PersonSystem {

struct WarLeader {
    int person_id = -1;
    std::string name;
    bool private_grudge = false;
    double utility = 0.0;
    std::string motive;  // "ambition" / "revenge"
};

// 创建或刷新国王对应的人物记录。返回 PersonID；名称为空时返回 -1。
int sync_ruler_person(GameContext& ctx, Kingdom& k, int turn);

// 创建或刷新指挥官对应的人物记录。返回 PersonID；名称为空时返回 -1。
int sync_commander_person(GameContext& ctx, Kingdom& k, Commander& c, int turn);

// 同步一个王国的国王与全部指挥官，并刷新 notable_people。幂等。
void sync_kingdom_persons(GameContext& ctx, Kingdom& k, int turn);

// 从 GameContext::persons 重建本国人物名册（含已故者，供 legends 使用）。
void refresh_notable_people(GameContext& ctx, Kingdom& k);

// 给人物分配所在城市；新人物同时继承王国信仰。幂等。
void assign_person_locations(GameContext& ctx, Kingdom& k);

// 有界历史列表：超过上限时按先进先出丢弃最旧记录。
void push_local_issue(Settlement& city, const std::string& text);
void push_hidden_secret(Person& person, const std::string& text);
void push_life_event(Person& person, const std::string& text);

// 建国时生成国王、2 名贵族、1 名将领。每个王国只执行一次。
void seed_founding_people(GameContext& ctx, Kingdom& k, int turn);

// 全国存活人物年龄 +1，并把 Person 的权威数据同步回 RulerState 缓存。
void advance_kingdom_age(GameContext& ctx, Kingdom& k, int turn);

// 选择对敌国作战的统帅：notable_people 中 martial 最高的存活者。
WarLeader choose_warlord(GameContext& ctx, Kingdom& k, int enemy_id, int turn);

// 在 notable_people 中寻找最想对 target 开战、且具备军队/高官职影响力的人。
// 没有达到战争效用阈值的人时返回 person_id = -1。
WarLeader find_war_instigator(GameContext& ctx, Kingdom& aggressor,
                              const Kingdom& target, int turn);

// 宣战时为双方写入统帅与私仇标记，返回侵略方统帅。
// preferred_person_id >= 0 时优先让该人物担任统帅（用于主战者主导的宣战）。
WarLeader prepare_war(GameContext& ctx, Kingdom& aggressor, Kingdom& target,
                      int turn, int preferred_person_id = -1);

// 标准宣战文案：在 [将军] 的煽动下，[国王] 下令对 [敌国] 宣战。
std::string war_declaration_text(const Kingdom& aggressor, const Kingdom& target,
                                 const WarLeader& leader,
                                 WarType type = WarType::CONQUEST);

// 从需求偏好推导旧 Commander 字段使用的进攻性/谨慎度（0~1）。
double derive_aggression(const Person& person);
double derive_caution(const Person& person);

// 计算人物的微观压力 P 与惯性 I。P 来自国家处境与需求缺口，I 来自资产、
// 与国王的关系、军功和子嗣。
void compute_pressure_inertia(const Person& person, const Kingdom& k,
                              double& pressure, double& inertia,
                              bool at_war = false);

// 政策摩擦：受损群体在当前政策下获得的额外压力。
double policy_pressure_bonus(const Person& person, Policy policy);

// 选择 P >= theta_meta * I 且 P 最高的叛乱发起者；没有候选返回 -1。
int find_rebel_candidate(GameContext& ctx, Kingdom& k);
int find_rebel_candidate(GameContext& ctx, Kingdom& k,
                         const std::vector<Kingdom>& kingdoms);

// 把人物从 from 转移到 to，并清理原王国指挥官槽位。
bool defect_person(GameContext& ctx, Kingdom& from, Kingdom& to,
                   int person_id, int turn);

// 若本回合有人的叛逃效用最高且超过阈值，执行一次叛逃。
void handle_defection(GameContext& ctx, Kingdom& k,
                      std::vector<Kingdom>& kingdoms, int turn);

// 把人物从母国转入叛军新国，并让其成为新国国王。
bool promote_rebel(GameContext& ctx, Kingdom& mother, Kingdom& rebel, int person_id, int turn);

// 老王死亡/被推翻时调用：标记人物死亡并断开 ruler.person_id。
void retire_ruler_person(GameContext& ctx, Kingdom& k, int turn, const std::string& reason);

// 王国灭亡时调用：国王与所有指挥官一并标记死亡。
void retire_kingdom_persons(GameContext& ctx, Kingdom& k, int turn, const std::string& reason);

// 追加一条个人传记；person_id 无效时静默忽略。
void append_life_event(GameContext& ctx, int person_id, const std::string& text);

// CR-2: 心理创伤与情绪。创伤永久保留，mood 会被事件瞬间击穿，随后每回合
// 按需求满足度、战争、饥荒、税负与国库状态缓慢恢复或继续恶化。
void add_trauma(GameContext& ctx, int person_id, const std::string& tag,
                int mood_loss, int turn, const std::string& cause = "");
void add_trauma_to_city(GameContext& ctx, int settlement_id,
                        const std::string& tag, int mood_loss, int turn,
                        const std::string& cause = "");
void add_trauma_to_kingdom(GameContext& ctx, int kingdom_id,
                           const std::string& tag, int mood_loss, int turn,
                           const std::string& cause = "");
void update_mood(GameContext& ctx, Kingdom& k, int turn);
void update_psychology(GameContext& ctx, Kingdom& k, int turn);
bool is_insane(const Person& person);
inline bool is_mad(const Person& person) { return is_insane(person); }
double person_value(const Person& person, const std::string& key,
                    double fallback = 0.0);

// Z22: 把史诗事件 ID 记入人物记忆，供叙事引用与网络共振使用。
void remember_event(GameContext& ctx, int person_id, int event_id);
void remember_event_for_settlement(GameContext& ctx, int settlement_id, int event_id);
void remember_event_for_kingdom(GameContext& ctx, int kingdom_id, int event_id);

// 从人物记忆中取出最近一件有名字的史诗事件，按 context 选择模板。
std::string memory_narrative(const GameContext& ctx, const Person& person,
                             const std::string& context);

// 统一死亡入口：标记死亡、记录死因，并结算子嗣的忠诚与仇恨继承。
// kingdom 非空时，著名学者死亡会触发 hook_scholar_death。
void mark_person_dead(GameContext& ctx, int person_id, int turn,
                      const std::string& reason, Kingdom* kingdom = nullptr);

// 每年一月调用：成年子女继承父母对敌国的仇恨。
void process_adulthood(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn);

// 每年一月调用：20~45 岁存活人物按 15% 概率繁衍子嗣。
void annual_reproduction(GameContext& ctx, Kingdom& k, int turn);

// 叛军首领成功建国后，原王国处决其留在国内的父母与子嗣。
void purge_rebel_family(GameContext& ctx, Kingdom& mother, int rebel_person_id, int turn);

// OS4: 城市教育建筑提供的学术容量/加成。
double settlement_education_score(const Settlement& settlement);

// OS4: 根据人口与教育建筑定期孵化学者。
void spawn_scholars(GameContext& ctx, Kingdom& k, int turn);

// OS4: 战乱/瘟疫/高税/围城下，P > I 的学者逃往接壤的和平邻国。
void process_scholar_exile(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

// CR-1: 更新城市平民代表的压力 P（饥荒/高税/瘟疫/围城/商路战争中断）。
void update_commoner_pressure(GameContext& ctx, Kingdom& k, int turn);

// CR-1: 在人口 > 500 的城市提拔 1~2 名具名平民代表，并从城市人口中
// 扣除 family_size；每城最多 2 名、全图最多 64 名；force 仅用于确定性测试。
void promote_commoners(GameContext& ctx, Kingdom& k, int turn, bool force = false);
void promote_commoners(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn,
                       bool force = false);

// OS4: 极端宗教国家以异端罪名处死学者。
void process_scholar_persecution(GameContext& ctx, Kingdom& k, int turn);

}  // namespace PersonSystem

#endif  // CIVILIZATION_PERSONSYSTEM_H
