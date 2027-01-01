# P10 · 玩法创作接口（开发版）

在 P9 的同一套签名、注册、归属检查和分层 DAT 上扩展。PC 与 Android 读取同一包。默认无规则，不改原生 AI、数据库、掉落与成长。所有示例仅为验证机制的独立小包，不是任何现成作品的实现或兼容层。编辑器提示见 [gameplay.d.ts](gameplay.d.ts)，能力名称写入清单的 `requires.capabilities` 数组。没有运行时 Node 或平台特定的脚本插件。

|入口|用途|
|---|---|
|[rules/database/](database/README.md) · `vk.rules.database@1`|按表、行、字段组合；从原始行克隆，显式新 ID 与限定名引用；不打包原库。|
|[battle/framework](battle/README.md) · `vk.battle.snapshot@1`、`vk.battle.effects@1`|TS/Wasm 读取单位、目标、时序和状态；只提交本回合的动作，原生宿主检查合法性；独立技能、状态、驱散。|
|[party/](content/README.md) · `vk.party.content@1`|私有物品与材料库、配方、交易、原角色战斗装备与用药。|
|[rules/world/](world/README.md) · `vk.world.spawns@1`|按地图与原模板生成独立遭遇，条件显隐、死亡冷却和跨读档复生。|
|`rules/rewards/` · `vk.battle.rewards@1`、`vk.growth.layers@1`|原生及接管战斗的胜利收据，金钱、经验、消耗品和成长投影。|

## P10.5 · 定义结算

每个包用唯一资源键，如 `rules/rewards/my.pack`。一个所有者一份策略，最多 64 位所有者。文件 ≤16 KiB。固定奖励与脚本二选一：

```json
{"schema":1,"mode":"managed","minRating":2,"maxTurns":16,"priority":10,
 "grant":{"experience":4,"money":2,"items":{"seed":1}}}
```

条件可以省略。`mode` 默认 any，另可选 native、managed；`enemy` 是当前遭遇中的怪物数字 ID；`maxRank` 是原生档位上界（0 最佳），`minRating` 是接管胜利评价下界（1–4）。原生战斗没有接管评价和回合数，分别传 0。临时挑战保留原先的不发基础奖规则，仍可获得私有奖。

将 `grant` 换成 `"handler":"prize"`，在同包声明：

```json
{"provides":{"battle.rewards":{"version":"1.0.0","multi":true,
  "methods":["identity"],"structured":{"prize":{"input":"json","output":"json"}}}}}
```

```ts
function init(): number { return 0; }
function identity(n: number): number { return n; }
function prize(ctx: any): any {
    if (ctx.temporary) return {};
    const fast = ctx.mode === "managed" && ctx.turns < 8;
    return {experiencePct: fast ? 130 : 110, money: ctx.drops.length};
}
```

脚本收到 `Prize` 快照，输出 `Grant`，不接受目标包 ID、任意事件、地址或主档写入。`experience` 是每位原生参战角色的经验增量（±1000 万），`money` 是额外金额（0–1000 万）；百分比按 100 为原值，经验 0–1000，金钱 100–1000。物品 ≤32 类、各 1–99 件，必须在同签名包的持久 `party.content` 中声明或显式导入。额外抽奖算法可在脚本里实现，普通掉落仍由游戏处理。拒绝无效结果时丢弃**整个私有奖励批次**，不阻塞基础胜利，不重复结算。

## P10.6 · 组合与存档

- 以战斗为单位，每个贡献包将相同的基础输入和自己的变换存入 `awards/default`；物品与 `party/default` 同一候选提交。按所有者签名与兼容基线加载，关闭的包保留字节，不重新执行脚本。重新启用使用既有收据，绝不再发一次奖。正常手动或恢复保存时才写盘。
- 首先累加所有固定值（包含增量表中击败怪物的经验差）；负值截到 0。然后按 priority 从小到大，同优先级按包 ID 顺序逐次乘百分比并向下取整。这不是拿存档结果减一个常数。例：基础战斗 +30，A 加 32，B 乘 160%，合计 +99；停 A 后 +48，停 B 后 +62，都停后 +30。
- 原生四槽及主库存只保存实际基础结算。扩展背包显示玩法等级、经验和可用金额，投影按原升级表计算后续战斗中的武、防、速，行商使用含增量的余额；不会替原角色永久学习原生招式。可用余额不足时原有私有交易按规则挂起。单包最多 16384 场，合计最多 65536 条，仍受分层 DAT 原有容量限制。
- 这里不承诺对任意原生函数替换、整库 VFS、未经过奖励契约的数值修改进行逆向推断。新增原生数字 ID 不等于私有库存 ID。需要可拔插收益时使用以上接口；成套改动原版剧情/永久进度时使用独立进度分支。接管技能与战斗状态不等于注册任意原生动作、菜单或 3D 演出。

## P10.7 · 验收原则

先封存两端引擎、宿主、SDK、绑定和插桩目录。之后用独立密钥签入探针，验收多包同表组合、坏类型/冲突保留旧锁、两种 AI 与异常回滚、装备对照、真实遭遇、一次结算、冷存档重挂。游戏进程必须使用私有配置和原始槽副本。设备 CLI 与游戏现场分开举证。具体流程见源码中的 `tools/mods/ports/p10/VERIFY.md`。
