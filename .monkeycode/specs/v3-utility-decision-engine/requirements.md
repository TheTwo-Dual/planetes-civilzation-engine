# V3 需求效用驱动的行为决策引擎

## 目标

废除硬编码的“忠诚度低于 20 就叛乱”等固定人物行为规则。每个人物根据自身需求满足度、个人偏好与关系网，计算继续效忠、发动叛乱、叛逃敌国三种行为的效用，并选择效用最高者。

## 核心约束

1. 修改 `Person` 后执行 `make clean`，同步 `Civilization/contracts/StateSerializers.h`，快照 schema 递增。
2. 不破坏既有测试体系与基线结构；新增测试覆盖效用计算。
3. 不新增非预期 RNG 抽签；所有随机行为继续使用 `GameContext.global_rng`。

## 数据模型

```cpp
enum class NeedType { WEALTH, POWER, SECURITY };

struct Person {
    // 基础信息、家族信息、传记保留
    std::unordered_map<NeedType, double> satisfaction; // 0~100，越低越匮乏
    std::unordered_map<NeedType, double> preference;   // 天生固定，1.0 为基准
    std::unordered_map<int, double> relations;         // 人物好感/仇恨
};
```

## 效用计算

- 效忠：由三项需求满足度加权，叠加国家稳定度与国库状态。
- 叛乱：由权力/财富缺口按个人偏好归一化，并叠加现役指挥官军事加成。
- 叛逃：由对当前国王的仇恨、安全缺口与目标国富庶程度共同决定。
- 行为选择：`evaluate` 返回 LOYAL / REBEL / DEFECT；超过阈值 0.75 才执行。

## 涌现行为

- `handle_rebellion` 移除 `ambition > 80 && loyalty < 20` 判定；稳定度仅作为外部触发条件，具体人选由效用最高者决定。
- 叛乱传记按最大需求缺口输出“因连年欠饷 / 因受到国王猜忌 / 因战乱与瘟疫交加”等文案。
- `handle_defection` / `defect_person` 支持叛逃效用最高的角色转入更富庶的敌国。

## 需求更新

- 财富：国库赤字或税率 > 0.3 时每回合 -2；国库充盈且本回合获胜 +1。
- 权力：闲置人物每回合 -1；国王或现役指挥官每回合 +0.5。
- 安全：交战且处于劣势，或瘟疫期间，每回合 -3；和平时期 +0.5。

## 验证

- `make clean && make test` 全绿。
- 500 回合基线重新捕获并更新；`legends.txt` 出现基于需求匮乏的叛乱文案，家族与继承记录保持正常。
- 测试覆盖 `test_utility_rebellion_trigger`、效忠/叛逃效用与序列化 roundtrip。
