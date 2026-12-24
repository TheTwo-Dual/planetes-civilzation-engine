# 交接文档索引

本目录是 `planetes-civilzation-engine` 的归档与交接入口。它记录**当前事实状态**、
程序审查结论、构建/验证流程、功能开关、工作区分类和打包恢复方法。

当前快照：

| 项目 | 值 |
|---|---|
| 版本 | `3.4.0.0` |
| 分支 | `feature/micro-macro-integration` |
| 提交 | `416916e`（FR-6A0-A6 RPG 输出） |
| 最新功能 | FR-6A0 A1–A6 阵营系统，A6 为纯输出 |
| 权威测试 | `15316 checks / 0 failures / 0 failed cases` |
| 权威 golden | 50 文件，`hash=c2b6a9e3721f49da` |
| 主基线存活 | seed 12345 / religion 0 / factions 1 = 35（>=30） |
| 源码编码 | UTF-8 无 BOM + LF；不是 GBK |

## 文档列表

1. [01-program-review.md](01-program-review.md)
   - 全程序审查：边界、主循环、状态模型、系统分层、数据流、模块清单和审查发现。
2. [02-build-test-release.md](02-build-test-release.md)
   - 构建、运行、测试、ASAN、golden、CI、编码、工具链和发布/恢复流程。
3. [03-feature-matrix.md](03-feature-matrix.md)
   - FR-6A0 A1–A6、环境变量、输出契约、验收结果和已知限制。
4. [04-workspace-and-archive.md](04-workspace-and-archive.md)
   - 工作区分类、生成物、归档报告、交接包内容、排除项、校验和恢复方法。
5. [05-handover-checklist.md](05-handover-checklist.md)
   - 下一任维护者接手清单和发布前检查项。

## 先读什么

- 只想运行：读 `README.txt` 的快速开始，或本文档的“最短运行路径”。
- 要改模拟行为：先读 `ARCHITECTURE.md`、`02-build-test-release.md` 的确定性与 golden 规则。
- 要改阵营系统：先读 `docs/faction-system.md`、`docs/faction-implementation-plan.md`、
  `03-feature-matrix.md`。
- 要接手工作区或迁移环境：读 `04-workspace-and-archive.md` 和
  `05-handover-checklist.md`。

## 最短运行路径

```bash
cd planetes-civilzation-engine
make -C Civilization -j4 app
make -C Civilization -j4 test

mkdir -p /tmp/planetes-run
cp Civilization/worldmap.bin /tmp/planetes-run/
cd /tmp/planetes-run
/path/to/planetes-civilzation-engine/Civilization/build/civsim 12345 500 --no-log
ls output/
```

如果 `worldmap.bin` 不存在：

```bash
Civilization/tools/gen_worldmap.sh Civilization/worldmap.bin
```

当前地图 seed 12345 的 `worldmap.bin` SHA-256：

```text
3ad248ddfa0b328ab423a6b7aad85731b96c63a759f1802faedd45e999672fe5
```

## 文档权威性说明

`README.txt`、`ARCHITECTURE.md` 和 `CHANGELOG.md` 是历史累积文档，其中部分测试数
（如 `14942`）和目录清单早于 A6。**本目录的当前状态以本页、实际测试输出和
`Civilization/tools/baseline/golden/` 为准。** 发现冲突时，不要先改 golden；
先按 `02-build-test-release.md` 重新跑测试和 baseline，再决定是否需要更新文档。
