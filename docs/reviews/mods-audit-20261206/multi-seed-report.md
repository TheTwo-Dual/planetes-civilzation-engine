# 多 seed 验收报告

- 日期：2026-12-06
- 分支：`feature/micro-macro-integration`
- 回合：500
- 地图 seed：12345
- Hook：默认关闭（不设置 `CIV_HOOKS_PATH`）
- 场景：`no_mod`、`legend_of_the_unnamed`、`custom_culture`

## 结果

| 场景 | 模拟 seed | 存活政权 | 总人口 | 输出文件数 | 状态 |
|---|---:|---:|---:|---:|---|
| no_mod | 1 | 17 | 2426 | 28 | OK |
| legend | 1 | 5 | 1490 | 16 | OK |
| custom_culture | 1 | 5 | 824 | 16 | OK |
| no_mod | 7 | 3 | 238 | 14 | OK |
| legend | 7 | 24 | 4522 | 35 | OK |
| custom_culture | 7 | 1 | 88 | 12 | OK |
| no_mod | 42 | 45 | 4950 | 56 | OK |
| legend | 42 | 13 | 2191 | 24 | OK |
| custom_culture | 42 | 4 | 472 | 15 | OK |
| no_mod | 12345 | 39 | 8506 | 50 | OK |
| legend | 12345 | 39 | 10872 | 50 | OK |
| custom_culture | 12345 | 5 | 817 | 16 | OK |
| no_mod | 2024 | 64 | 18777 | 75 | OK |
| legend | 2024 | 64 | 15771 | 75 | OK |
| custom_culture | 2024 | 64 | 13446 | 75 | OK |

原始数据：`multi-seed-results.tsv`。

## 验收结论

1. 15 次运行全部返回 0；每个场景在每个 seed 都生成了完整输出，无崩溃。
2. `no_mod` 的 seed 12345 为 39 个存活政权 / 8506 人口，和 canonical baseline 一致。
3. `legend` 在各 seed 均能生成历史；seed 12345 为 39 / 10872。seed 1 和 seed 42
   的存活政权数明显低于 `no_mod`，说明五族事件/名字池会改变内容分支的历史走向。
4. `custom_culture` 在各 seed 均能加载 4 个文化；seed 12345 为 5 / 817，
   seed 2024 为 64 / 13446，分支波动很大，不能用单 seed 判断平衡性。
5. R-08 合并完整核心 names/toponymy 后，`legend` 的 seed 42 从 42 降到 13，
   seed 7 从 14 升到 24。这是名字池条目变化改变 RNG 抽取的结果，符合 D-2
   “内容 mod 是独立分支”的决策；因此本报告只比较同环境、同 seed 的内容分支。

## 环境复现

`no_mod`：

```bash
cd Civilization
env -u CIV_HOOKS_PATH ./build/civsim 12345 500 --no-log
```

`legend`：

```bash
env -u CIV_HOOKS_PATH mods/legend_of_the_unnamed/activate.sh 12345 500
```

`custom_culture`：

```bash
env -u CIV_HOOKS_PATH mods/custom_culture/activate.sh 12345 500
```

> 2024 seed 的 500 回合运行时间较长，但输出文件数达到 75，最终汇总行为完整；
> 验收中使用最终生成后的 `world_history.txt`，不使用运行中途的文件。
