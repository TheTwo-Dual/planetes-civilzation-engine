# 阵营系统设计（FR-6A0，汉萨式）

状态：**冻结（2026-12-06，G0 已通过）**
适用版本：`3.4.0.0+`
范围：只定义阵营的语义、形成/解散、共同行动、与现有外交系统的关系和后续实现契约；本文件不修改任何 C++ 代码，不改变 golden。
前置：FR-5A3 已通过；宗教实例、文化四维、Treaty、allianceMatrix、diplomacyMatrix 均已存在。
编码：UTF-8。

---

## 0. 一页结论

阵营系统把“50 个彼此独立的政权”组织成 **3–5 个松散阵营 + 若干边缘小国**，但不制造超级国家。

| 问题 | 结论 |
|---|---|
| 阵营类型 | 汉萨式：利益驱动、成员保留主权、不强制参战 |
| 目标数量 | `3–5` 个活跃阵营；这是目标带，不是强制每回合都满足 |
| 形成信号 | 意识形态 + 共同敌人 + 共同利益 + 霸主威胁 + 既有同盟；五类信号加权 |
| 霸主 | 称“盟主 / hegemon”，是议事召集人和对外代言人，不是宗主，不收税、不指挥军队 |
| 成员进出 | 软加入、软退出；有滞回、冷却和叛逃代价；附庸以 client 身份跟随宗主 |
| 共同行动 | 经济协作、护航、共同防御磋商、集体制裁、调停、救济、承认；**不自动宣战** |
| 崩溃条件 | 盟主衰退、凝聚力过低、成员连续叛逃、阵营小于 3 个核心成员、盟主灭亡且无继承人 |
| 与 Treaty / allianceMatrix | **并存，不替换**；Treaty 仍是硬契约，allianceMatrix 仍是其投影；阵营只读它们，不直接改写 |
| 与 diplomacyMatrix | 阵营只提供有界好感修正；不整体替换双边关系 |
| 宗教 / 文化 | 阶段 A 只读身份向量；阶段 B 才允许有界漂移；阵营不创建宗教、不改国教、不触发改宗 |
| RPG 呈现 | `world_history.txt` 增加“阵营格局”；`legends.txt` 增加阵营纪事；可选 `faction_trace.csv` |
| 开关 | `CIV_FACTIONS=1` 才启用；默认关闭时 golden 逐字节不变 |

### 0.1 冻结与校准政策

本次冻结的是：

- **语义**：阵营、盟主、成员、共同行动、解散的定义和边界。
- **关系**：阵营与 Treaty、allianceMatrix、diplomacyMatrix、vassal、religion、culture 的边界。
- **阶段 A / 阶段 B 的边界**：阶段 A 不做强制战争、不做宗教/文化改写。

所有数值、阈值、概率都标为 **“初值，待校准”**。A2 统计脚本跑完后允许调整，但必须：

- 调整记录在 FR-6A 校准报告中；
- 说明调整理由、影响范围和回滚方式；
- 按 `docs/faction-implementation-plan.md` 的阶段验收节奏重跑（A2–A6 每阶段 8 次，A6 后完整 12 次）；
- 不得在代码里静默改常量；
- 不得为了凑“3–5 个阵营”而强制国家加入。

### 0.2 冻结决策（G0 通过）

以下 8 项按推荐方案冻结，不再作为开放问题：

1. **3–5 = 目标带**：允许 2 个，绝不超过 5 个；世界规模不足时允许更少。
2. **阶段 A 允许低概率共同防御参战**：最大概率 `0.85`，不自动参战；成员拒绝不会被宣战。
3. **附庸 = `CLIENT`**：计入阵营规模，无独立投票权，跟随宗主进出。
4. **边缘小国 `OBSERVER` = 阶段 B**：阶段 A 不启用观察员身份。
5. **A1 即持久化阵营**：快照 schema `40 → 41`；旧 schema 40 读取为空阵营。
6. **阵营名称先生成**：阶段 A 由 `FactionNameGenerator` 生成；`data/faction_names.txt` 后续再加。
7. **阶段 A 完全不碰宗教/文化**：只读身份向量；不改国教、不改宗、不改文化。
8. **阵营合并/分裂 = 阶段 B**：阶段 A 只有成立/成员变化/解散/继承。

细节修正：

- `FactionStatus` **不设 `FORMING`**。阵营成立当回合即为 `ACTIVE`；`DISSOLVING` / `DISSOLVED` 只用于解散流程。
- §1.2 不变量 5 与 §4.4 的“成员与任一核心成员开战 → 立即暂停”保持不变。

---

## 1. 语义与边界

### 1.1 定义

**阵营（Faction）** 是一组政权为了共同利益而形成的松散协调网络。它有三个特征：

1. **成员保留主权**：每个成员仍独立决定战争、和平、税收、宗教和文化。
2. **利益优先**：阵营的粘合剂是贸易、共同威胁、意识形态相近和霸主压力，不是血缘或宗教共同体。
3. **行动非强制**：阵营可以提议共同行动；成员可以拒绝，拒绝有声誉/忠诚代价，但不会自动被宣战。

阵营不是：

- 不是超级国家；
- 不是军事同盟的升级版；
- 不是宗教 bloc；
- 不是附庸体系；
- 不是新的“世界政府”。

### 1.2 与现有概念的区别

| 概念 | 约束力 | 事实来源 | 是否自动参战 | 是否可单独退出 | 阵营中的位置 |
|---|---|---|---|---|---|
| `Treaty` | 硬契约，可到期、可撕毁、有信任 | `GameContext::active_treaties` | 不自动；同盟按概率参战 | 撕毁有代价 | 阵营不创建/不删除 Treaty；共同行动可走正常签约流程 |
| `allianceMatrix` | 双边同盟投影 | `TreatyType::ALLIANCE` 的投影 | 不自动；`ally_join_wars` 按概率 | 随 Treaty 解除 | 阵营只读；绝不直接写 |
| `diplomacyMatrix` | 双边好感 | 每回合外交更新 | 不适用 | 不适用 | 阵营加有界修正，不替换 |
| `warMatrix` | 战争状态 | `WarSystem` | 不适用 | 不适用 | 阵营不直接写；防御磋商只调用正常参战 API |
| 附庸 `is_vassal` | 硬等级关系 | `overlord_kingdom_id` | 不自动 | 独立有代价 | 附庸是宗主的 client，不独立入阵营 |
| 阵营 `Faction` | 软协调 | `GameContext::factions` | **不自动** | 可退出，有冷却/声誉代价 | 新的上层协调层 |

