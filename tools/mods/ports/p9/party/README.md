# 持久队伍和行商驿站（P9）

`fixture.py` 是独立扩展包 `demo.caravan` 的完整作者源码。它生成 JSON 与 TypeScript，沿用正式构建、签名、锁定和验签流程。角色“岭舟”和“青箬”分别引用游戏提供的 101、103 模型；包内没有模型、私钥或玩家存档。它不替换基础包、原版商店、角色四槽，也不把扩展金钱、装备或技能写回原版背包。

## 在已有包中使用

在清单的 `requires.capabilities` 中加入 `vk.party.persist@1`，若有市场再加 `vk.party.market@1`。按[角色文档](../../../party.md)注册 `party/<唯一键>`，原有 `schema:1` 不变：

```json
{
  "schema": 1, "persist": 1,
  "characters": [
    {"id":"rook","name":"岭舟","model":"101","hp":90,"maxHp":110,"attack":26,"defense":14,"speed":16},
    {"id":"medic","name":"青箬","model":"103","hp":92,"attack":21,"defense":13,"speed":15}
  ],
  "members":["rook"],
  "gear":{"frostbow":{"attack":15,"speed":5,"skills":["frost"]}},
  "market":[
    {"id":"herb","name":"灵茶","kind":"restore","hp":20,"price":12,"stock":2,
     "schedule":[{"from":61002,"price":8,"stock":4}]},
    {"id":"bow","name":"霜弦弓","kind":"gear","item":"frostbow","slot":"weapon","price":40,"stock":1},
    {"id":"manual","name":"烟雨诀","kind":"skill","skill":"rain","price":15,"stock":1},
    {"id":"guide","name":"青箬","kind":"recruit","character":"medic","price":50,"stock":1}
  ],
  "actions":[{"event":"ui","handler":"buyBow","result":1,
    "commands":[{"op":"trade","request":{"op":"buy","sku":"bow","price":40,"ticket":"bow.first"}}]}]
}
```

同包必须声明 `ui.actions` 的 `buyBow(i32)->i32` 方法并用 `ui/panels/*` 的按钮触发。TS 或 Wasm 的返回值选择同包规则；每条交易绑定只放一条 `trade`，避免把可持久化操作和普通批量命令拆成半笔交易。示例生成的 14 个面板按钮及 TS 代码见 `contents()`。交易的 `request` 有以下形式：

| 操作 | 参数与限制 |
|---|---|
| `list` | 无参数。返回当前剧情、余额、名册、含装备投影的属性和货架；按钮给出本包库存和可用金额提示。 |
| `buy` | `sku,price[,quantity]`；报价为单价，数量默认 1。检查实际剧情价、累计库存、共享投影余额及其他活动已预留的金额。招募成功立即入队。 |
| `use` | `id,sku`；在队角色恢复 HP/MP 或永久学会私有技能；满值或已会时拒绝，不消耗。 |
| `equip` / `unequip` | 前者 `id,sku`，后者 `id,slot`；同一件不能重复装备。替换或卸下市场装备后重新可用。 |
| `leave` / `join` / `move` | `id`，移动另需从 0 开始的 `position`。离队不失去角色记录；未招募的付费成员不能直接归队。 |

- `persist:1` 按包而非模型或资源文件生效；每份含市场的文件都要显式写它。市场只操作本包角色和货品；装备须引用同包已声明的 `gear`。同一招募角色只允许一个商品且终身库存为 1。
- `storyMin/storyMax` 是闭区间，超出时库存为 0。`schedule` 最多 64 段，`from` 严格递增，最后一个已到达的节点决定单价和总供货上限。可买数为总供货减去该存档累计购买数；消费不会刷新库存。每文档最多 128 项，每包最多 256 项，单价和单次合计 1–500000，库存及购买量 1–9999。
- 写操作可带 `ticket`（同包稳定标识，不带冒号）。同一笔原样重试不再改变存档；同票不同内容拒绝。允许重复点击购买时省略它，宿主为每次成功点击产生独立票据。每个私有队伍记录最多 4096 条，角色和票据 JSON 合计最多 1 MiB；达到限额拒绝新交易，不清空历史记录。

## 结算和存档边界

