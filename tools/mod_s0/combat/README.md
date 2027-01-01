# S0.1 物理普攻基准

使用已构建的 `pal4_combat_actor_start_contract` 和原版数据；不启动游戏、不读写存档。每次选独立的私有输出目录，不将原始日志、机器路径提交到仓库。

```powershell
python -B tools/mod_s0/combat/replay.py $exe $gamedata --output $privateRun --baseline tools/mod_s0/combat/m01.json
```

脚本为两个独立子进程设置 `PAL4_MOD_S0_COMBAT=1` 和 `PAL4_TRACE_NORMAL_ATTACK=1`，不改父环境。普通合同测试不设前者，保持原调用顺序和断言。不要同时开启全局 MT 比较追踪：基准会在每击之后用私有 RNG 副本验证状态。

- 复用 M01 夹具的首个怪物 → 玩家。原有选种过程不计入采样；对同一 seed 各运行普通命中与 C2 一次性挡伤。二者是按原夹具先后执行的两次攻击，不是从完整战斗快照分别重放。
- `source`、`target` 为注册表实例 ID。`kind=0` 是 Physical，`mode=1` 为任务字节 73。`main`、`secondary` 来自生产层实际计算的有符号浮点值，非根据 HP 倒推。`samples` 包括整个 Handle 的消耗，按完整 RNG 终态验证单个 624 字窗口；`rng` 是生产概率层记录的逐次抽样，不含其他系统抽样。
- 两击均应派发一次 `ae_physical_attack`；只有普通命中触发一次 wounded，C2 保持目标 HP 不变。夹具明确禁止反伤，`reflected_hp_loss` 是攻击者 HP 净损失，这里只能验证为零，不能证明非零反伤正确。
- 每次运行保留 stdout、stderr 与 `vectors-1.json`、`vectors-2.json`。只比较两次运行的对应向量，不比较日志中的临时地址。退出码为 0、`run.json` 状态为 `matched` 且 `vectors.diff` 为空才算通过。这证明当前构建可重复；判断后续版本是否等价还需与已保存的基准向量比对。

[m01.json](m01.json) 是 S0 实测数值基准，只含本夹具的数值和事件，不含资源与机器路径。上面给出 `--baseline` 后还会比较本次与已保存的结果，差异写 `baseline.diff` 并以非零退出。输出目录必须不存在。本例不存在公式之外的随机消耗，故要求抽样数与逐次抽样完全一致；出现新消耗要先定位而不是覆盖基准。
