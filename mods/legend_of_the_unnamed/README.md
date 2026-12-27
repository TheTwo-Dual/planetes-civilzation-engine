# 《无名者传说》种族设定

目标引擎：`3.4.0.0`
类型：内容包 + 下游 RPG 规则包  
目录：`mods/legend_of_the_unnamed/`

这是一个**五族共存的奇幻内容包**：人类、山地矮人、灰精灵、北方兽人、半身人。
它同时服务两层：

1. **civsim 历史引擎**：替换名字池、地名词根、剧情事件与常见事件，让生成的历史
   带上五族文化质感。
2. **下游 RPG / 角色系统**：`races.txt` 提供属性修正、天赋、寿命、出生点与初始
   好感规则；`tools/race_calc.py` 可直接计算角色属性。

> 重要边界：civsim 的 `Person` 没有 RPG 六属性、技能槽、装备、暴击/闪避等字段。
> 因此 `races.txt` **不会**被 `civsim` 自动加载；属性/天赋由 RPG 层消费。引擎层
> 实际生效的是 `data/` 下的名字、地名和事件。详细映射见
> `docs/engine-mapping.md`。

---

## 快速开始

先编译引擎：

```bash
cd /path/to/planetes-civilzation-engine
make -C Civilization -j4 app
```

运行内容包：

```bash
mods/legend_of_the_unnamed/activate.sh 12345 500
```

`activate.sh` 会设置：

```text
CIV_EVENTS_PATH
CIV_EVENT_TEMPLATES_PATH
CIV_NAMES_PATH
CIV_TOPONYMY_PATH
CIV_NARRATIVE_PATH
CIV_DEDUP_COURT_REPORTS=1
CIV_EPIC_WAR_RECORDS=1
CIV_EPIC_WORLD_RECORDS=1
CIV_AGGREGATE_WAR_DECLARATIONS=1
CIV_WAR_TYPES=1
```

`CIV_WAR_TYPES=1` 只启用类型化宣战叙事文本（宗教战争、继承战争、贸易战争等），
不改变战争判定或模拟行为。

并进入 `Civilization/` 运行 `build/civsim`。脚本会自动创建 `output/`，并在缺少
`worldmap.bin` 时调用 `Civilization/tools/gen_worldmap.sh` 生成地图。

`CIV_DEDUP_COURT_REPORTS`、`CIV_EPIC_WAR_RECORDS`、`CIV_EPIC_WORLD_RECORDS` 与
`CIV_AGGREGATE_WAR_DECLARATIONS` 是核心事件层的可选增强：分别让同一王国每 5 回合
只输出一次宫廷战争报告、记录“绞肉机”式最高死亡战役与首次世界大战、记录 28 类
世界编年史事件（原有 7 类 + 长和平/商业繁荣/大萧条/文化复兴/宗教分裂/帝国统一/
军阀时代/人口爆炸/人口崩溃/城市革命/技术停滞/佣兵时代/气候灾变，以及 8 条后续链）、
把同一王国同回合的多个宣战合并成一句。
上述四个增强开关默认关闭；`CIV_WAR_TYPES` 仅控制宣战叙事文本。激活本 mod 后
是独立内容分支，不应与未激活的核心 golden 逐字节比较。

手动激活：

```bash
cd Civilization
CIV_EVENTS_PATH=../mods/legend_of_the_unnamed/data/events.txt \
CIV_EVENT_TEMPLATES_PATH=../mods/legend_of_the_unnamed/data/event_templates.txt \
CIV_NAMES_PATH=../mods/legend_of_the_unnamed/data/names.txt \
CIV_TOPONYMY_PATH=../mods/legend_of_the_unnamed/data/toponymy.txt \
CIV_NARRATIVE_PATH=../mods/legend_of_the_unnamed/data/narrative.txt \
CIV_DEDUP_COURT_REPORTS=1 \
CIV_EPIC_WAR_RECORDS=1 \
CIV_EPIC_WORLD_RECORDS=1 \
CIV_AGGREGATE_WAR_DECLARATIONS=1 \
CIV_WAR_TYPES=1 \
./build/civsim 12345 500
```

RPG 规则校验与角色计算：

```bash
python3 mods/legend_of_the_unnamed/tools/race_calc.py --validate
python3 mods/legend_of_the_unnamed/tools/race_calc.py --list
python3 mods/legend_of_the_unnamed/tools/race_calc.py --race mountain_dwarf
python3 mods/legend_of_the_unnamed/tools/race_calc.py --race grey_elf \
  --base str=8,dex=12,con=8,int=15,per=13,cha=10
```

---

## 目录

```text
mods/legend_of_the_unnamed/
├── README.md                 # 本文件
├── mod.json                  # 内容包清单
├── races.txt                 # 五族规则表（RPG 层）
├── activate.sh               # 引擎内容包启动脚本
├── data/
│   ├── names.txt             # 完整核心名字池 + 五族精选 + RPG 分族名字池
│   ├── toponymy.txt          # 完整核心词根 + 五族精选地名词根
│   ├── events.txt            # 原剧情事件 + 五条种族文化事件
│   ├── event_templates.txt   # 原事件模板 + 五条族群事件（ID 9001-9005）
│   └── narrative.txt         # 完整叙事表 + 因果/并列/递进/转折/结果连接词池
├── tools/
│   └── race_calc.py          # 标准库角色属性计算器
└── docs/
    ├── races.md              # 五族完整设定与设计原则
    ├── race-schema.md        # races.txt 字段说明
    ├── engine-mapping.md     # 引擎层/RPG 层边界与映射
    └── examples.md           # 五个示例角色
```

