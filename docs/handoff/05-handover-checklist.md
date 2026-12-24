# 交接检查清单

本清单用于下一任维护者接手、发布临时版本或迁移环境。每一项都应可复核，
不要只凭“看起来正常”打勾。

## 1. 接手前确认

- [ ] 当前分支：`feature/micro-macro-integration`
- [ ] 当前提交：`416916e`（或明确记录新提交）
- [ ] 版本：`3.4.0.0`
- [ ] `git status --short` 干净（除生成物）
- [ ] 已阅读 `docs/handoff/README.md`
- [ ] 已阅读 `docs/handoff/01-program-review.md`
- [ ] 已阅读 `docs/faction-system.md` 和 `docs/faction-implementation-plan.md`
- [ ] 知道源码/输出是 UTF-8，不是 GBK；GBK 只在导出层处理
- [ ] 知道 golden 绑定 GCC/libstdc++，不要随意升级 CI 镜像

## 2. 构建与基础测试

```bash
cd planetes-civilzation-engine
make -C Civilization clean
make -C Civilization -j4 app
make -C Civilization -j4 test
make -C Civilization -j4 test-asan
```

验收：

- [ ] app 构建成功
- [ ] `checks=15316 failures=0 failed_cases=0`（或记录新数字）
- [ ] ASAN/UBSAN 无报告
- [ ] 修改核心头文件后执行了 clean 全量重编译

## 3. golden 与地图

```bash
sha256sum Civilization/worldmap.bin
Civilization/tools/baseline.sh check
```

期望：

```text
3ad248ddfa0b328ab423a6b7aad85731b96c63a759f1802faedd45e999672fe5  worldmap.bin
turns=500 sim_seed=12345 map_seed=12345 files=50 hash=c2b6a9e3721f49da
Baseline OK: all output files match golden
```

- [ ] 地图哈希匹配
- [ ] 50 个 golden 文件全部 SAME
- [ ] 没有 MISSING/EXTRA/DIFF
- [ ] 若 DIFF，先排查代码/地图/编译器，不要直接 capture

## 4. A6 功能验收

主基线：

```bash
CIV_FACTIONS=1 CIV_FACTION_ECON=1 CIV_FACTION_DIPLO=1 CIV_FACTION_DEFENSE=1 \
CIV_FACTION_TRACE=1 CIV_EMERGENT_RELIGIONS=0 \
Civilization/build/civsim 12345 500 --no-log
```

- [ ] exit 0
- [ ] 存活 35（或记录当前值并说明变化）
- [ ] `world_history.txt` 有 `【阵营格局】` 和 `【阵营兴亡】`
- [ ] `legends.txt` 有 `【阵营纪事】`
- [ ] 人物块有 `阵营: <faction>（<role>）`
- [ ] `faction_trace.csv` 14 列、可解析
- [ ] 每纪元阵营锚点不超过 12

关闭：

```bash
CIV_FACTIONS=0 CIV_EMERGENT_RELIGIONS=0 \
Civilization/build/civsim 12345 500 --no-log
```

- [ ] 不生成 `faction_trace.csv`
- [ ] 不出现 `【阵营格局】` / `【阵营兴亡】` / `【阵营纪事】`
- [ ] 不出现人物 `阵营:` 行
- [ ] 50 个 golden 文件逐字节匹配

## 5. 8 次验收

按 `seed 12345/1/7 × religion 0/1 × factions 0/1` 跑 500 回合。当前基准：

```text
39 / 35 / 44 / 40 / 17 / 17 / 3 / 3
```

- [ ] 8 次全部 exit 0
- [ ] 主基线 >=30
- [ ] factions=0 与 golden 一致
- [ ] factions=1 的 A6 存活数与 A5 一致（纯输出）
- [ ] 报告更新到 `docs/reports/`

## 6. 打包前

- [ ] 新增/修改的文档已提交
- [ ] `git status` 干净
- [ ] 没有把 `.git/` 放进包
- [ ] 没有把 `build/`、`output/` 放进 handoff 包
- [ ] 决定是否携带 `runs/`（handoff 默认不带）
- [ ] 决定是否携带地图（推荐带）
- [ ] 包名包含版本、模式、日期
- [ ] 包内包含 `GIT_INFO.txt`
- [ ] 包内包含 `PACKAGE_MANIFEST.txt`
- [ ] 包内包含 `SHA256SUMS`
- [ ] 外部有 `.tar.gz.sha256`

## 7. 打包后验证

```bash
cd dist
sha256sum -c planetes-civilzation-engine-3.4.0.0-handoff-20261224.tar.gz.sha256
tar -tzf planetes-civilzation-engine-3.4.0.0-handoff-20261224.tar.gz | head
```

解包到临时目录后至少做一次：

```bash
tar -xzf planetes-civilzation-engine-3.4.0.0-handoff-20261224.tar.gz -C /tmp/handoff-check
cd /tmp/handoff-check/planetes-civilzation-engine-3.4.0.0-handoff-20261224
make -C Civilization -j4 app
make -C Civilization -j4 test
Civilization/tools/baseline.sh check
```

- [ ] 解包成功
- [ ] 包内源码可构建
- [ ] 包内 golden 50/50 SAME
- [ ] 包内地图哈希正确
- [ ] 包内没有 `.git`、`build`、`output`（handoff 模式）

## 8. 交接说明中必须写清

- [ ] 当前提交/分支/版本
- [ ] 测试数、ASAN、golden 指纹
- [ ] 主基线存活数和 8 次验收表
- [ ] 已知风险：文档漂移、工具链绑定、A6 未入 CI、动作状态语义
- [ ] 包路径和 SHA-256
- [ ] 未推送/已推送状态
- [ ] 下一阶段建议（A6 完成；B 阶段需单独批准）
