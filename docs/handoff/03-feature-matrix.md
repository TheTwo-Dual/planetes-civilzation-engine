# 功能矩阵与 FR-6A0 契约

本文档把当前功能、环境变量、FR-6A0 A1–A6 的边界和 RPG 输出契约集中在一处，
便于接手者判断“打开哪个开关、会改哪些状态、会输出什么”。

## 1. 功能开关总表

`optional_feature_enabled(name)` 的规则是：环境变量存在、非空且不等于 `"0"` 时开启；
未设置时默认关闭。阵营子开关的默认值不同：主开关开启时，A3/A4/A5 默认开启，
trace 默认关闭。

| 开关 | 默认 | 作用 | 是否改 golden |
|---|---|---|---|
| `CIV_FACTIONS` | 关 | FR-6A0 阵营系统总开关 | 开启会改变历史分支 |
| `CIV_FACTION_ECON` | 开（主开关开时） | A3 贸易协定/护航/救济 | 开启会改变分支 |
| `CIV_FACTION_DIPLO` | 开（主开关开时） | A4 制裁/调停 | 开启会改变分支 |
| `CIV_FACTION_DEFENSE` | 开（主开关开时） | A5 共同防御磋商 | 开启会改变分支 |
| `CIV_FACTION_TRACE` | 关 | 输出 `faction_trace.csv` | 仅输出，不改状态 |
| `CIV_EMERGENT_RELIGIONS` | 关 | FR-5A3 宗教实例层总开关 | 开启会改变分支 |
| `CIV_RELIGION_DRIFT` | 开（主开关开时） | 宗教漂移 | 开启会改变分支 |
| `CIV_RELIGION_CONVERSION` | 开（主开关开时） | 改宗 | 开启会改变分支 |
| `CIV_RELIGION_SCHISM` | 开（主开关开时） | 宗教分裂 | 开启会改变分支 |
| `CIV_RELIGION_WAR` | 开（主开关开时） | 宗教战争 | 开启会改变分支 |
| `CIV_RELIGION_MODIFIERS` | 开（主开关开时） | 宗教修正 | 开启会改变分支 |
| `CIV_RELIGION_NAMING` | 开（主开关开时） | 宗教命名 | 开启会改变分支 |
| `CIV_RELIGION_MOD_TAX` | 关 | 宗教税收修正 | 开启会改变分支 |
| `CIV_RELIGION_MOD_MILITARY` | 关 | 宗教军事修正 | 开启会改变分支 |
| `CIV_RELIGION_MOD_RESEARCH` | 开（主开关开时） | 宗教研究修正 | 开启会改变分支 |
| `CIV_RELIGION_MOD_CULTURE` | 开（主开关开时） | 宗教文化修正 | 开启会改变分支 |
| `CIV_RELIGION_TRACE` | 关 | `religion_trace.csv` | 仅输出 |
| `CIV_NAMED_CULTURES` | 关 | 数据驱动命名文化 | 开启会改变分支 |
| `CIV_WAR_TYPES` | 关 | 6 类战争分类/叙事 | 开启会改变文本/分支 |
| `CIV_EPIC_WORLD_RECORDS` | 关 | 世界级史诗事件 | 开启会改变文本/分支 |
| `CIV_EPIC_WAR_RECORDS` | 关 | 世界大战/绞肉机记录 | 开启会改变文本 |
| `CIV_AGGREGATE_WAR_DECLARATIONS` | 关 | 同回合多目标宣战合并 | 开启会改变文本 |
| `CIV_DEDUP_COURT_REPORTS` | 关 | 宫廷战争报告去重 | 开启会改变文本 |

数据路径变量：

```text
CIV_BUILDINGS_PATH
CIV_TECHS_PATH
CIV_EVENT_TEMPLATES_PATH
CIV_EVENTS_PATH
CIV_NARRATIVE_PATH
CIV_NAMES_PATH
CIV_TOPONYMY_PATH
CIV_CULTURES_PATH
CIV_RELIGIONS_PATH
CIV_RELIGION_NAMES_PATH
CIV_ACTION_COMBOS_PATH
```

## 2. FR-6A0 A1–A6

### A1：数据模型、RNG、trace、schema

- `Faction` / `FactionMember` / `FactionCommonAction` / `FactionStatus` /
  `FactionCharter` / `FactionRole`。
- `GameContext::factions`、`next_faction_id`、`faction_actions`、
  `next_faction_action_id`、`faction_join_cooldown_until`、`faction_trace_dir`。
- 快照 schema **41**；旧 schema 40 读取为空阵营。
- `FactionRng` 是独立 SplitMix64 流，不消耗 `global_rng`。
- `faction_trace.csv` 14 列，表头稳定。

### A2：形成、盟主、成员、解散

- 每 10 回合评估，最早第 10 回合形成。
- 目标活跃阵营数上限 5；核心成员 3–10；附庸 client 上限 2。
- 信号：意识形态、共同敌人、共同利益、霸主威胁、既有同盟。
- 成员保留主权；附庸作为 client 跟随宗主进出。
- 解散条件包括核心成员不足、凝聚力过低、盟主衰退/灭亡等。
- 事件上限每回合 2 条阵营事件。

### A3：经济协作

- `TRADE_PACT`：阵营内部贸易加成，有成本。
- `CONVOY`：护航，降低被劫掠风险，有成本。
- `RELIEF`：救济，单次国库/粮食上限，稳定度 +5。
- 只通过正常经济字段和行动状态产生效果；不写外交/战争矩阵。