---

## 五族一览

| 种族 | 属性修正（力量/敏捷/体质/智力/感知/魅力） | 天赋 | 引擎层气质 |
|---|---|---|---|
| 人类 | +1/+1/+1/+1/+1/+1，额外 2 自由点 | 多才多艺：+1 技能槽，技能熟练度获取 +10% | 边境开拓、贸易、迁徙 |
| 山地矮人 | +2/-1/+3/-1/+1/0 | 符文血脉：锻造 +15%，强化上限 +1，负重 +15 | 石厅、契约、符文锻造 |
| 灰精灵 | -2/+1/-2/+3/+2/0 | 古老记忆：智力技能 +15%，休息回魔 +20%，随机 1 级魔法 | 森林、古歌、大衰减记忆 |
| 北方兽人 | +3/+1/+2/-2/-1/0 | 战斗韧性：低血攻击 +20%，毒/病抗 +25%，物攻 +2 | 荒原、战团、试炼 |
| 半身人 | -2/+3/-1/+1/+2/0 | 幸运眷顾：暴击 +3%，闪避 +3%，额外战利品 10% | 商队、社区、运气 |

完整设定见 `docs/races.md`，字段解释见 `docs/race-schema.md`。

---

## 设计原则

- 种族提供**倾向**，不是限制。兽人可以点智力成为法师，精灵可以穿重甲上前线。
- 个体差异大于种族共性；自由属性点、职业、经历与选择优先。
- 引擎层只负责生成“历史事实与文化氛围”，不负责角色卡结算。
- 不修改核心 C++；未激活时核心 golden 不变；激活后是独立内容分支，不与
  golden 逐字节比较。所有内容通过数据文件激活。
- 所有文件使用 UTF-8 无 BOM + LF。

---

## 兼容性与限制

- 目标引擎：`3.4.0.0`；如果核心数据表结构变化，需要重新核对本 mod 的完整表副本。
- `data/event_templates.txt` 是**完整表复制**后追加，不能只保留 9001-9005；
  否则内置事件会被整表替换掉。
- `data/events.txt` 同理，保留原有 `black_death` / `golden_age` 后再追加。
- `data/narrative.txt` 是**完整表复制**后改造；它新增了因果/并列/递进/转折/结果连接词池，
  并改造了高频的灾害、阶级冲突、冬季战役、宗教战争等模板。只保留新增部分会导致
  其他叙事 key 丢失。
- 宫廷战争报告去重、最高死亡战役“绞肉机”、首次世界大战命名、28 类世界编年史
  事件（含 8 条后续链）、同回合宣战合并是核心事件层的可选功能，由
  `CIV_DEDUP_COURT_REPORTS` / `CIV_EPIC_WAR_RECORDS` / `CIV_EPIC_WORLD_RECORDS` /
  `CIV_AGGREGATE_WAR_DECLARATIONS` 开启；不设置时核心行为与 `3.4.0.0` golden
  完全一致。
- 不包含 `buildings.txt` / `techs.txt` 覆盖，默认使用引擎原版。
- 不包含脚本 Hook：引擎的 Hook 触发点是固定的，且没有 per-person 种族字段；
  强行写通用 Hook 会把种族效果错误地施加给所有人物。
- 当前没有“种族出生点分配”机制；`homeland` 与 `initial_affinity` 是 RPG 层字段，
  引擎层不会按种族分配城市。
- `data/names.txt` 与 `data/toponymy.txt` 保留五族精选条目，并追加完整的核心
  名字/词根池；重复项去重，五族条目仍排在前面。

---

## 验证

```bash
python3 mods/legend_of_the_unnamed/tools/race_calc.py --validate
python3 mods/legend_of_the_unnamed/tools/race_calc.py --table

# 引擎 smoke test：加载 45 建筑、77 科技、42 事件模板、7 剧情事件
make -C Civilization -j4 app
Civilization/tools/gen_worldmap.sh Civilization/worldmap.bin
cd Civilization
CIV_EVENTS_PATH=../mods/legend_of_the_unnamed/data/events.txt \
CIV_EVENT_TEMPLATES_PATH=../mods/legend_of_the_unnamed/data/event_templates.txt \
CIV_NAMES_PATH=../mods/legend_of_the_unnamed/data/names.txt \
CIV_TOPONYMY_PATH=../mods/legend_of_the_unnamed/data/toponymy.txt \
CIV_NARRATIVE_PATH=../mods/legend_of_the_unnamed/data/narrative.txt \
CIV_DEDUP_COURT_REPORTS=1 \
CIV_EPIC_WAR_RECORDS=1 \
CIV_EPIC_WORLD_RECORDS=1 \
CIV_AGGREGATE_WAR_DECLARATIONS=1 \
CIV_WAR_TYPES=1 \
./build/civsim 12345 1
```

预期日志：

```text
[DataRegistry] loaded 42 event template(s) from .../event_templates.txt
[EventLoader] loaded 7 story event(s) from .../events.txt
```