一句话：**Treaty 是法律层，allianceMatrix 是双边安全层，diplomacyMatrix 是态度层，阵营是政治—经济协调层。四者并存。**

### 1.3 非目标

阶段 A 明确不做：

- 不自动把成员拖入战争；
- 不把阵营成员自动变成同盟；
- 不替换 `allianceMatrix` 或 `Treaty`；
- 不创建新宗教、不改国教、不触发改宗、不改变异端判定；
- 不强制文化同化；
- 不创建阵营常备军、共同国库或统一税制；
- 不把边缘小国强行纳入阵营。

---

## 2. 数据模型

以下为建议结构；阶段 A 只实现运行时状态和只读 trace，具体序列化在实现计划中单列。

### 2.1 `Faction`

> `FactionMember` 的结构定义见 2.2；C++ 实现时应先定义 `FactionMember`，再定义 `Faction`。

```cpp
enum class FactionCharter {
    TRADE,       // 商盟：贸易、护航、关税协作
    DEFENSE,     // 防御盟约：共同威胁、磋商、有限参战
    BALANCE,     // 制衡联盟：针对过强霸主
    CULTURE,     // 文化/意识形态共同体
    MIXED        // 混合型；汉萨式默认
};

enum class FactionStatus {
    ACTIVE,      // 成立当回合即进入 ACTIVE
    DISSOLVING,
    DISSOLVED
};

struct Faction {
    int id = -1;
    std::string name;
    FactionCharter charter = FactionCharter::MIXED;
    FactionStatus status = FactionStatus::ACTIVE;
    int founded_turn = -1;
    int dissolved_turn = -1;
    int leader_kingdom_id = -1;
    std::vector<FactionMember> members;
    std::array<double, CULTURE_DIM> culture_centroid{};
    std::map<int, double> religion_profile;  // religion_id -> power-weighted share
    double cohesion = 0.0;
    double legitimacy = 0.5;
    int last_eval_turn = -1;
    int last_action_turn = -999;
    int active_action_id = -1;
    std::string dissolution_reason;
};
```

`Faction` 是成员关系的**唯一事实来源**。不在 `Kingdom` 上复制 `faction_id`，避免两处状态不一致；需要时用 `FactionSystem::faction_of(kingdom_id)` 查询。

### 2.2 `FactionMember`

```cpp
enum class FactionRole {
    LEADER,      // 盟主
    CORE,        // 核心成员，有投票权
    CLIENT,      // 附庸/客户，跟随宗主，无独立投票
    OBSERVER     // 观察员；阶段 B 才启用
};

struct FactionMember {
    int kingdom_id = -1;
    FactionRole role = FactionRole::CORE;
    int joined_turn = -1;
    double loyalty = 0.5;        // 0..1
    double contribution = 0.0;   // 累计贡献/受益估计
    int last_vote_turn = -999;
    int exit_cooldown_until = -1;
};
```

### 2.3 `FactionCommonAction`

```cpp
enum class FactionActionType {
    TRADE_PACT,
    CONVOY,
    COMMON_DEFENSE,
    SANCTION,
    MEDIATION,
    RELIEF,
    RECOGNITION
};

enum class FactionActionStatus {
    PROPOSED,
    ACTIVE,
    SUCCEEDED,
    DECLINED,
    FAILED,
    EXPIRED
};

struct FactionCommonAction {
    int id = -1;
    int faction_id = -1;
    FactionActionType type = FactionActionType::TRADE_PACT;
    FactionActionStatus status = FactionActionStatus::PROPOSED;
    int proposer_kingdom_id = -1;
    int target_kingdom_id = -1;   // 制裁/调停目标；-1 表示阵营内部
    int start_turn = -1;
    int expire_turn = -1;
    double support = 0.0;         // 0..1
    double cost = 0.0;
    std::string outcome;
};
```

### 2.4 `GameContext` 扩展

```cpp
std::vector<Faction> factions;
int next_faction_id = 1;
std::vector<FactionCommonAction> faction_actions;
int next_faction_action_id = 1;
```

### 2.5 不变量

- 一个存活政权最多属于一个活跃阵营。
- 一个阵营最多一个 `LEADER`。
- `LEADER` 必须是 `ACTIVE` 且存活的政权；盟主死亡或灭亡时，立即进入继承/解散流程。
- `CLIENT` 的宗主必须属于同一阵营；宗主退出时 client 跟随。
- 阵营核心成员少于 3 时，不能保持 `ACTIVE`；进入 `DISSOLVING`。
- 阵营成员不能同时与盟主处于战争状态；若发生，成员立即 `SUSPENDED` 并进入退出流程。
- 所有阵营事件使用独立 `FactionRng`；不得消耗 `ctx.global_rng`。

---

## 3. 阵营如何形成

### 3.1 输入信号

形成规则是混合型：**意识形态 + 共同敌人 + 共同利益 + 霸主威胁 + 既有同盟**。

| 信号 | 含义 | 数据源 | 初值权重 |
|---|---|---|---:|
| 意识形态 | 文化、宗教、政体相近 | `Kingdom.culture.values`、`official_religion_id`、`politics.gov_type` | 0.30 |
| 共同利益 | 贸易联系、商品互补、共同市场 | `ctx.trade_routes`、`TradeState.routes`、`goods_are_complementary()` | 0.25 |
| 共同敌人 | 有共同交战国或共同威胁 | `WarQueryAdapter`、`ctx.warMatrix` | 0.20 |
| 霸主威胁 | 外部最强权力过大，或邻国被吞并 | 权力分数、`warMatrix`、边境距离 | 0.15 |
| 既有同盟 | 已有 ALLIANCE 或共同盟友 | `active_treaties`、`allianceMatrix` | 0.10 |
| 敌对惩罚 | 战争、背叛、屠城恶名、宗教排他 | `warMatrix`、`globalEventLog`、`massacre_notoriety_until`、doctrine | 负项 |

> 权重是初值，待校准。宗教只占意识形态内部权重，不允许阵营变成纯宗教 bloc。

### 3.2 权力分数

阵营的盟主、锚点和“霸主威胁”都需要一个统一的权力分数。初值：

