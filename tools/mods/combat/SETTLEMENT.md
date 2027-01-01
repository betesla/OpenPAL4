# 评分与战斗结算（pal4.base 1.3.0）

新增结构化接口 pal4.rules.settlement@1，源文件 pal4.base/src/settlement.ts，精确字段见 mod.json。数字布尔量为 0/1。宿主只传本次实际计算的值，不导出指针、任意物品写入或随机数生成器。旧版包未提供此接口、无包、非有限输入、结果超界或服务失败时沿用本步原生结果，不重新抽样或重放写入。

|方法|执行边界|
|---|---|
|settleScore / settleLimit|每个评分事件的乘积按无符号 32 位回绕；先写累计值及次数，再按有符号值限幅。score_changed 收到当次增量，不是限幅后的总分。|
|settleThreshold|原有剧情战评优先；战斗非活动时直接 4。其余按候选 0 至 3 逐项读门槛，返回 1 即停止，默认严格大于。|
|settleCoins / settleMonsterExperience|原流程只遍历状态 3、4 的怪；前者返回累计数，保留二进制单精度 0.001f 再按双精度运算、原宿主截断；后者为回绕后的经验累计。|
|settleDrop|仅对四槽中的非零物品各抽一次。0 点可命中 0 概率，500 点与 0.5 不是相等；NaN 保留 x87 的无序接受，不进入脚本。|
|settleRank|0–4 战评对应奖励项和倍率。count 为 0–6，前 count 个 t0…t5 为 1–6 类别，余项必须为零；倍率 0–32，整表原子校验。数据库须有指定类别的候选，空池仍走原有明确错误，不能伪造物品。|
|settlePool|按游戏数据库枚举顺序与重复行，返回候选下标，不是物品 ID。保留 fullPool 策略与原版长度减一算法。|
|settleExperience|仅合法槽、未倒下且等级低于 99。条件读取后备、非活动、焦点因子，按顺序各步舍入至 float。原生仍负责升级查表、技能、累计字和战后展示。|

扩展可只替换一个方法，如 @service/pal4.rules.settlement::settleExperience(json)->json。完整示例在 test_settlement.py。扩展提供此接口或挂接其任意阶段均须显式 requires.capabilities 包含 vk.save.branch@1，否则分支解析拒绝；分支绑定已验证作者，切换分支须重启章节。直接修改并重签基础包属于替换基础世界，不等于扩展分支。临时阵容的原有跳过常规结算路径不变。此门禁不宣称涵盖其他历史原生 Hook。

## 对照

1. 运行现有 combat_game_event_handler_tests、combat_report_preparer_tests、combat_reward_processor_tests 对应测试目标。新增断言覆盖真实写入、无效返回、抽数次数、倍率整表回退和等级保护，原有无服务用例同时执行。
2. 重签官方工程、更新锁后运行 python -B tools/mods/combat/test_settlement.py <pal4_mod> <含 library/pal4.base.p4mod 和 trust.json 的新官方目录>。在私有目录签发单方法扩展，检验缺能力拒绝，分支扩展生效及禁用后恢复。会话测试不启动玩家。
3. 用同一新引擎、同一原始私有槽和随机种子，分别冷启只含旧官方 1.2.0、新官方 1.3.0 的两个独立配置，按 tools/mods/ports/p10/replay.py 和 tools/mods/ports/android_game/replay.py 的既有胜利回场路线复验。检查每次动作、胜负、评分、金钱、经验、物品、等级及回场后状态，不比较锁摘要或运行时间。新包须检查实际触发方法计数及 fallback/lastError；零掉落槽或低战评不会触发相应掉落或奖池，补用有候选和非空掉落槽的战斗。不得以服务测试代替真实战斗。

PC 示例（均为独立新目录，旧版配置 $old 应预先锁定 1.2.0，$slot 为私有 M01/1 剧情 10600）：

```powershell
python -B tools/mods/combat/test_settlement.py $hostExe $official --profiles "$lab/plans"
foreach ($name in 'old','stock','replacement') {
  $plan = if ($name -eq 'old') { $old } else { "$lab/plans/$name" }
  python -B tools/mods/ports/p10/replay.py --profile $plan --slot $slot --data $data --exe $exe --normal-clock --combat-seed 1 --frames 0 --out "$lab/$name"
  if ($LASTEXITCODE) { throw $name }
}
```

stock 和 replacement 由同一官方包、同一临时签发的测试扩展分别禁用/启用生成，不保存测试私钥。replacement 的合格人物得到战评加成后整份经验 +1（不再应用个人倍率）；须观察实际回场增量及分支，单纯启动成功不算通过。PC 和 Android 都跑完同一锁后，用 python -B tools/mods/library/tests/compare_battle.py --pc "$lab/stock" --android $android --profile "$lab/plans/stock" --reference "$lab/old/logs/combat-inputs.jsonl" 比较新旧真实事件并核验双端。Android 必须导入并激活同一签名包和同一锁；若启动器停用空扩展配置，使用相同无战斗影响的已签名扩展重建新旧两套配置。运行中在开发会话查询 {"op":"rules.stats"} 的 pal4.rules.settlement 计数；没有诊断通道时只记行为对照，不声称所有方法已实战命中。
