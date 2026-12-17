# `races.txt` 字段说明

`races.txt` 是本 mod 的 RPG 层规则表，由 `tools/race_calc.py` 与下游 RPG 读取。
`civsim` 不会加载它。

## 文件格式

```ini
# 注释
[race]
id = human
name = 人类
attribute_strength = 1
...
```

- 编码：UTF-8 无 BOM，LF。
- 分节：`[race]`；其他分节会被解析器忽略。
- 键值：`key = value`；键名大小写不敏感。
- 重复键：后值覆盖前值。
- 值：字符串、整数或小数；列表用逗号分隔的字符串。
- 注释：`#` 或 `;` 开头整行。

## 通用字段

| 键 | 类型 | 说明 |
|---|---|---|
| `id` | string | 唯一 ID，供 `--race` 使用 |
| `name` | string | 显示名 |
| `plural` | string | 复数/族群称呼 |
| `lifespan_years` | int | 平均寿命 |
| `adulthood_years` | int | 成年年龄 |
| `homeland` | string | 出生点描述 |
| `initial_affinity` | string | 初始好感规则 |
| `personality` | string | 性格描述 |
| `relations` | string | 对外关系 |
| `magic` | string | 魔法倾向 |
| `trait_id` | string | 天赋 ID |
| `trait_name` | string | 天赋名 |
| `trait_summary` | string | 天赋一句话说明 |
| `design_note` | string | 设计意图 |

## 属性字段

| 键 | 类型 | 说明 |
|---|---|---|
| `attribute_strength` | int | 力量修正 |
| `attribute_dexterity` | int | 敏捷修正 |
| `attribute_constitution` | int | 体质修正 |
| `attribute_intelligence` | int | 智力修正 |
| `attribute_perception` | int | 感知修正 |
| `attribute_charisma` | int | 魅力修正；原设定未提及时为 0 |
| `free_attribute_points` | int | 创建角色时可自由分配的点数 |

## 天赋字段

天赋字段以 `trait_` 开头，按种族不同而不同。`race_calc.py` 会把所有
`trait_*` 字段原样打印，因此新增字段不需要改计算器。

当前使用的字段：

### 人类

| 键 | 含义 |
|---|---|
| `trait_extra_skill_slots` | 额外技能槽 |
| `trait_skill_gain_multiplier` | 技能熟练度获取倍率 |

### 山地矮人

| 键 | 含义 |
|---|---|
| `trait_forging_success_bonus` | 锻造成功率加成 |
| `trait_equipment_enhance_cap_bonus` | 装备强化等级上限加成 |
| `trait_carry_capacity_bonus` | 负重上限加成 |

### 灰精灵

| 键 | 含义 |
|---|---|
| `trait_intelligence_skill_gain_bonus` | 智力相关技能熟练度加成 |
| `trait_rest_mana_regen_bonus` | 休息时魔力恢复加成 |
| `trait_start_random_magic_level` | 初始随机魔法等级 |

### 北方兽人

| 键 | 含义 |
|---|---|
| `trait_low_health_threshold` | 低血触发阈值 |
| `trait_low_health_attack_bonus` | 低血攻击加成 |
| `trait_poison_resistance` | 中毒抵抗 |
| `trait_disease_resistance` | 疾病抵抗 |
| `trait_start_physical_attack_bonus` | 初始物理攻击加成 |

### 半身人

| 键 | 含义 |
|---|---|
| `trait_crit_chance_bonus` | 暴击率加成 |
| `trait_dodge_chance_bonus` | 闪避率加成 |
| `trait_extra_loot_chance` | 额外战利品概率 |

## 引擎提示字段

这些字段只供文档、下游 RPG 或未来核心扩展使用，`civsim` 不读取：

| 键 | 说明 |
|---|---|
| `engine_tags` | 文化标签，逗号分隔 |
| `engine_name_pool` | 建议使用的名字池 |
| `engine_place_pool` | 建议使用的地名池 |
| `engine_event_theme` | 建议的事件主题 |

## 校验

```bash
python3 tools/race_calc.py --validate
```

校验内容：

- UTF-8 无 BOM、无 CRLF。
- 五个必需种族存在且无重复。
- 每个种族有 `id`、`name`、`trait_id`、`trait_name`。
- 六个 `attribute_*` 字段存在且为整数。
- `free_attribute_points` 为非负整数。

## 计算角色

```bash
python3 tools/race_calc.py --race northern_orc \
  --base str=12,dex=10,con=12,int=8,per=10,cha=10
```

输出为基础值、种族修正、最终值和天赋细项。`--json` 可输出机器可读结果。