```text
power = 0.35 * economy_norm
      + 0.30 * military_norm
      + 0.15 * tech_norm
      + 0.10 * prestige_norm
      + 0.10 * centrality_norm
```

- `economy_norm`：国库 + 贸易路线收益的归一化值。
- `military_norm`：`army()`、士气、军事科技的归一化值。
- `tech_norm`：`effective_tech()` 的归一化值。
- `prestige_norm`：合法性、奇迹、文化作品、人口规模的归一化值。
- `centrality_norm`：边境邻国数、同盟数、贸易路线数、阵营外部联系的归一化值。

所有归一化都在当前存活政权内做 `value / max_value`，避免绝对数值随回合膨胀。

### 3.3 双边亲和度

对每一对存活、非附庸政权 `(a, b)`：

```text
ideology = 0.45 * culture_similarity
         + 0.35 * religion_affinity
         + 0.20 * government_affinity

culture_similarity = clamp(1 - L1(a.culture, b.culture) / CULTURE_DIM, 0, 1)

religion_affinity =
    1.00  若 official_religion_id 相同
    0.70  若 family 相同但 id 不同
    0.20 + 0.30 * (1 - doctrine_gap / max_gap)  若 family 不同
    0.50  若 A3 关闭，只有 family 信息

government_affinity =
    1.00  同政体
    0.55  相邻政体
    0.10  两端政体
```

```text
common_interest = 0.50 * trade_link
                + 0.30 * complementarity
                + 0.20 * shared_market

common_enemy = jaccard(enemy_set(a), enemy_set(b))
hegemon_threat = clamp((external_max_power / max(power(a), power(b)) - 1) / 2, 0, 1)
alliance_seed = 1.00 若 active ALLIANCE
                0.50 若共同盟友 >= 1
                0.00 否则

pair_affinity = 0.30 * ideology
              + 0.25 * common_interest
              + 0.20 * common_enemy
              + 0.15 * hegemon_threat
              + 0.10 * alliance_seed
              - war_penalty
              - betrayal_penalty
              - massacre_penalty
              - religious_exclusivity_penalty

pair_affinity = clamp(pair_affinity, 0, 1)
```

补充定义：

```text
trade_link        = min(1, active_routes_between / 2)
complementarity   = 1.0 若两国主要商品互补，否则 0.3
shared_market     = min(1, shared_trade_partners / 2)
enemy_set(k)      = { x | k 与 x 正在交战 }
jaccard(A, B)     = |A ∩ B| / max(1, |A ∪ B|)
doctrine_gap      = 官方宗教实例的加权 L1 距离
max_gap           = 6.0
power_share       = power / Σ 存活政权 power
```

初值：

| 项目 | 初值 | 说明 |
|---|---:|---|
| `FACTION_EDGE_MIN` | `0.55` | 图中连边阈值，待校准 |
| `FACTION_JOIN_MIN` | `0.60` | 加入阵营阈值，待校准 |
| `FACTION_EXIT_MAX` | `0.45` | 退出阈值，形成滞回 |
| `FACTION_HYSTERESIS_EVALS` | `2` | 连续两次评估才生效 |
| `war_penalty` | `0.80` | 正在交战 |
| `betrayal_penalty` | `0.30` | 近 40 回合有撕约/背叛 |
| `massacre_penalty` | `0.20` | 屠城恶名未过期 |
| `religious_exclusivity_penalty` | `0.15 * avg(exclusivity)` | 只对不同 family |

### 3.4 锚点与聚类算法

阵营不是对全图做一次 K-means；它需要“谁有能力当盟主”和“谁愿意跟”同时成立。阶段 A 采用确定性的锚点—归附算法：

1. 每 `FACTION_EVAL_INTERVAL = 10` 回合评估一次。
2. 计算存活政权的 `power` 和所有政权对的 `pair_affinity`。
3. 标记“边缘小国”：`power_share < 0.03` 或人口 `< 500`。边缘小国默认不担任锚点；可以成为 client，但不计入 3–5 个阵营的核心成员。
4. 候选锚点：权力前 8 名；如果最大阵营权力占比 `> 0.45`，额外加入一个“制衡锚点”——未入阵营政权中权力最高、且与最大阵营亲和度最低者。
5. 贪心选择锚点：按 `anchor_score = power + 0.10 * centrality` 排序；若候选与已选锚点的 `pair_affinity >= 0.70`，说明两者会合并，跳过该候选，避免两个几乎相同的阵营。
6. 归附：每个非锚点选择亲和度最高的锚点；核心成员要求 `pair_affinity >= FACTION_JOIN_MIN`，client 可放宽到 `FACTION_EDGE_MIN`，且必须通过硬性阻断。按亲和度从高到低填充，核心成员上限 `10`，client 上限 `2`。
7. 阵营成立条件：核心成员 `>= FACTION_MIN_MEMBERS = 3`，且初始 `cohesion >= FACTION_COHESION_MIN = 0.50`。
8. 数量控制：活跃阵营最多 `5` 个；若超过 5，保留 `power_sum * cohesion` 最高的 5 个，其余成员回到未结盟状态。若活跃阵营少于 3 且存活政权 `>= 12`，按候选锚点顺序继续尝试新阵营。
9. 边缘小国不强制加入；未达到亲和度或未通过硬性阻断的政权保持独立，形成“边缘小国”。

> 3–5 是目标带，不是硬性保证。若世界只剩 8 个政权，允许只有 2 个阵营；若所有候选都互相敌对，允许 0 个阵营。**不允许为了凑数强制加入。**

### 3.5 硬性阻断

以下情况不能加入同一阵营：

- 双方正在交战；
- 申请者与任一核心成员处于战争状态；
- 申请者是另一个活跃阵营的成员；
- 申请者是附庸，且其宗主不在该阵营（附庸只能作为宗主的 client 跟随）；
- 盟主已死亡或阵营已进入 `DISSOLVING`；
- 加入会使阵营核心成员超过上限；
- 申请者与盟主的核心宗教排他度都高且 family 不同，并且 `pair_affinity < FACTION_JOIN_MIN`（宗教敌意只作为减分，不做绝对阻断，避免宗教决定一切）。

### 3.6 阵营命名

名称由 `FactionNameGenerator` 生成，使用独立 `FactionRng`，不消耗 `global_rng`。命名输入：

- 盟主首都/区域名；
- 主导 charter（商盟/同盟/制衡/文化）；
- 成员文化/宗教的主导标签；
- 阵营成立回合。

