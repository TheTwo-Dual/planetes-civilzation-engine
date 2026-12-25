# Mods 审查与修复计划

- 审查日期：2026-12-06
- 仓库：`planetes-civilzation-engine`
- 分支：`feature/micro-macro-integration`
- 审查对象：`mods/legend_of_the_unnamed/`、`mods/custom_culture/`
- 当前版本：`3.4.0.0`
- 当前 HEAD：`d54dc7f`
- 工作区状态：审查开始时 `git status` 干净；没有需要补提交的改动，因此未创建新提交。
- 本阶段约束：**只写文档，不修改代码**；不触碰 FR-5A0 冻结文档；不实施 A3 禁止的模拟行为改动。

## 目录结构

```text
docs/reviews/mods-audit-20261206/
├── README.md                  # 本文件：范围、结论、目录索引
├── issues.md                  # 13 个问题、证据、影响、验收标准
├── plans.md                   # 按 R-01…R-13 逐个列出的计划
├── reflections.md             # 每个计划对应的反思
└── final-refined-plan.md      # 汇总全部反思后的完善计划
```

## 结论摘要

1. 两个 mod 的数据完整、可加载：`legend` 加载 42 个事件模板和 7 个剧情事件；`custom_culture` 的 4 个文化可正常显示。
2. `make test` 为 `15316 checks / 0 failures`；`race_calc.py --validate` 通过；`baseline.sh check` 通过。
3. 最高优先级问题不是 mod 数据损坏，而是**运行目录会改变核心 Hook 的加载结果**：同一 seed、同一 500 回合，无 mod 在 baseline 临时目录为 39 个存活政权，在 `Civilization/` 目录为 29 个；`legend` 在无 Hook 临时目录为 37 个，在正常目录为 6 个。
4. 多个 mod 文档/元数据存在版本、schema、可选开关和 golden 表述漂移。
5. 当前没有自动化的 mod 数据回归测试；`legend` 的完整表复制、narrative key 覆盖、activate.sh 路径都依赖人工检查。

## 关键测试矩阵

| 场景 | 运行目录 | seed | 文件数 | 存活政权 | 总人口 |
|---|---|---:|---:|---:|---:|
| 无 mod，baseline 临时目录 | 无 Hook | 12345 | 50 | 39 | 8506 |
| 无 mod，正常目录 | `Civilization/` | 12345 | 40 | 29 | 5159 |
| legend，正常目录 | `Civilization/` | 12345 | 17 | 6 | 272 |
| legend，无 Hook 临时目录 | 无 Hook | 12345 | 48 | 37 | 10411 |
| 无 mod，正常目录 | `Civilization/` | 7 | 15 | 4 | 843 |
| legend，正常目录 | `Civilization/` | 7 | 48 | 37 | 3683 |
| custom_culture，正常目录 | `Civilization/` | 7 | 21 | 10 | 1017 |
| custom_culture，无 Hook 临时目录 | 无 Hook | 7 | 12 | 1 | 88 |

## 重要边界

- 本目录中的计划只是方案，不代表已经修改代码。
- 涉及 C++ 加载路径、RNG、golden 的改动必须先经过决策门，因为可能改变基线。
- 文档修复不能覆盖 FR-5A0 冻结文档。
- 编码检查结果：mod 文件实际为 UTF-8 无 BOM + LF；如果下游需要 GBK，只能在导出层转码。
