# 角色成长：pal4.rules.growth@1

pal4.base 1.4.0 增加 src/growth.ts；入口仍是 src/physical.ts。六个方法分别是结构化服务，数值字段见 mod.json。无此接口（含旧版基础包）、未安装运行时、拒绝响应时保留原生计算。没有给角色增加存储字段。

## 调用边界

- 战后经验增量仍由 1.3.0 的结算规则处理。之后 rewards.cpp 的 NextLevel 把实得经验交给 GameDataUpgradeSelector::FindNextRecord。growthSelect 每页接收同角色最多 8 行，l0/x0…l7/x7 是等级/经验上界，count 之外的槽位无效。best 初值 100。返回 -1 表示保留原选择，否则返回本页 0 基序号；只能选择比当前 best 小的合法等级。官方要求经验上界 **严格大于** 当前经验，取最小等级、同级首条；无合格行不捏造满级记录。失败页使整个查找退回同次单遍扫描的原生结果。没有暴露地址、行句柄或其他角色的行。最终是否升级仍以宿主原有的严格升序检查为准。
- growthUpper 计算当前等级可保留经验的上限（当前行经验阈值减一），不改变数据库阈值。覆盖值不得越过原区间上下界。只有有效正阈值进入此服务。growthCarry 将原经验限制到前一级阈值至该上限的闭区间。原数据倒置、缺行、特殊负值保持原生边界行为。战斗仍按原顺序先写下界、再读取校正值、需要时走验证 setter；setter 已改变读数时不强行覆盖。
- growthStats 从命中的 UpgradeData 行取 hp/rage/mp/attack/defense/speed/luck/spirit（其中 rage 是 CA_ADDITIONAL_RAGE，spirit 是 CA_WILL）。整组提交；要求 32 位有符号范围的非负整数，最大 HP 至少 1。原表特殊值或非法回包不能被部分改写。宿主保留五灵、其他属性、装备重算及更新通知。growthRestore 分别处理重算后的生命和真气（slot 7、9），结果限制在 0 到最大值。
- growthLearn 按 Stunt 表当前角色的正门槛、角色 ID、技能 ID 和等级返回 0 或 1。原表为零或负数的不可学行不允许越权开放。战斗端先收集旧集合之外的记录，后统一插入，因此原先相同 ID 的两行仍按源顺序进入显示列表；剧情端维持原有排序去重。
- 战斗 ChapterCombatGrowth、剧情 PlayerEquipment::SetPlayerLevel 共用经验限幅、八属性、恢复和学习；实际初始化 InitialPlayerProgress 也用同一套一级属性及经验、恢复规则。读档恢复以已存进度为准，安装包不会批量重算旧档。只有规则调度已安装的时段才有覆盖。原有四名角色的 Stunt 列未扩充；本次不修改另行注册的队伍系统或新的种族结构。

## 扩展与存档

单项替换示例见 test_growth.py 的 alternate。任何非基础包提供上述接口，或挂接 @service/pal4.rules.growth:: 下的任意方法和阶段，都必须声明 vk.save.branch@1，且经已验证作者签名建立独立分支。即使某提供者最后未被选中，启用它也须声明。章节更换分支须冷启动。此约束针对该组服务，不代表所有历史原生 Hook 的沙箱。不得直接修改受信任官方包来代替作者扩展。

## 复验

- node 24 的类型擦除运行：python -B tools/mods/combat/test_growth.py --offline。独立按字典序求最小合格记录，覆盖同级、倒序、部分页、相等阈值和空选等，验证 177 个向量。此项不验证签名或玩家。
- 原生测试目标 pal4_game_data_role_database_tests、pal4_game_data_collection_tests、pal4_combat_event_data_processor_tests、pal4_combat_event_state_updater_tests：查表回退、重复行、经验写入、HP/MP 分项拒绝，保留无服务断言。便携目标 pal4_combat_player_model_tests 另传原版 gamedata 目录，读取真实 Role / UpgradeData / Stunt 和模型，调用初始进度与剧情升级并验证装备后 MP 及武属性。原生测试使用本地受控分派器，不替代签名包验证。
- 重签 1.4.0 并重建宿主后，运行以下命令。签名测试生成临时本地密钥，分别验证无扩展、未声明分支的提供者及 Hook 被拒绝、合法单方法替换、关停复原。仅 --profiles 输出私有可重放配置，不保存私钥。

```powershell
python -B tools/mods/combat/test_growth.py $hostExe $official --profiles "$lab/growth"
python -B tools/mods/combat/test_settlement.py $hostExe $official
python -B tools/mods/combat/test_probability.py $hostExe $official
```

- 实玩：使用同一引擎、同一合法临近升级的私有 M01/1 剧情 10600 槽、同一种子，分别冷启动 1.3.0 原配置、1.4.0 stock、1.4.0 replacement。参见 SETTLEMENT.md 中 replay.py 的独立目录命令，计划目录改用 $lab/growth/stock 与 $lab/growth/replacement。旧版与新版 stock 对比全程动作、状态、等级、技能、基础属性及回场结果；替换仅在等级大于 1 时使 MP 恢复到最大值的一半向下取整，HP、装备、升级和其他服务不变。检查剧情升级和战后升级两条路径、保存冷读及禁用后原槽未变化。未触发升级时不能宣称验证成长重建。Android 用同一已安装签名包及相同锁，按 tools/mods/ports/android_game/replay.py 和 tools/mods/library/tests/compare_battle.py 复验；运行中通过开发通道查询 {"op":"rules.stats"}，检查 pal4.rules.growth 的 calls、accepted 及 fallback/lastError。未能运行的端或未命中方法单独标注。