示例格式：

```text
北海商盟
盐路同盟
大河防御盟约
自由港联合
边境制衡同盟
```

如果 `data/faction_names.txt` 存在，则按 charter + 文化标签匹配；匹配不到时使用生成名。阶段 A 可以先不引入数据文件，直接生成。

### 3.7 形成事件

成立时写一条 `EventType::INTERNATIONAL` 事件，`event.name = "阵营成立"`：

```text
【阵营成立】<name> 在第 <turn> 回合成立；盟主 <leader>；
核心成员 <members>；共同纲领：<charter>。
```

事件 `involved_kingdom_ids` 包含盟主和所有初始成员。阶段 A 不新增 `EventType::FACTION`，避免改动事件枚举；阶段 B 如需要再单独评估。

---

## 4. 霸主与成员

### 4.1 盟主如何确定

盟主（hegemon / 盟主）是阵营的召集人和对外代言人，不是宗主。

初值：

```text
leader_score = 0.35 * economy_norm
             + 0.30 * military_norm
             + 0.15 * tech_norm
             + 0.10 * prestige_norm
             + 0.10 * centrality_norm
```

成立时选 `leader_score` 最高的核心成员。盟主获得：

- 提案权：每冷却期可提出一个共同行动；
- 对外代言：制裁、调停、承认等行动由盟主发起；
- 合法性：`legitimacy` 初始 `0.5`，成功共同行动增加，失败/成员叛逃降低。

盟主**不能**：

- 收税；
- 直接指挥成员军队；
- 强制成员参战；
- 改变成员宗教或文化；
- 把成员变成附庸。

### 4.2 盟主更替

初值：

| 条件 | 初值 | 结果 |
|---|---:|---|
| 挑战者 `leader_score` 超过现任 | `1.25x` | 连续 `2` 次评估后触发挑战 |
| 现任权力占阵营比例 | `< 0.20` | 触发不信任评估 |
| 现任失去首都 | 立即 | 触发不信任评估 |
| 现任灭亡 | 立即 | 进入继承/解散 |
| 现任成为附庸 | 立即 | 失去盟主资格 |

更替流程：

1. 计算所有核心成员的 `leader_score`。
2. 若挑战者满足阈值，发起“阵营议事”；不自动开战。
3. 成员按 `vote_weight` 投票；现任可参选。
4. 新盟主产生后，旧盟主降为 `CORE`；`legitimacy` 重置为 `0.5`。
5. 若没有候选人或阵营核心成员 `< 3`，进入 `DISSOLVING`。

`vote_weight` 初值：

```text
vote_weight = clamp(0.05 + 0.20 * power_share_within_faction, 0.05, 0.25)
盟主票权 = 1.2 * 自身 vote_weight
```

这样大国票权更高，但不会被单一霸主完全控制。

### 4.3 成员加入

成员加入由盟主邀请或成员申请触发，每 `FACTION_EVAL_INTERVAL` 处理一次。

```text
join_score = 0.50 * pair_affinity(applicant, leader)
           + 0.30 * average_pair_affinity(applicant, core_members)
           + 0.20 * expected_benefit(applicant, faction)
```

初值：

- `FACTION_JOIN_MIN = 0.60`；
- `expected_benefit`：贸易收益、共同敌人、安全承诺、霸主威胁的归一化综合；
- 加入后 `loyalty = 0.5 + 0.2 * (join_score - FACTION_JOIN_MIN)`，clamp 到 `[0.2, 0.9]`；
- 加入事件：`【阵营加入】`；
- 加入不创建 Treaty，不改 `allianceMatrix`，不改 `diplomacyMatrix`（只可能在下一回合由正常外交更新产生小幅变化）。

### 4.4 成员退出与驱逐

退出是软退出，不自动宣战。

```text
exit_score = 0.55 * average_pair_affinity(member, faction)
           + 0.25 * loyalty
           + 0.20 * net_benefit(member, faction)
```

初值：

| 条件 | 初值 | 结果 |
|---|---:|---|
| `exit_score` 低于 | `0.45` | 连续 2 次评估后退出 |
| 成员与任一核心成员开战 | 立即 | 暂停成员资格并进入退出 |
| 成员拒绝共同防御 | 记录 | `loyalty -0.10`，不立即驱逐 |
| 成员连续 2 次拒绝共同行动 | 初值 | 触发驱逐投票 |
| 盟主判定成员“通敌” | 初值 | 需要核心成员多数支持，不能单独驱逐 |

退出代价：

- `exit_cooldown_until = turn + 20`；
- 退出事件 `【阵营退出】`；
- 若在共同行动期间退出，标记为 `【阵营叛逃】`，`loyalty` 相关成员小幅下降，阵营 `legitimacy -0.10`；
- 不自动宣战；是否战争由现有外交/战争系统决定。

### 4.5 附庸、client 与边缘小国

- 附庸不独立加入阵营；它作为宗主的 `CLIENT` 跟随。
- 宗主加入阵营时，附庸自动成为 `CLIENT`；宗主退出时，附庸跟随退出。
- `CLIENT` 没有独立投票权，但计入阵营人口/贸易规模。
- 宗主与阵营成员开战时，附庸不自动参战；按现有附庸规则处理。
- 边缘小国默认不加入；若亲和度和利益足够，可成为 `CORE` 或 `CLIENT`。
- 阶段 A 不启用 `OBSERVER`；阶段 B 再评估观察员/贸易伙伴。

### 4.6 一个成员只能属于一个阵营

- 加入新阵营前必须先退出旧阵营；
- 退出冷却期内不能加入新阵营；
- 阵营解散后，成员进入 `FACTION_REFORM_COOLDOWN = 20`，期间不能被新阵营招募，但可以保持独立；
- 盟主变更不触发成员退出。

---

## 5. 共同行动

### 5.1 原则

汉萨式共同行动是**协调**，不是**命令**：

- 盟主提案；
- 核心成员按票权支持/反对/弃权；
- 达到支持阈值才执行；
- 成员可以拒绝，拒绝有声誉/忠诚代价；
- 共同行动不直接写 `warMatrix`，不直接写 `allianceMatrix`；
- 需要签约时走正常 `sign_treaty()`；
- 需要参战时走正常 `join_war_with_person()` 或等价 API；
- 所有随机判定使用 `FactionRng`。

### 5.2 行动类型