### A4：制裁与调停

- `SANCTION`：对目标的外交/贸易惩罚，有窗口和成本。
- `MEDIATION`：调停，改善外交/合法性。
- 不允许强制和平、创建条约或宣战。
- 只使用 sanctioned/mediated 的阵营动作。

### A5：共同防御磋商

- 发现成员被攻击时，盟主发起磋商。
- 核心成员按概率决定是否响应；拒绝降低成员忠诚/盟主合法性。
- 参战走正常 `WarSystem` 入口，不直接写 `warMatrix`/`allianceMatrix`。
- 最大参战概率 `0.85`；没有自动宣战、没有世界大战强制升级。
- 每回合事件预算仍为 2；A3/A4 事件可能占满预算，A5 动作仍写入 trace。

### A6：RPG 输出

只读输出层，新增：

- `world_history.txt` 每 20 回合纪元的 `【阵营格局】`。
- `world_history.txt` 最终 `【阵营兴亡】`。
- 阵营锚点：成立、加入、退出、盟主更替、共同行动、解散、叛逃。
- 每纪元阵营锚点上限 12；单纪元实际通常 0–5。
- `legends.txt` 的 `【阵营纪事】`、成员/大事/盟主任期。
- 人物块中的 `阵营: <faction>（<role>）`，仅成员输出。
- 不新增 `data/faction_names.txt`；A6 叙事使用内联中文。
- 不修改模拟状态、RNG、事件预算、宗教/文化、Treaty、外交/战争矩阵。

## 3. RPG 输出契约

### 3.1 `world_history.txt` 的阵营格局

每个 20 回合纪元末尾（A2 后形成过阵营的世界）：

```text
【阵营格局】
- 北海商盟（盟主：甲国；成员：乙国、丙国；凝聚力 0.62；纲领：商盟）
  共同行动：护航（成功）、制裁 丁国（进行中）
- 边缘政权：戊国、己国（未结盟）
```

规则：

- 只列未解散阵营（`status != DISSOLVED`）。
- 凝聚力保留两位小数。
- 成员顺序来自 `Faction.members`，盟主单独标出。
- 共同行动按 `start_turn`、`id` 排序。
- 无活跃阵营时输出 `（本纪元无活跃阵营）`，保留历史完整性。

### 3.2 `world_history.txt` 的阵营兴亡

最终摘要：

```text
【阵营兴亡】
本局共出现 2 个阵营；最长寿：北海商盟（第 20 - 470 回合）。
盟主更替 1 次；共同行动 7 次；解散 1 个。
期末阵营：北海商盟；边缘政权：33 个。
```

规则：

- 阵营数来自 `ctx.factions`。
- 最长寿按成立到解散/期末计算。
- 共同行动次数按 `ctx.faction_actions` 计。
- 边缘政权 = 期末存活且不属于任何未解散阵营的政权。
- 解散数按 `dissolved_turn >= 0` 或 `status == DISSOLVED` 计。

### 3.3 `legends.txt` 阵营纪事

```text
========================================
【阵营纪事】
========================================

=== 阵营: 北海商盟 ===
存续: 第 20 回合 - 第 470 回合
盟主: 甲国（第 20 - 300 回合）、乙国（第 300 - 470 回合）
纲领: 商盟
成员: 甲国、乙国、丙国
大事: 成立；成员 丙国 加入；盟主更替 乙国；护航成功；解散。
```

人物块：

```text
=== 人物: 甲王 (王国 1) ===
阵营: 北海商盟（盟主）
...
```

角色中文映射：`LEADER=盟主`、`CORE=核心`、`CLIENT=附庸`、`OBSERVER=观察`。

### 3.4 `faction_trace.csv`

固定 14 列：

```text
turn,faction_id,faction_name,charter,leader_id,leader_name,
member_count,core_count,client_count,cohesion,legitimacy,
power_share,active_action,event
```

字符串字段包含逗号、引号、换行时使用 CSV 引号转义。`CIV_FACTIONS=0` 时不生成。

## 4. 验收与观察

当前 8 次 500 回合验收全部 exit 0：

| seed | religion | factions | 存活 |
|---:|---:|---:|---:|
| 12345 | 0 | 0 | 39 |
| 12345 | 0 | 1 | 35 |
| 12345 | 1 | 0 | 44 |
| 12345 | 1 | 1 | 40 |
| 1 | 0 | 0 | 17 |
| 1 | 0 | 1 | 17 |
| 7 | 0 | 0 | 3 |
| 7 | 0 | 1 | 3 |

A6 与 A5 的存活数完全一致；`CIV_FACTIONS=0` 时 50 个 golden 文件逐字节不变。
详细观察和事件计数见 `docs/reports/fr6a0_a6_rpg_output.txt`。

## 5. 已知限制

- A6 历史动作状态是最终状态，不是纪元时点快照（见审查报告 F5）。
- 阵营解散后可能保留“本纪元无活跃阵营”的空段（F6）。
- A6 8 次验收未接入 CI（F4）。
- 阵营系统是阶段 A；合并/分裂、观察员、文化/宗教有界影响、阵营战争属于 B 阶段，
  需要单独批准。
- 阵营行动不替代 Treaty/allianceMatrix；不要期待“加入阵营=自动同盟”。
