# Religion Trace CSV Schema（A1 冻结）

状态：**A1 冻结**

输出文件：`output/religion_trace.csv`

开关：`CIV_RELIGION_TRACE=1`（默认关闭）

写入时机：每 10 回合一次，`turn % 10 == 0`，从 `turn = 0` 开始。

完整跑完且 `max_turns` 是 10 的倍数时，运行结束时补一个 `turn = max_turns` 的边界快照；因此 `max_turns=20` 会得到 `turn 0 / 10 / 20` 三次采样。

编码：UTF-8 无 BOM，LF。

副作用：纯只读；不修改任何 state，不触发事件，不消耗 `global_rng`。

## 1. CSV 表头

表头固定为一行，字段顺序不可变：

```csv
turn,religion_id,name,archetype_id,family,parent_id,born_turn,founder_id,origin_city_id,followers,cities,kingdoms,transcendence,exclusivity,hierarchy,militancy,asceticism,proselytism
```

`turn = 0` 时写表头；后续采样追加数据行，不重复表头。

## 2. 字段说明

| 字段 | A1 值 | 语义 |
|---|---|---|
| `turn` | `0, 10, 20, ...` | 采样回合 |
| `religion_id` | `0/1/2/3` | A1 = `ReligionType` 的整数值；A3 改为 `ReligionInstance.id`（从 1 开始单调递增），字段名不变 |
| `name` | `PAGAN_placeholder` 等 | A1 占位名；A3 使用原型名或生成名 |
| `archetype_id` | 空字符串 | A1 不加载原型；A3 使用匹配到的原型 id |
| `family` | `PAGAN` / `POLYTHEIST` / `MONOTHEIST` / `HUMANIST` | A1 = `ReligionType` 字符串；A3 保留为 tradition / tendency 标签 |
| `parent_id` | `-1` | A1 无分裂；A3 使用母宗教 `religion_id` |
| `born_turn` | `-1` | A1 无实例生命周期；A3 使用诞生回合 |
| `founder_id` | `-1` | A1 无创始人；A3 使用人物 id |
| `origin_city_id` | `-1` | A1 无发源地；A3 使用城市 id |
| `followers` | 非负整数 | 该宗教在所有存活王国中的信徒总数；按城市人口 × 宗教份额汇总，四舍五入到整数 |
| `cities` | 非负整数 | 以该宗教为多数信仰的城市数；空 `local_religions` 时回退到王国官方宗教 |
| `kingdoms` | 非负整数 | 官方宗教为该宗教的存活王国数 |
| `transcendence` | 0.000–1.000 | 教义维度 1 |
| `exclusivity` | 0.000–1.000 | 教义维度 2 |
| `hierarchy` | 0.000–1.000 | 教义维度 3 |
| `militancy` | 0.000–1.000 | 教义维度 4 |
| `asceticism` | 0.000–1.000 | 教义维度 5 |
| `proselytism` | 0.000–1.000 | 教义维度 6 |

每个采样回合固定输出 4 行，顺序为 `PAGAN`、`POLYTHEIST`、`MONOTHEIST`、`HUMANIST`。

## 3. A1 占位 doctrine

这些值不是最终教义，只是 A1 的数据管道占位。A3 会用 `religions.txt` 原型或真实漂移值替换。

| ReligionType | transcendence | exclusivity | hierarchy | militancy | asceticism | proselytism |
|---|---:|---:|---:|---:|---:|---:|
| `PAGAN` | 0.30 | 0.25 | 0.20 | 0.20 | 0.40 | 0.15 |
| `POLYTHEIST` | 0.55 | 0.40 | 0.55 | 0.50 | 0.40 | 0.40 |
| `MONOTHEIST` | 0.85 | 0.80 | 0.55 | 0.65 | 0.45 | 0.80 |
| `HUMANIST` | 0.20 | 0.35 | 0.30 | 0.15 | 0.30 | 0.65 |

## 4. A1 → A3 语义演变

A1 只做数据管道，不实现 `ReligionInstance`、`religions.txt` 加载、doctrine drift、原型匹配。

A3 接入真实宗教系统后：

- `religion_id` 从枚举整数变成 `ReligionInstance.id`，**从 1 开始单调递增**。
- `name` 从占位名变成原型名或生成名。
- `archetype_id` 从空字符串变成真实原型 id。
- `parent_id`、`born_turn`、`founder_id`、`origin_city_id` 从 `-1` 变成真实值。
- 6 个 doctrine 字段从占位常量变成真实教义向量。
- `family` 字段名保持不变，但语义从“机制模板”逐步退化为 tradition / tendency 标签。

字段名和列顺序在 A3 不改，统计脚本可以继续读取。