| 类型 | 目标 | 触发 | 支持阈值 | 初值效果 | 硬约束 |
|---|---|---|---:|---|---|
| `TRADE_PACT` | 经济协作 | 盟主提案；成员有贸易路线 | `0.50` | 成员间路线利润 `+5%`，持续 20 回合 | 不创建 Treaty；不改 allianceMatrix |
| `CONVOY` | 护航 | 成员路线被劫掠或战争威胁高 | `0.50` | 成员路线被劫掠概率 `-50%`，持续 20 回合 | 需要国库成本 |
| `COMMON_DEFENSE` | 共同防御磋商 | 成员被外部攻击 | `0.50` | 每个成员按概率参战；不自动 | 不直接写 warMatrix；只调用正常参战 API |
| `SANCTION` | 集体制裁 | 外部政权侵略成员/撕约/屠城 | `0.50` | 目标外交 `-15`、贸易 `-10%`，持续 20 回合 | 不自动宣战；不阻断和平 |
| `MEDIATION` | 调停 | 成员间或成员与外部交战 | `0.50` | 双方外交 `+10`；可促成正常和平条约 | 不强制和平；不自动签约 |
| `RELIEF` | 灾荒救济 | 成员饥荒/瘟疫 | `0.40` | 转移粮食/国库，成员稳定 `+5` | 需要成本；不改变人口规则 |
| `RECOGNITION` | 相互承认 | 新盟主/新阵营成立 | `0.40` | 盟主合法性 `+0.10`，成员稳定 `+2` | 不产生 Treaty |

### 5.3 提案、投票与退出

```text
support = Σ (member.vote_weight * member.loyalty * vote)
vote ∈ {1 支持, 0 弃权, -1 反对}
support_normalized = max(0, support) / Σ member.vote_weight
```

- 支持阈值初值 `0.50`；
- 盟主票权 `1.2x`；
- `CLIENT` 不计票，但其宗主票权略微增加（初值 `+0.05`）；
- 未达到阈值：行动 `DECLINED`，盟主 `legitimacy -0.05`，冷却 `10` 回合；
- 成员拒绝：`loyalty -0.10`，记录 `【拒绝共同行动】`；
- 行动执行失败：`legitimacy -0.10`，成员 `loyalty -0.05`；
- 同一阵营同时只能有一个 `ACTIVE` 行动；冷却 `FACTION_ACTION_COOLDOWN = 20` 回合。

### 5.4 经济协作（汉萨核心）

经济行动是阵营的主要粘合剂，优先级高于军事：

- `TRADE_PACT`：成员之间路线利润小幅提高；不创建新贸易路线，只修正已有路线。
- `CONVOY`：降低成员路线被劫掠概率；成本由受益成员分摊。
- `RELIEF`：灾荒时进行粮食/国库转移；体现“利益共同体”而非慈善。
- 经济收益不直接增加全局科技或人口；只通过现有贸易/国库路径生效。
- 经济行动失败会导致成员认为“交会费没有回报”，降低 `loyalty`。

### 5.5 共同防御

`COMMON_DEFENSE` 是**磋商**，不是自动参战：

```text
join_prob = clamp(0.20
                + 0.35 * loyalty
                + 0.25 * pair_affinity(member, defender)
                + 0.20 * threat_level
                - 0.30 * member_war_exhaustion, 0, 0.85)
```

初值：

- `FACTION_DEFENSE_JOIN_BASE = 0.20`；
- 最大 `0.85`；
- 成员可拒绝；拒绝 `loyalty -0.10`；
- 参战走 `WarSystem` 的正常参战流程，不直接改矩阵；
- 不产生 `TreatyType::ALLIANCE`；
- 盟主不因成员拒绝而宣战。

### 5.6 制裁与调停

- `SANCTION` 只作用于外部目标；不针对阵营成员。
- 制裁通过 `diplomacyMatrix` 的有界修正和贸易路线收益修正实现；不直接阻断贸易。
- `MEDIATION` 只能提议和平，不能强制和平；和平仍由现有 `sign_treaty(TreatyType::PEACE)` 产生。
- 制裁/调停失败会降低盟主合法性；成功提高合法性。
- 不允许用制裁替代战争系统；战争仍由现有 `WarSystem` 决定。

### 5.7 行动上限

初值：

- 每阵营每 `20` 回合最多 1 个新行动；
- 每阵营同时最多 1 个 `ACTIVE` 行动；
- 全局每回合最多 `2` 条阵营行动事件，避免叙事刷屏；
- 行动成本从成员国库分摊，盟主承担 `30%`，其余按权力分摊；
- 成员国库不足时可以拒绝分摊，`loyalty -0.05`。

---

## 6. 崩溃与重组

### 6.1 凝聚力

```text
cohesion = 0.55 * average_pair_affinity
         + 0.20 * leader_legitimacy
         + 0.15 * common_action_success_rate
         + 0.10 * economic_benefit_share
```

初值：

- 成立时 `cohesion` 由公式计算，要求 `>= 0.50`；
- 每次评估更新；
- `cohesion` clamp 到 `[0, 1]`；
- `cohesion < 0.35` 连续 `2` 次评估 -> 进入 `DISSOLVING`。

### 6.2 盟主衰退

盟主衰退不自动等于阵营崩溃，但会触发重组：

| 信号 | 初值 | 结果 |
|---|---:|---|
| 盟主权力占阵营比例 | `< 0.20` | 不信任评估 |
| 盟主失去首都 | 立即 | 不信任评估 |
| 盟主军队低于阵营中位数 | `< 50%` | 不信任评估 |
| 盟主连续 2 次共同行动失败 | 初值 | 领导权挑战 |
| 盟主灭亡 | 立即 | 继承或解散 |

### 6.3 成员叛逃级联

- 单个成员退出：`loyalty` 邻近成员 `-0.05`；
- 20 回合内退出成员超过核心成员 `1/3`：立即进入 `DISSOLVING`；
- 核心成员在共同行动期间叛逃：标记 `【阵营叛逃】`，`legitimacy -0.10`；
- 盟主不能阻止和平退出；只能通过利益/声誉挽回。

### 6.4 解散

满足任一条件进入 `DISSOLVING`，经过 `FACTION_DISSOLVE_EVALS = 2` 次评估后 `DISSOLVED`：

