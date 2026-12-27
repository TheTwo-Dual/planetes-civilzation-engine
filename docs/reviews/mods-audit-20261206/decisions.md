# 决策记录

- 日期：2026-12-06
- 分支：`feature/micro-macro-integration`
- 当前版本：`3.4.0.0`

## D-1：R-01 Hook 加载策略

**决策：B2 — 示例 Hook opt-in。**

- 仓库自带的 Hook 移到 `Civilization/data/scripts/hooks/examples/`。
- 默认运行不加载示例 Hook，保持 39 / 8506 的 canonical baseline。
- 需要 Hook 时设置 `CIV_HOOKS_PATH`，或把文件复制到 `data/scripts/hooks/`。
- 状态：已实现，提交 `cab7901`。

## D-2：R-12 事件 RNG 隔离

**决策：接受现状，不改造 EventSystem。**

内容 mod 激活后就是独立历史分支。新增事件模板/剧情事件会改变 `global_rng`
调用顺序，这是内容增量的预期结果，不作为模拟层缺陷修复。

约束：

- 内容 mod 的结果只与同环境、同 seed 的内容 mod 运行比较。
- 不与未激活 mod 的核心 golden 逐字节比较。
- 平衡性结论必须使用多 seed 验收，不能用单 seed 证明。
- 如果未来要求“加内容但不改变 RNG 流”，另立设计提案，不在本次范围内。

## D-3：R-08 names/toponymy 范围

**决策：保留 mod 精选池，同时追加完整核心池。**

- `mods/legend_of_the_unnamed/data/names.txt` 保留五族精选条目，并追加
  `Civilization/data/names.txt` 的完整核心条目。
- `mods/legend_of_the_unnamed/data/toponymy.txt` 同样保留精选词根并追加核心词根。
- 追加项去重；mod 原有条目顺序保留，核心新条目追加在各分节末尾。
- 状态：已实现。

## D-4：R-13 多 seed 环境约定

- 回合数：500。
- 地图 seed：12345。
- 模拟 seed：1、7、42、12345、2024。
- 场景：`no_mod`、`legend`、`custom_culture`。
- Hook：默认关闭；不接受隐式 `CIV_HOOKS_PATH`。
- 记录：存活政权、总人口、输出文件数、运行状态。

结果见 `multi-seed-results.tsv`。
