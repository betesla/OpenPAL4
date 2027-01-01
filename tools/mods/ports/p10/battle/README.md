# 接管式战斗：只读全场快照与技能状态

这是 **battle.framework@1** 的可选扩展，不是给原生敌人 AI 打补丁，也不是另一个战斗系统。未提供 `battle/framework` 仍走原生战斗；旧规则没有 `ai` 时仍调用 i32 `choose`，未定义 `effects` 时仍只有原中毒、眩晕、防御等规则。

## 作者入口

仅在使用对应能力时声明 `vk.battle.snapshot@1`、`vk.battle.effects@1`。仍须是锁中唯一的 `battle.framework` 提供者，且拥有规则文件。清单片段：

```json
{
  "provides": {"battle.framework": {
    "version":"1.0.0",
    "methods":["initiative","choose","impact","settle"],
    "structured":{"decide":{"input":"json","output":"json"}}
  }},
  "resources":{"battle/framework":"content/battle.json"}
}
```

`content/battle.json` 示例：

```json
{
  "format":1, "schedule":"round", "automatic":true, "ai":"decide",
  "effects":[{"id":"brand","name":"印记","duration":3,"maxStacks":2,"hp":-1,"defense":-1}],
  "skills":[
    {"id":"sigil","name":"叠印","target":"enemy","effectOnly":true,"apply":["brand"]},
    {"id":"erase","name":"净印","target":"enemy","effectOnly":true,"dispel":["brand"]}
  ]
}
```

### P10.1 快照

AI 仅在需自动决策的行动开始时执行。手动模式仍由人选指令，敌方继续走 AI。每次 `service.json` 调用限定同一提供者、同一代次、版本 ^1.0.0；AI 方法使用无持久状态的 JSON 输入和输出。例子：[TypeScript](decide.ts)、[Wasm C](decide.c)。后者用标准 `pal4_json_buffer` 工作区以及四个 i32 参数的方法，不依赖操作系统。

- `format=1, turn, actor, schedule, units, skills, attack, swap, escape, events`。turn 从 1 起，actor 和所有单位索引从 0 起，仅对本场有效。attack、swap 是当前合法目标索引数组；escape 已合并强制战斗和首领限制。events 为最近 8 件事件，字段 turn、actor、target、kind、amount。
- units 含 index、id、name、enemy、hp、maxHp、mp、maxMp、attack、defense、speed、initiative、position、due、guarding、poison、stun、effects、skills。攻防含当前状态修正，position 是己方内部位置，due 是已排好的下一次时间。effects 含 id、source、remaining、stacks。skills 为空表示共享技能表。顶层 skills 含各技能的 id、targets、target、cost、power、status、duration、effectOnly、apply、dispel；targets 已过滤资源、队友联动和目标状态。
- 返回 `{"turn":1,"actor":0,"command":"skill","skill":"sigil","target":6}`。除 skill 外的 attack、guard、swap、escape 不允许带 skill。guard/escape 的目标为行动者本人。主机重验回合、行动者、技能、费用、目标；不接受任意写状态。快照整体 ≤65536 字节，返回动作 ≤2048 字节。不截断单位；超限、非法返回或运行时错误放弃接管，原战斗继续，不重复发奖。

### P10.2 生命周期

- 状态 ID 在本规则内唯一，限 32 种，不覆盖 poison/stun。每技能最多 8 项驱散、8 项施加，先驱散后施加。`effectOnly:true` 只结算消耗和状态，不调用直接伤害/治疗；不可指定 power 或使用 down 目标。目标必须存活，复活后可追加状态。
- `duration` 1–255，按持有者的回合结束倒计时；当次新施加不扣一次。重复施加加层至 `maxStacks` 1–32，默认刷新持续，`refresh:false` 保留到期时点。`dispellable:false` 抗驱散；死亡清空，战斗结束不写入持久角色状态。
- `trigger` 为 start（默认）、end、hurt（直接命中且存活）、hit（直接造成伤害）。每层 `hp/mp` 为有符号增量，`attack/defense` 为被动固定值，均限 ±1000000。反射 `reflect` 是直接受伤时每层返回的百分比，单状态合计最多 100%；`skip:true` 跳过持有者行动。被动反射和状态增减不会递归触发 hit/hurt。阶段顺序：回合开始、毒与状态、确认指令、直接结算、受击和命中、技能驱散/施加、结束触发、过期。事件预算 131072；异常时本次单位、状态、费用、位置、排期及事件一并恢复。
- 实战只改模拟副本；预选物品在原始快照之后对副本生效，取消/失败回滚。胜利在回写通过后通知 ManagedReward，再经原生 quick_end 和奖励处理器交还。

## 验收

先由构建负责人运行 `pal4_mod_battle_framework_tests`（含无效 AI、超回合回滚、状态叠层/驱散/抗性/反射/死亡/过期/禁动）。使用独立目录及 M01 私有 0 号档，禁止指向玩家档：

```powershell
$runner='tools/mods/ports/p9/roster.py'
$inputs=@($root, $cli, $base, $vk, $data, $slot, $lab)
python -B $runner @inputs snapshotTS --dev --fast
python -B $runner @inputs snapshotWasm --dev --fast --clang $clang
python -B $runner @inputs snapshotBad --dev --fast
```

加 `--package-only` 仅构造测试签名包，校验锁，并用真实 VM 验证七组决策输入，包括敌我、改血换靶、叠层和驱散时机，写 `snapshot-service.json`；不算实际战斗。完整运行再要求真实六人场景，日志出现 snapshot、apply.brand、stack.brand、hp.brand、dispel.brand 和唯一 commit。反例在第 3 回合故意攻击自己，必须 rollback、无接管 commit，并由原战斗完成。用默认 P9 规则和无框架配置作为对照。三个 case 都是测试策略，不是正式难度或数值。
