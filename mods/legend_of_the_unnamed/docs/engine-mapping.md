# 引擎层 / RPG 层映射

本 mod 刻意分成两层，避免把 RPG 角色规则硬塞进历史引擎。

## 两层分工

| 层 | 消费内容 | 负责什么 |
|---|---|---|
| civsim 历史引擎 | `data/names.txt`、`data/toponymy.txt`、`data/events.txt`、`data/event_templates.txt`、`data/narrative.txt` | 在完整核心名字/词根池上追加五族精选，生成混合名字、地名、历史事件与文化氛围；叙事表提供因果/并列/递进/转折/结果连接词池 |
| 下游 RPG / 角色系统 | `races.txt`、`tools/race_calc.py` | 六属性修正、自由点、天赋、寿命、出生点、初始好感 |

`civsim` 的 `Person` 结构没有 `strength` / `dexterity` / `constitution` /
`intelligence` / `perception` / `charisma`，也没有技能槽、装备、暴击、闪避、
中毒、疾病、魔力等字段。项目在 `ARCHITECTURE.md` 中明确把“奇幻/魔法内容”列为
非目标；因此本 mod 不修改核心 C++。未激活时核心 golden 不变；激活后是独立
内容分支，不应与 golden 逐字节比较。

## 逐族映射

### 人类

| 设定 | 引擎层 | RPG 层 |
|---|---|---|
| 全属性 +1 | 不适用 | `attribute_* = 1` |
| 2 点自由属性 | 不适用 | `free_attribute_points = 2` |
| 多才多艺 | 不适用 | `trait_extra_skill_slots`、`trait_skill_gain_multiplier` |
| 随机人类城镇 | 不适用 | `homeland = random_human_town` |
| 各城镇中立 | 不适用 | `initial_affinity = neutral` |
| 适应力/野心 | 边境迁徙、贸易、开拓事件 | `engine_tags` |

### 山地矮人

| 设定 | 引擎层 | RPG 层 |
|---|---|---|
| 体质 +3、力量 +2、感知 +1、智力 -1、敏捷 -1 | 不适用 | `attribute_*` |
| 符文血脉 | 符文锻造事件 | `trait_forging_*`、`trait_equipment_*`、`trait_carry_*` |
| 石厅城市 | 山地/石厅地名与事件 | `homeland = dwarf_hall_or_hold` |
| 矮人城镇友善 | 不适用 | `initial_affinity` |

### 灰精灵

| 设定 | 引擎层 | RPG 层 |
|---|---|---|
| 智力 +3、感知 +2、敏捷 +1、力量 -2、体质 -2 | 不适用 | `attribute_*` |
| 古老记忆 | 古歌/记忆事件与研究增长 | `trait_intelligence_skill_gain_bonus`、`trait_rest_mana_regen_bonus`、`trait_start_random_magic_level` |
| 森林聚落 | 森林/林冠地名与事件 | `homeland = elf_forest_enclave` |
| 对人类略冷淡 | 不适用 | `initial_affinity` |

### 北方兽人

| 设定 | 引擎层 | RPG 层 |
|---|---|---|
| 力量 +3、体质 +2、敏捷 +1、智力 -2、感知 -1 | 不适用 | `attribute_*` |
| 战斗韧性 | 战团/试炼事件与军队增长 | `trait_low_health_*`、`trait_poison_resistance`、`trait_disease_resistance`、`trait_start_physical_attack_bonus` |
| 荒原部落 | 荒原/战鼓地名与事件 | `homeland = orc_tribe_or_warcamp` |
| 以实力评判 | 不适用 | `initial_affinity` |

### 半身人

| 设定 | 引擎层 | RPG 层 |
|---|---|---|
| 敏捷 +3、感知 +2、智力 +1、力量 -2、体质 -1 | 不适用 | `attribute_*` |
| 幸运眷顾 | 幸运商队事件 | `trait_crit_chance_bonus`、`trait_dodge_chance_bonus`、`trait_extra_loot_chance` |
| 散居城镇 | 商队/社区事件 | `homeland = random_town_halfling_community` |
| 中立偏友善 | 不适用 | `initial_affinity` |

## 为什么不做 per-person 种族字段

要做真正的 per-person 种族，需要：

1. 给 `Person` 增加 `race_id` 或 `race_name`。
2. 在 `PersonSystem` 的贵族/平民/学者/新生儿创建路径统一分配种族。
3. 在 `contracts/StateSerializers.h` 中序列化/反序列化该字段，并提升快照 schema。
4. 修改输出、测试与 golden 基线。
5. 定义种族出生点、城市种族构成、跨族婚姻、好感等规则。

这不是一个纯数据 mod，会改变核心行为与确定性基线。当前内容包选择不这么做，而是
把角色规则交给 RPG 层。未来若核心提供 `RaceSystem`，`races.txt` 可以直接作为
数据输入复用。

## 引擎层实际生效的内容

- 名字池：`data/names.txt`
- 地名词根：`data/toponymy.txt`
- 剧情事件：`data/events.txt`
- 常见事件：`data/event_templates.txt`
- 叙事模板：`data/narrative.txt`。其中 `grammar.conj.cause`、`grammar.conj.parallel`、
  `grammar.conj.progress`、`grammar.conj.contrast`、`grammar.conj.result` 是五类
  连接词池；`tpl.local_disaster` 等高频模板会按确定性 hash 在这些句式中抽取。
- 可选事件增强：`CIV_DEDUP_COURT_REPORTS=1` 让宫廷战争报告每王国每 5 回合只输出
  一次；`CIV_EPIC_WAR_RECORDS=1` 记录最高死亡战役“绞肉机”和首次世界大战；
  `CIV_EPIC_WORLD_RECORDS=1` 记录 28 类世界编年史事件：原有世界饥荒、瘟疫、
  黄金时代、技术革命、信仰大一统、文明断层、大迁徙，新增长和平、商业繁荣、大萧条、
  文化复兴、宗教分裂、帝国统一、军阀时代、人口爆炸、人口崩溃、城市革命、技术停滞、
  佣兵时代、气候灾变，以及饥荒余波、瘟疫余波、黄金时代终结、信仰裂痕、战后重建、
  技术扩散、移民定居、黑暗时代 8 条后续链；`CIV_AGGREGATE_WAR_DECLARATIONS=1`
  把同一王国同回合的多个宣战合并成一句。
  上述四个增强开关默认关闭；`CIV_WAR_TYPES=1` 只启用类型化宣战文本，不影响
  战争判定。激活 mod 后是独立内容分支，不应与未激活的 golden 逐字节比较。

事件效果是**王国级/聚落级**的，不是“这个种族的人物获得 +3 体质”。例如
`dwarf_runeforge_boom` 表示“境内矮人社区完成符文锻造”。剧情事件会消耗 5% 金币，
而常见事件模板 9002 才提供金币、稳定度与研究点收益；两者不要混为一谈。