- `cohesion < 0.35` 连续 2 次；
- 核心成员 `< 3`；
- 盟主灭亡且无合格继承人；
- 20 回合内成员流失超过 `1/3`；
- 盟主成为附庸或加入其他阵营；
- 阵营被外部战争打散（成员失去首都/领土，且 `cohesion < 0.40`）。

解散事件：

```text
【阵营解散】<name> 在第 <turn> 回合解散；原因：<reason>；
残存成员：<members>。
```

解散后：

- 所有成员 `faction_id` 清空；
- 成员进入 `FACTION_REFORM_COOLDOWN = 20`；
- 不自动开战；
- 历史记录保留，供 `world_history.txt` / `legends.txt` 使用；
- 允许在冷却后以新名称重组，不继承旧阵营 ID。

### 6.5 继承与遗产

- 盟主灭亡但阵营仍有 `>= 3` 个核心成员：按 `leader_score` 选新盟主，阵营继续，名称不变，`legitimacy` 重置为 `0.5`。
- 盟主灭亡且核心成员 `< 3`：解散。
- 解散后若成员仍高度亲和，可在冷却后形成新阵营；新阵营使用新 ID/新名称，历史中记录“继承自旧阵营”。
- 旧阵营的 `legends` 条目保留，不因解散删除。

---

## 7. 与现有系统的关系

### 7.1 总表

| 现有系统 | 阵营如何使用 | 阵营不得做什么 |
|---|---|---|
| `Treaty` / `active_treaties` | 只读；同盟/贸易/和平仍是硬契约；共同行动可调用 `sign_treaty()` | 不创建“阵营条约”替代 Treaty；不静默删除条约 |
| `allianceMatrix` | 只读；作为 `alliance_seed` 信号 | **绝不直接写**；成员身份不等于同盟 |
| `diplomacyMatrix` | 有界修正：同阵营小幅加成，敌对阵营小幅减成 | 不整体替换；不破坏对称性；不改动战争判定 |
| `warMatrix` | 只读；共同防御只调用正常参战 API | 不直接写；不自动宣战 |
| `Kingdom.is_vassal` / `overlord_kingdom_id` | 附庸作为 client 跟随宗主 | 不覆盖附庸关系；不让附庸独立入阵营 |
| `ReligionSystem` / `official_religion_id` | 只读身份向量；阶段 B 才允许有界好感修正 | 不创建宗教、不改国教、不触发改宗、不改变异端 |
| `CultureWeightSystem` | 只读文化向量；阶段 B 才允许有界漂移 | 不强制同化；不直接改城市文化 |
| `HistoryExporter` | 新增阵营快照/锚点 | 不改变原有数值口径 |
| `OutputSystem::write_legends_file` | 新增阵营纪事段 | 不删除/重排原有人物纪事 |

### 7.2 与 `allianceMatrix`：并存，不升级

- `allianceMatrix` 的事实来源仍是 `TreatyType::ALLIANCE`；阵营不改变这一点。
- 阵营成员可以是同盟，也可以不是；同盟可以跨阵营。
- 阵营成立不会把成员自动变成同盟；阵营解散不会自动解除同盟。
- `allianceMatrix` 只作为形成信号（`alliance_seed`）和共同防御的参考。
- 结论：**不升级、不替换、只读并存。**

### 7.3 与 `Treaty`：硬契约仍是硬契约

- `Treaty` 有签署方、期限、信任、撕约者；阵营没有这些法律字段。
- 阵营的“共同纲领/charter”是叙事与行为约束，不是 Treaty。
- 如果阵营要与外部签订贸易/和平/互不侵犯条约，必须走 `sign_treaty()`，由双方正常接受。
- 阵营不能替成员签署条约；只能由盟主代表阵营发起，成员可选择是否加入。
- 结论：**并存；Treaty 优先；阵营不替代法律层。**

### 7.4 与 `diplomacyMatrix`：有界修正

- `diplomacyMatrix` 仍是对称双边好感，由现有 `update_diplomacy_values()` 更新。
- 阵营只增加小幅修正，初值：
  - 同阵营核心成员：`+0.5 / 年`（不是每回合）；
  - 敌对阵营：`-0.5 / 年`；
  - 盟主对成员：`+0.2 / 年`；
  - 上限：单次修正不超过 `±1.0`，累计不超过 `±5.0`。
- 阵营修正是**成员对修正**，不要求两国接壤；由 `FactionSystem::apply_diplomacy_modifiers()` 对所有成员对应用，再交由现有 `diplomacyMatrix` 对称写入。现有 `update_diplomacy_values()` 的接壤逻辑不变。
- 修正必须 clamp 到现有 `DIPLOMACY_MIN/MAX`。
- 不允许阵营直接覆盖 `diplomacyMatrix`。
- 结论：**并存；阵营是修正器，不是替代品。**

### 7.5 与 `warMatrix` / `ally_join_wars`

- 阵营不直接写 `warMatrix`。
- `COMMON_DEFENSE` 只产生“参战请求”；成员按概率调用正常参战函数。
- `ally_join_wars` 的同盟参战逻辑不变；阵营防御请求在其后处理，避免重复参战。
- 阵营不改变 `WarType` 分类、不改变战争胜负公式。
- 结论：**并存；阵营只增加一个非强制的参战入口。**

### 7.6 与附庸

- 附庸关系是硬等级；阵营是软协调。
- 附庸不能独立加入阵营；它跟随宗主成为 `CLIENT`。
- 宗主在阵营中时，附庸计入阵营规模，但没有投票权。
- 宗主退出，附庸跟随退出；宗主灭亡，附庸按现有规则独立/转属，然后重新评估阵营。
- 阵营不能让附庸脱离宗主，也不能让附庸成为盟主。
- 结论：**附庸优先；阵营不覆盖附庸。**

### 7.7 与宗教 / 文化

- 阶段 A：只读，不改变任何宗教/文化状态。
- 阶段 B：允许有界影响，但必须单独开关、单独验收。
- 阵营不是宗教 bloc；宗教权重低于经济利益和安全利益。
- 结论：**阶段 A 只读；阶段 B 有界；永不替代宗教/文化系统。**

---

## 8. 宗教与文化影响

### 8.1 阵营身份向量

每个阵营维护一个只读的“身份向量”，用于亲和度、命名和叙事：

```text
culture_centroid[c] = Σ (member.power * member.culture[c]) / Σ member.power
religion_profile[id] = Σ (member.power where official_religion_id == id) / Σ member.power
```