1. 结构为 `P4LAY001 → 包 ID + 签名作者 → P4REC001 / party:default → party.1 / P4PTY001`。保存原始 HP/MP、已学技能、装备 ID、队列顺位、穿戴凭据、交易请求及配对的 P4L2 扣款记录。基础属性和装备附加技能用当前已验签定义重算。与同包其他命名空间并存；禁用时原字节保留、扣款不投影；重启或换档由该档重新挂载。签名不符、未知版本、数据不一致或投影余额不足时暂停相应层，不覆盖待恢复的数据。保持原 ID 和 SKU 是兼容更新的前提。
2. `PartyRequest(owner,request)` 使用游戏线程已绑定的宿主；`PartyCatalog()` 为只读查询。购买、使用、换装、招募、编队使用候选队伍和候选账本，在可安全保存的自由行动帧经原生 `CaptureChapterAnchor` 及恢复分支发布后才生效。没有正常世界、处在剧情或战斗中、写盘失败等场合拒绝交易。内存失败回滚不补偿作者脚本的外部副作用。
3. 战斗宿主用 `ActiveParty().battle()` 领快照，结果确认后用 `SettleParty(snapshot[,onVictory])` 一次提交，只可改 HP/MP。过期、越界、回调异常或私有层提交失败还原原队伍；回调如要拒绝须抛异常。该路径及普通队伍动作写入当前章内存层，在后续正常存档或恢复检查点发布；不是战斗中强制落盘。可选 `combat/formation.guests` 选择在队访客，单纯填写技能 ID 不会生成原生技能脚本。
4. 即时交易保存的是 `.resume/save/0.dat`，不是覆盖读入的编号槽。要保留独立分支请在可存档的场景使用普通“系统 → 存档”。原版主线和合法奖励进入常规档；私有进度只附于分层档。换档时均从对应存档和当前已签默认定义重建，不按进程或玩家姓名复用交易。

## 复验

以下命令的输出目录必须在工作树外且不存在，密钥和原始档由调用者提供。使用支持 P9 的 CLI/玩家以及项目既有 TypeScript 工具链。不要拿发布版或个人存档根直接试写。

```powershell
$p='tools/mods/ports/p9/party'
python -B "$p/fixture.py" --base $base --host $cli --key $key --out "$out/caravan" --capabilities --formation
python -B "$p/verify.py" --exe $exe --data $data --profile "$out/caravan" --slot $wine --out "$out/recovery"
python -B "$p/verify.py" --exe $exe --data $data --profile "$out/caravan" --slot $town --system-scene Q04/CN11 --out "$out/slots"
python -B "$p/verify.py" --audit "$out/slots/save1/private/save/1.dat" "$out/slots/save2/private/save/2.dat"
```

- `$wine` 是 M10/1 剧情 61002、至少 113 文的未装本扩展的私有基线；`$town` 是允许系统存档、至少 50 文的 Q04/CN11 空闲档。两条回放都通过 `voyage.launch` 每次重新枚举显示器、使用 3840×2160 测试策略、隔离玩家根，真实调用签名 UI 服务，不合成 DAT、不模拟折扣；未测试鼠标/触摸命中。
- 第一条回放检查错误报价、未付费归队、重复票、消费、技能、装备、招募、换序、113 文私有扣款、重启/停用/新档/重挂。第二条通过原版系统菜单对两份相同初始档分别存入 1、2 槽，核对 DAT 与 PNG、40/50 文各自账单和两次独立冷读，非同进程换档。仅审计 `--audit` 不启动游戏，也可用于手机取回的分层档。
- **手机同进程换档补测**：在隔离试玩配置启用包。进入空闲城镇，右上角 `[ MOD UI + ]` 展开（已显示时不必点），查看货架，买弓、装备，收起后正常另存 A。重新读最初城镇档，仅招募青箬、排首位并另存 B，不退出程序轮流读取 A/B/A。A 货架余额少 40、弓已售出、青箬未招募；B 少 50、青箬已招募、弓仍有 1 件。重复点已购买的固定票据不再扣费。正常过图后再存 C、冷启动，确认 C 保留该档进度。停用包时读 A 仍可正常游戏；用同签名包重新启用再读 A 恢复。
