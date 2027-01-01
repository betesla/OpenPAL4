# 独立物品、私有配方与开战用药（P10.3）

这是给作者的玩法接口，不是给原版数据库加行。`party/<唯一键>` 仍用 `schema:1, persist:1`，清单要求 `vk.party.persist@1`、`vk.party.market@1` 和 `vk.party.content@1`。[P9 行商](../../p9/party/README.md)的市场与角色命令不需要改写。新内容不占原 DAT 的角色、武器、物品数字编号，不替换原版装备栏。

## 最小声明

```json
{
  "schema": 1,
  "persist": 1,
  "gear": { "cloud": { "attack": 23, "defense": 11, "speed": 6 } },
  "content": {
    "items": [
      { "id": "ore", "name": "赤铜", "kind": "material", "price": 5, "stock": 16, "sell": 3 },
      { "id": "sabre", "name": "流云刃", "kind": "gear", "slot": "weapon", "item": "cloud", "sell": 9 },
      { "id": "tea", "name": "醒神露", "kind": "battle", "attack": 90, "defense": 25, "speed": 5, "sell": 3 }
    ],
    "recipes": [
      { "id": "blade", "name": "铸刃", "inputs": { "ore": 2 }, "outputs": { "sabre": 1 } },
      { "id": "brew", "name": "炼露", "inputs": { "ore": 1 }, "outputs": { "tea": 1 } }
    ]
  },
  "actions": [
    { "event": "ui", "handler": "forgeBlade", "result": 1,
      "commands": [{ "op": "trade", "request": { "op": "craft", "recipe": "blade", "ticket": "blade.first" } }] }
  ]
}
```

- `id` 为本包局部 SKU，和该包的旧 `market` 共享唯一键。不同包可以同时有 `ore`，返回目录以 `owner:ore` 区分。物品可以只由配方或私有奖励产出：省略 `price/stock` 即不可购买，省略 `sell` 即不可出售。可购买品继续支持剧情供货和累计库存，卖回不补货。另支持 P9 的 `restore`、`skill`。
- 配方可用局部或本包全限定物品键。一次输入和输出各 1–32 项，数量 1–9999；不允许输入输出共用同一 SKU。每文档最多各 128 项物品、导入、配方，每包最多 256 个货品和 256 条配方，单种持有上限 9999（包含已装备与预留）。结算一次校验所有材料、数量、容量与票据，失败不部分扣料。
- 支持外包材料库：供应方材料设 `"shared":true`，消费方在 `requires.packages` 声明依赖，并把上面本地矿料替换为 `content.imports:[{"from":"demo.copper:ore","id":"ore","author":"供应方验签公钥"}]`。导入只复制被明确导出的材料定义，在消费方名下买卖、制作和存档；不动供应方的库存和余额，不允许转出口。缺包、私有材料、错签或重名拒绝挂载，不能用同名本地物品悄悄替代。完整双包示例见 [probe.py](probe.py)。

## 真实消费路径

签名 TS/Wasm `ui.actions` 方法返回命中值时，由同包 `commands:[{"op":"trade","request":...}]` 进入游戏线程。以下是 `request` 示例：

| 场景 | JSON |
|---|---|
| 购买四份 | `{"op":"buy","sku":"ore","quantity":4,"price":5,"ticket":"ore.first"}` |
| 出售一份 | `{"op":"sell","sku":"ore","price":3,"ticket":"ore.resale"}` |
| 合成 | `{"op":"craft","recipe":"brew","quantity":1}` |
| 装备、卸下 | `{"op":"equip","sku":"sabre","id":"player:1001"}`、`{"op":"unequip","slot":"weapon","id":"player:1001"}` |
| 预留、撤回 | `{"op":"prepare","sku":"tea","id":"player:1001"}`、`{"op":"unprepare","id":"player:1001"}` |

- 购买、卖出均传**单价**，宿主核对签名定义和可用量；账本内买为负、卖为正。写入成功时连同队伍层一起发布恢复分支。使用、出售、合成都不能消耗已装备或已预留的那件物品。操作票据的幂等范围仍是当前包与存档分支。
- 原版目标为 `player:1001` 至 `player:1004`。各包可独立给每个角色维护私有装备槽，战斗模型创建时叠加攻、防、速快照；不是把新武器塞进原版装备栏，不生成模型或招式。访客仍使用本包角色 ID，可获得装备附加技能。
- `battle` 型药品支持 `hp/mp/attack/defense/speed` 正值。每包每目标最多预留一件，仅由接管的 `battle/framework` 在开战时使用，纯原版战斗不消费。缺席、已倒地或效果均无变化时保留。HP/MP 不超过上限，攻防速加成仅存在于本次战斗副本。胜利经正常交接提交消费，败退、取消、策略拒绝恢复队伍检查点。战斗交接不强行在战斗中发布新的编号档，要保留结果请回场后正常保存。
- 宿主奖励调用 `party.hasItem(owner,sku)` 预检、`party.grant(owner,ticket,items)` 写候选副本。`items` 为 1–64 个局部或同包全限定 SKU 对应正整数。首次成功返回 true，原样重放 false，同票改量、跨包写入或超容量抛错；必须与奖励票据一同提交并在失败时恢复快照。材料归属、已用配方、穿戴、预留、授予与交易记录同属 `party/default`，按原料、产出与实际消耗重算持有量。历史配方或导入来源不匹配时挂起记录，不按新配方追溯重铸。
- 普通玩家可在 `[ MOD UI + ]` 面板购买、铸造、出售、装备和预留，收起后进入战斗。示例 `demo.sundial` 自动执行接管战斗；它不是物品系统的硬依赖，其他接管包可替换。

## 可复验命令

```powershell
$p='tools/mods/ports/p10/content/probe.py'
python -B $p build --host $cli --base $base --key $key --supplier-key $key2 --out "$out/content"
python -B $p play --exe $exe --data $data --slot $m01 --profile "$out/content" --out "$fast/content" --compare
python -B $p audit "$fast/content/prepare/private/.resume/save/0.dat"
```

`$m01` 使用原始 M01/1、剧情 10600、持有 60 文、**云天河 1001 实际出战**的存档。示例基线为 P9 的 `roster/nativeDemo/private/save/0.dat`，SHA256 为 `4cd96e5c27d1426296156027511984abeaee573a5eb0f3e3669409f4e7760317`。同场景、同进度、同金额也可能是另一位领队单独参战；此时 1001 的预留药不会转给别人。两个输出根须为工作树外不存在的新路径。可省略 `--supplier-key` 以同一作者签不同包。构建命令生成并验签材料库、锻炉、自动战斗三个包，apply 后再 replay 锁。

实机脚本使用隐藏玩家、私有槽、独立配置和重新枚举的 4K 测试屏。先校验无料、重放、穿戴与预留锁定，检查恢复档的真实 `-20/+3` 账本、导入来源及配方凭据；冷启动后沿 M01 路线，验证原成员用药一次和战斗胜利交接。可选 `--compare` 多跑一次相同战斗，只在出战前卸下私有装备，核对真实入场攻防速相差 23/11/6。`audit` 只读此**开战前**的锻炉探针档，不改档、不启动游戏。单测 `pal4_mod_party_tests` 的 `private_content()` 另覆盖跨包签名、容量守恒、授予去重、缺席、撤回副本与重读。
