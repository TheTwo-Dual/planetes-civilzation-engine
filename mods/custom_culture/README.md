# 自定义文化示例

目标引擎：`3.4.0.0`
类型：纯数据 mod（文化定义）
目录：`mods/custom_culture/`

这个 mod 演示如何用数据文件新增“有名字、有文化向量、有长期修正”的文化传统。
它不修改 C++，也不替换核心事件/名字表；只通过 `CIV_CULTURES_PATH` 让引擎读取
本目录的 `data/cultures.txt`。

## 快速开始

```bash
make -C Civilization -j4 app
mods/custom_culture/activate.sh 7 300
```

`activate.sh` 会设置：

```text
CIV_NAMED_CULTURES=1
CIV_CULTURES_PATH=<mod>/data/cultures.txt
```

## 它改变了什么

- 新王国建立时，按“王国名 + 王国 id”的稳定哈希从文化表中选择一个文化。
- 该文化的四维向量成为王国初始官方文化，并影响首都及后续城市的地方文化。
- 文化的 `food/gold/military/research/growth` 乘数和
  `diplomacy/culture_change` 加值会在 `Kingdom::update_cached_effects()` 中生效。
- `kingdom_*.bin` 新增 `文化传统: ...` 行；文化作品列传新增作品原属文化。
- 文化作品会记录 `origin_culture_key`；该字段自快照 schema 39 引入，当前快照 schema 为 41。

未设置 `CIV_NAMED_CULTURES=1` 时，文化表即使被加载也不会参与模拟，核心 golden
保持不变。

## 文件格式

```ini
[culture:ember_compact]
name=余烬契约团
description=一句话说明
values=0.74,0.36,0.54,0.46
food_mod=0.96
gold_mod=1.10
military_mod=1.08
research_mod=1.02
growth_mod=0.98
diplomacy_mod=0.02
culture_change_mod=0.08
traits=熔炉契约,雇佣兵,火器工坊
```

- `[culture:id]`：文化唯一 id，建议只用小写字母、数字和下划线。
- `values`：四个 0~1 的浮点数，逗号或空格分隔；缺省为 `0.5,0.5,0.5,0.5`。
- `food_mod/gold_mod/military_mod/research_mod/growth_mod`：乘数，默认 `1.0`。
- `diplomacy_mod/culture_change_mod`：加值，默认 `0.0`。
- `traits`：展示用标签，逗号分隔；当前不直接产生额外规则。
- `description`：预留给后续事件/UI；当前不写入编年史。

## 加一个自己的文化

1. 复制 `data/cultures.txt`，新增一个 `[culture:your_id]` 段。
2. 让 `activate.sh` 指向你的文件，或直接：

```bash
cd Civilization
CIV_NAMED_CULTURES=1 CIV_CULTURES_PATH=/path/to/your_cultures.txt \
  ./build/civsim 7 300
```

3. 运行后查看 `Civilization/output/kingdom_*.bin` 的 `文化传统` 行。

## 注意

- 文化分配是确定性的：同一个 `sim_seed`、同一个王国名和 id 会得到同一个文化；默认种子 7 能同时出现多个文化。
- 文化表只影响新王国；已经存在的王国不会在中途重新分配文化。
- 文化向量仍会随城市传播、外交、作品共鸣和征服而漂移；`culture_key` 是“出身传统”，
  不是永久不变的文化身份。
- 目前引擎没有给四个维度命名。若你要做“海洋文化 vs 草原文化”，请在 mod 文档里
  自行约定维度含义，并保持所有文化使用同一套约定。