- `culture_centroid` 是 4 维文化均值；
- `religion_profile` 按 `ReligionInstance.id` 统计，不合并 family；
- `dominant_family` 由 profile 加权得出；
- 阵营不创建新的 `ReligionInstance`；
- 阵营不改变成员的 `official_religion_id`。

### 8.2 亲和度中的宗教权重

- `ideology` 内部：文化 `0.45`、宗教 `0.35`、政体 `0.20`。
- 整体 `pair_affinity` 中：意识形态总权重 `0.30`，因此宗教对总亲和的直接贡献上限约 `0.105`。
- 宗教不能单独把两个政权拉进同一阵营；经济/安全信号必须同时成立。
- 宗教排他度只作为减分项，不作为绝对阻断（除非已处于战争）。

### 8.3 阶段 A：只读

阶段 A 明确不做：

- 不改变 `official_religion_id`；
- 不改变 `local_religions`；
- 不调用 `ReligionSystem::apply_conversion()`；
- 不改变 `has_heresy`；
- 不改变 `WarSystem::classify_war_type()`；
- 不改变文化漂移/回归；
- 不创建宗教、不合并宗教、不分裂宗教。

阵营对宗教的唯一影响是：**在外交好感修正中，同阵营/敌对阵营的小幅加减**，且该修正不改变宗教身份。

### 8.4 阶段 B：有界影响（需单独批准）

如果阶段 B 启用，建议：

| 效果 | 初值 | 开关 | 边界 |
|---|---:|---|---|
| 文化向阵营均值漂移 | `0.001 / 评估` | `CIV_FACTION_CULTURE=1` | 单次不超过 `±0.003`；不改变城市文化身份 |
| 同阵营异教好感惩罚减免 | `25%` | `CIV_FACTION_RELIGION=1` | 只改 `diplomacyMatrix`；不改国教/改宗 |
| 阵营 creed 叙事漂移 | 无机制效果 | `CIV_FACTION_RELIGION=1` | 只影响命名/文本 |
| 共同宗教节日/朝圣 | 稳定 `+1` | `CIV_FACTION_CULTURE=1` | 不产生新宗教 |

阶段 B 仍然不做：

- 不自动改宗；
- 不自动把成员变成同一宗教；
- 不因宗教差异自动开除成员；
- 不让阵营替代 A3 的宗教身份系统。

---

## 9. RPG 输出

### 9.1 `world_history.txt`

在每个 20 回合纪元中增加“阵营格局”段：

```text
【阵营格局】
北海商盟（盟主：<name>；成员：A、B、C；凝聚力 0.62；纲领：商盟）
  共同行动：护航（成功）、制裁 <target>（进行中）
盐路同盟（盟主：<name>；成员：D、E、F；凝聚力 0.55；纲领：混合）
边缘政权：G、H、I（未结盟）
```

纪元锚点新增：

- `阵营成立`
- `阵营加入`
- `阵营退出`
- `阵营叛逃`
- `盟主更替`
- `共同行动`
- `阵营解散`

锚点写入 `ctx.globalEventLog`，`HistoryExporter::classify_event()` 识别并输出；不新增 `EventType`。

最终摘要增加：

```text
【阵营兴亡】
本局共出现 N 个阵营；最长寿：<name>（<turns> 回合）；
盟主更替 X 次；共同行动 Y 次；解散 Z 个；
期末阵营：<list>；边缘政权：<count>。
```

### 9.2 `legends.txt`

在人物纪事之前或之后增加阵营纪事段：

```text
=== 阵营: 北海商盟 ===
存续: 第 41 回合 - 第 287 回合
盟主: <name>（第 41 - 190 回合）、<name>（第 190 - 287 回合）
纲领: 商盟
成员: A、B、C、D
大事: 成立；护航成功；制裁 <target>；成员 E 叛逃；解散。
```

人物纪事中增加一行：

```text
阵营: <faction_name>（<role>）
```

没有阵营的人物不输出该行，避免噪声。

### 9.3 `faction_trace.csv`（可选）

列建议：

```text
turn,faction_id,faction_name,charter,leader_id,leader_name,
member_count,core_count,client_count,cohesion,legitimacy,
power_share,active_action,event
```

用途：校准 3–5 数量、成员规模、凝聚力、盟主更替、共同行动频率、叛逃/解散频率。只读输出，不改变模拟。

### 9.4 叙事键

建议新增叙事键（具体文案可后续补）：

- `faction.founded`
- `faction.joined`
- `faction.left`
- `faction.defected`
- `faction.leader_changed`
- `faction.action_trade`
- `faction.action_convoy`
- `faction.action_defense`
- `faction.action_sanction`
- `faction.action_mediation`
- `faction.action_relief`
- `faction.dissolved`

阶段 A 可以先使用内联中文文本，阶段 B 再迁到叙事数据文件。

### 9.5 呈现原则

- 阵营是“历史层次”，不是新的数值面板；
- `world_history` 只写影响历史判断的阵营变化，不写每回合状态；
- `legends` 写有故事性的成立、背叛、调停、解散；
- 不输出内部投票明细，除非调试开关打开；
- 事件数量有上限：每回合最多 2 条阵营事件，每纪元最多 12 条阵营锚点。

---

## 10. 阶段 A / 阶段 B 边界

| 能力 | 阶段 A | 阶段 B |
|---|---|---|
| 数据模型 / trace | 是 | 继续 |
| 形成 / 解散 / 盟主 / 成员 | 是 | 继续 |
| 经济协作（贸易、护航、救济） | 是 | 继续 |
| 制裁 / 调停 | 是 | 继续 |
| 共同防御磋商 | 是，非强制 | 可升级为更强的防御承诺 |
| 自动参战 / 强制和平 | **否** | 需单独批准 |
| 阵营级外交 | 仅提案/代言 | 可形成阵营间关系 |
| 文化/宗教影响 | **只读** | 有界漂移/好感修正，单独开关 |
| 附庸整合 | client 跟随 | 可评估更复杂关系 |
| 合并 / 分裂 / charter 演化 | **否** | 是 |
| RPG 输出 | 是 | 继续增强 |
| golden 影响 | 默认关闭时无 | 单独验收 |

阶段 A 的完成定义：

