# P10 · 原版数据库增量包

签名扩展声明 `requires.capabilities: ["vk.rules.database@1"]`，用独有的小写键
`resources["rules/database/example.forest"]="content/patch.json"`。无需代码入口，无需分发原始数据库。

```json
{
  "schema": 1,
  "edits": [
    {"table":"Monster","id":2501,"set":{"CA_MAX_HP":42,"MA_NAME":"Scout"}},
    {"table":"Monster","id":2798,"clone":2501,"name":"twin","set":{"MA_NAME":"Twin"}},
    {"table":"Property","id":3290,"clone":3000,"name":"leaf","set":{"PA_NAME":"叶子"}},
    {"table":"Prescription","id":8190,"clone":8000,"name":"pattern",
     "set":{"P_MAT_1":{"$ref":"example.forest:leaf"}}}
  ]
}
```

- 扩展 ID 为 `example.forest` 时，符号为 `example.forest:leaf`。数字 ID 显式分配并固定；符号仅在编译增量计划时解析，不按包顺序自动重排。可前向引用、跨包引用；跨包请另声明包依赖。仅允许已知类型对应的引用字段（`database_plan.h` 的 `finish`），普通整数仍按原版 ABI，不自动检查所有逻辑外键。
- 原表模板始终取未编辑行。主键只由 `id` 指定，不可写入 `set`。不同包可改同一行的不同字段；同一字段重复声明、插入 ID 冲突、符号冲突、整库覆盖与增量并用均拒绝，不按加载顺序决胜。重复资源键先受普通资源选择规则约束，只有最终胜出的资源参与表编辑。
- 表及字段白名单见 `game/core/mods/database_schema.inc`，按原始大小写；Monster 主键 MONSTER_ID、AiConfig 主键 AI_TYPE，其余 ID。可改 Monster、Magic、Skill、Stunt、Property、Prescription、Equip、AiConfig、AiProperty、CombatFormulaConfig。最后一个表不接受克隆。支持 uint32/有符号 32 位位模式、UTF-8 文本、有限 f32，不自动生成新的技能运算或 AI 指令。每份资源 ≤256 KiB，总计 ≤2 MiB、4096 条，额外克隆内存预算 16 MiB。
- 原库格式/实际列类型、主键和行数在读取时复核。先完成整次读库，再返回新目录；不写原 CPK。Property 同时更新展示目录和原表，战斗及装备仍走各自的原版转换器。仅注入新行不等于自动投放怪物、给玩家物品、获得配方或保证新 ID 被所有原版 UI/存档接受。推荐使用目标系统原有数值区间内的空位并在隔离档验证。
- 修改需冷启动重读库。经验改动以 `OriginalMonsterExperience()` 和 `MonsterExperienceDeltas()` 提供原值及 owner→怪物 ID→差值（新行基准为零），供结算层处理；数据库层本身不拦截其他永久性发奖与存档，不在个人档试验。

## 验证

```powershell
python -B tools/mods/ports/p10/database/fixture.py --base $official --key $key --host $cli --out $fresh
```

命令生成四个独立签名配置，逐一 apply/replay 核验锁，并测试错误字段类型和冲突时旧锁未被覆盖。单测源码 `game/tests/mods/database_rules_tests.cpp`；可选编译定义 `PAL4_DATABASE_ORIGINAL_TEST`，链接原数据库读取器并以 gamedata 目录为唯一参数，验证真实库新增行、配方、属性目录和卸载恢复。使用 `schema.py <只读原版Pal4db.db>` 在标准输出复核表头和 ID 占用区间，不产生数据库副本。

实机用相同隔离 M01/1 两只 2501 的输入和随机种子，分别将 `PAL4_MOD_ROOT` 指向 `$fresh/off`、`$fresh/health`、`$fresh/on` 冷启。先检查两个敌人均由 30 HP 变为 42、名字变为 P10 Scout；再核对源表每只经验 15→20，两个击败事件的增量各 +5（最终显示受分配、评级和结算规则影响）。`clones` 另附新怪 2798、物品 3290、配方 8190；没有新刷怪脚本，不把 2501 战斗计作 2798 已出场。CLI 签名和锁通过不等于游戏已实际读取。