- 默认关闭时 golden 逐字节不变；
- 开启后能稳定形成 3–5 个阵营（目标带）和边缘小国；
- 阵营不自动宣战、不写 `allianceMatrix`、不改宗教/文化；
- A2–A6 每阶段 8 次、A6 后完整 12 次 500 回合验收不退化；
- `world_history` / `legends` 能读出阵营层次；
- 所有阈值有校准记录。

---

## 11. 初值表（全部待校准）

| 常量 | 初值 | 用途 |
|---|---:|---|
| `FACTION_EVAL_INTERVAL` | 10 回合 | 阵营评估周期 |
| `FACTION_MIN_FORMATION_TURN` | 40 | 最早成立回合 |
| `FACTION_TARGET_MIN` | 3 | 目标下限 |
| `FACTION_TARGET_MAX` | 5 | 目标上限 |
| `FACTION_MIN_MEMBERS` | 3 | 核心成员下限 |
| `FACTION_MAX_CORE_MEMBERS` | 10 | 核心成员上限 |
| `FACTION_MAX_CLIENTS` | 2 | client 上限 |
| `FACTION_EDGE_MIN` | 0.55 | 连边/归附阈值 |
| `FACTION_JOIN_MIN` | 0.60 | 加入阈值 |
| `FACTION_EXIT_MAX` | 0.45 | 退出阈值 |
| `FACTION_HYSTERESIS_EVALS` | 2 | 滞回评估次数 |
| `FACTION_COHESION_MIN` | 0.50 | 成立凝聚力下限 |
| `FACTION_DISSOLVE_COHESION` | 0.35 | 解散凝聚力阈值 |
| `FACTION_DISSOLVE_EVALS` | 2 | 解散确认次数 |
| `FACTION_LEADER_CHALLENGE_RATIO` | 1.25 | 盟主挑战分数比 |
| `FACTION_LEADER_CHALLENGE_EVALS` | 2 | 挑战确认次数 |
| `FACTION_LEADER_POWER_FLOOR` | 0.20 | 盟主权力占比下限 |
| `FACTION_LEADER_LOSS_ARMY_RATIO` | 0.50 | 盟主军队低于阵营中位数比例 |
| `FACTION_DEFECT_WINDOW` | 20 回合 | 叛逃级联窗口 |
| `FACTION_DEFECT_FRACTION` | 0.34 | 叛逃比例阈值 |
| `FACTION_REFORM_COOLDOWN` | 20 回合 | 解散后重组冷却 |
| `FACTION_ACTION_COOLDOWN` | 20 回合 | 共同行动冷却 |
| `FACTION_ACTION_DURATION` | 20 回合 | 共同行动持续时间 |
| `FACTION_ACTION_SUPPORT_MIN` | 0.50 | 行动支持阈值 |
| `FACTION_ACTION_FAIL_LEGITIMACY` | -0.10 | 行动失败合法性 |
| `FACTION_ACTION_OPT_OUT_LOYALTY` | -0.10 | 拒绝行动忠诚 |
| `FACTION_DEFENSE_JOIN_BASE` | 0.20 | 防御参战基础概率 |
| `FACTION_DEFENSE_JOIN_MAX` | 0.85 | 防御参战最大概率 |
| `FACTION_TRADE_BONUS` | 0.05 | 贸易路线利润加成 |
| `FACTION_SANCTION_DIPLO` | -15.0 | 制裁外交修正 |
| `FACTION_SANCTION_TRADE` | -0.10 | 制裁贸易修正 |
| `FACTION_MEDIATION_DIPLO` | +10.0 | 调停外交修正 |
| `FACTION_CULTURE_PULL` | 0.001 / 评估 | 阶段 B 文化漂移 |
| `FACTION_RELIGION_TOLERANCE` | 0.25 | 阶段 B 同阵营异教惩罚减免 |
| `FACTION_DIPLO_SAME_MEMBER` | +0.5 / 年 | 同阵营好感 |
| `FACTION_DIPLO_RIVAL` | -0.5 / 年 | 敌对阵营好感 |
| `FACTION_DIPLO_CAP` | ±5.0 | 阵营好感累计上限 |
| `FACTION_EVENT_CAP_PER_TURN` | 2 | 每回合阵营事件上限 |
| `FACTION_ANCHOR_MIN_SEPARATION` | 0.70 | 锚点亲和度去重阈值 |
| `FACTION_BALANCE_TRIGGER` | 0.45 | 最大阵营权力占比触发制衡 |
| `FACTION_EDGE_POWER_SHARE` | 0.03 | 边缘小国权力占比 |
| `FACTION_EDGE_POPULATION` | 500 | 边缘小国人口阈值 |

---

## 12. 验收摘要

详细验收在 `docs/faction-implementation-plan.md`。设计层要求：

1. 默认关闭时，golden 逐字节不变。
2. 开启后按实现计划完成 8/12 次 500 回合运行，退出码 0。
3. 主基线 seed 12345 在宗教关/开下仍 `>= 30` 存活。
4. 多样性 seed 7 / 1 的阵营开启结果不低于同 seed 的阵营关闭结果。
5. 期末活跃阵营目标 `3–5` 个；允许因世界规模不足而少于 3，但不能超过 5。
6. 阵营成员不得自动参战；`allianceMatrix` 不得被阵营直接改写。
7. 阵营不得改变国教、改宗、异端判定。
8. 同一 seed 两次运行输出一致；阵营不消耗 `global_rng`。
9. `world_history.txt` 和 `legends.txt` 能表达阵营成立、盟主更替、共同行动、解散。

---

## 13. 冻结记录

G0 已通过，以下决策不再作为开放问题：

| 决策 | 冻结结果 |
|---|---|
| 阵营数量 | 3–5 目标带；允许 2，不超过 5 |
| 阶段 A 共同防御 | 允许低概率参战，最大 `0.85`，不自动；拒绝不宣战 |
| 附庸 | `CLIENT`，计入规模，无投票 |
| 边缘小国 `OBSERVER` | 阶段 B |
| A1 持久化 | 是；schema `40 → 41`，旧 schema 读为空阵营 |
| 阵营名称 | 阶段 A 生成器生成；数据文件后续再加 |
| 阶段 A 宗教/文化 | 完全不碰，只读 |
| 合并/分裂 | 阶段 B |

盟主允许连任，但受挑战阈值、权力占比、失去首都、连续行动失败约束；不设硬任期。

`FactionStatus::FORMING` 已删除；阵营成立当回合即为 `ACTIVE`。
