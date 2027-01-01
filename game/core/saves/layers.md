# 分层读档、卸载与兼容分支

编号 DAT 的 base 始终来自玩家的原版场景、队伍、任务和库存。扩展剧情在影子房间使用临时队伍，交易只提交差量，绝不把投影余额、攻击加成或虚拟物品反写入该原版快照。加载时只使用该 DAT 自己的层，不查找其他槽来拼进度。

- `MountLayers` 在解析业务负载之前按世界、作者、版本、基线和依赖闭包判定是否挂载。循环依赖或缺失地图使依赖它的任务一起挂起。未识别的负载仅由容器做长度、完整性检查；重存和自动恢复保留原字节。写入者不能靠提交空依赖列表覆盖挂起的任务。
- `ChapterExtensions` 使用当前角色与任务所在的原版地图作为恢复位置。旧剧情只能在原触发点和队伍吻合时恢复。已完成任务离开原章节后，只有历史节点能按原规格复核、且账本唯一奖励与当前签名规则一致，才继续显示奖励。不会因此恢复旧领队、回滚当前进度或再发一次奖励。
- 同一签名包可同时声明剧情检查点、账户、商店和衣柜。运行中切换 `actor/outfit`、`economy/offer` 会撤销上一代面板确认、攻击和对应账本投影，再按当前余额计算。动态地图、任务、底层商店等仍受 `chapter.restart` 约束。更新签名不匹配或余额不足时，旧交易不投影，保留在原层。
- 手动保存和自动恢复在覆盖旧槽前都会校验分层 DAT。首度覆盖原版 DAT、改变世界/谱系/锁、移除层或改变层结构，以及从非直接父快照手动覆盖时，会把旧 DAT 逐字节复核后留在同级 `.pal4-branches/`，文件名只取宿主槽号、CRC32 和长度。已有同名文件只有字节相同才能复用；拒绝链接和不一致内容。该目录不占菜单槽，也不随单代 `.previous` 轮换。恢复时将需要的 DAT 导入新槽；旧版 DAT 的外置 PNG 和旧版恢复的独立 RNG 文件不在此分支中。分层 DAT 自带预览/恢复信息时一并保留。当前没有自动删除旧分支的策略。

## P7.2 记录目录、迁移与交易

系统读档、退菜单和结束游戏时，在旧场景销毁前停止演出、释放待确认交易，重新构造章节扩展并清除恢复游标。不能用旧脚本栈的地址识别新会话，分配器可能复用地址。自动恢复只允许直接子快照、逐字节相同的重复发布、或同一会话中经路径、快照及存档校验和核对的连续同父快照正常轮换。读回同一旧手动槽再玩时，即使谱系和 MOD 锁相同，也会在覆盖前保留原恢复头。如果暂存后中断且磁盘内容与预期不符，下一次按分支保留。

外层仍为 `P4LAY001`，包 ID 和签名作者共同确定所有权。新写入的多记录负载基线为 `pal4.records:1`，内容 `P4REC001`，内部以 **命名空间 + 实例** 区分记录，分别保留基线、schemaVersion、依赖、字节和 CRC32；每个作者包最多 256 条，合计不超过 8 MiB。未知记录不解析业务语义、不反序列化执行代码。现有接入：

| 资源 | 命名空间 | 说明 |
| --- | --- | --- |
| `story/nodes/*` | checkpoint | 原有节点键仍为内部索引；仅一个旧式检查点目录时兼容旧验收工具 |
| `story/entry` | story | 剧情锚点、挑战奖励 |
| `economy/venue/<本包 ID>` | wallet | 场景消费，schema 2；声明仍为 `{"schema":1,"maxDebit":500}` |
| `economy/offer` | offer | 单次购买，和 wallet、story 奖励共同投影到扩展背包 |
| `economy/replacement` | shop | 商店规则和任务奖励，按其商店独立投影 |
| `actor/outfit` | wardrobe | 外观策略 |
| `party/*` | party/default | 签名角色、交易、材料与配方、装备、预留消耗品和发放票据 |
| `rules/rewards/*`、怪物经验变更 | awards/default | 按战斗票据保存共同的基础输入和本包的变换，挂回只重算，不重发 |
| `rules/world/*` | spawns/default | 按本包实例 ID 保存 UTC 毫秒复生时间，未挂载时不生成实例 |

P10 的经验、金钱与私有物品用同一批候选提交；原版进度仍由基础流程结算。拔掉部分包时按剩余收据重算固定值和倍率，不改写主档。适用范围、容量上限及冷读档对照见 [玩法接口](../../../tools/mods/ports/p10/README.md) 与 [验收流程](../../../tools/mods/ports/p10/VERIFY.md)。

宿主通过 `records::Key{"task","instance-a"}` 等显式指定实例，默认实例 `default`。不信任存档或脚本自行指定作者。读取由 `records::Mount` 进入原有世界、依赖、签名与基线策略；旧单负载按基线和线格式识别，后续写入时在副本内提升为目录。旧 `venue.1` 账本需先以签名包 ID 解析 P4L2、核对全历史均为合法消费，再生成带收据计数的 `P4VEN002`；迁移失败只挂起对应记录及其依赖者，未挂载和未知数据逐字节保留。对旧分支的首次提交由分支留存机制保护，目录内部版本、基线和依赖变化也会触发留存。批量修改时将多次 `records::Put` 放入同一个 `records::Commit` 编辑回调；发布失败不替换内存中的旧副本。

场景钱包：预约不扣主档、不写磁盘，撤销或失败释放。命令可传 `{"op":"wallet.reserve","id":"song2","amount":100,"ticket":"purchase-42"}`，宿主补场景前缀；同一包内同一票据、同一业务和金额跨读档重试只确认原收据，变更业务或金额拒绝。省略票据代表玩家主动发起另一笔可重复消费。确认时校验余额、构造完整候选，带上当前其他记录和未投影的原版快照，走 `PublishRecoveryArchive` 写私有 `.resume/save/0.dat`；通过读回校验及原子替换后才切换内存。无可恢复冷栈、空间不足或发布失败不确认；不会用旧的安全场景拼接新账本。恢复选该恢复分支，主动加载历史编号档则恢复该槽自己的账本，绝不自动合并。此即刻恢复提交适用于场景钱包与扩展背包购买；底层商店及普通节点检查点仍随正常存档/恢复保存。

## 验收

最小签名包 `probe.bundle` 不含原版素材。设置项目的 `NODE_PATH` 和签名依赖后执行：

```powershell
python -B game/tests/mods/layer_bundle.py --host $cli --base $official --key $privateKey --output $newDirectory
$env:PAL4_TEST_SCENE_INPUT='{"key":"scene/checkout","clicks":[["choice",0],["choice",1],["choice",1]]}'
```

脚本检查六种资源归属，真实 CLI 激活、调用 UI 和 TypeScript 导演、验证撤销与相同票据的两次确认命令，再停用；`commands.json` 仅为脚本回执，**不是**扣款证据。私有玩家回归使用其 `profile.json` 和 `lock.json`、M01/1 剧情 10600 及上述自动输入。第一次启动应只见一次 `venue commit`，`.resume/save/0.dat` 验 `--owner probe.bundle --require wallet --require wardrobe --receipts 1 --debit 10`。恢复同分支再次执行不应再扣；额外启用 `PAL4_TEST_BUY_OFFER=1` 可验证同包 offer；用 P5 路线进入 func2003 并在独立私有目录设置 `PAL4_TEST_STORY_ANCHOR`，可对 21.dat 再验 `--require checkpoint`。测试后清除环境变量。不要用玩家存档或共享恢复根做回归。

- `pal4_layer_archive_tests`、`pal4_layer_trade_tests`：依赖缺失、循环、错误写入、备份滚动、账本移除/重挂和真实商店扣款隔离；同包多实例、旧版迁移、发布异常、冷恢复重放与回退。`RecoveryForks` 测同父连续写入、旧槽重玩、再轮换、暂存后放弃和直接子快照。中断用例在发布边界注入异常或放弃替换，非实机杀进程。
- 玩家读档回归：用原始未购槽启动，支付后不覆盖编号槽，在游戏「系统」内再次读取原槽（不要重启进程）；扩展背包应恢复未购、未扣状态。重买后两次进后台，检查 `.resume/save/.pal4-branches` 中仍有第一次付款的完整 DAT，且最新分支只有新槽的记录。
- `python -B game/tests/mods/layer_receipts.py <私有根>/.resume/save/0.dat --owner <包ID> --require wallet --require checkpoint --receipts 1 --debit 100`：独立校验包目录、检查点存在性及实际账目，按实际场景修改断言，不带参数限制时仅打印清单。设备实测另需在确认时终止进程、由系统恢复同一分支，重放同一票据并比对收据数量和金额；不应以“读取另一个旧槽”冒充恢复。
- `pal4_layer_story_tests tools/mods/story/demo.trial/content/entry.story <gamedata>/script.cpk`：缺地图挂起与重新挂载，实际 M01 事件续行。
- `pal4_layer_snapshot_tests <gamedata> <原始目录> <新私有目录>`：原始目录应含未分层 M01 的 save/0.dat。用真实序列化器重存及重载两个兼容分支，检查原版钱、队伍、任务和未知二进制负载。
- `python -B game/tests/mods/layer_hot.py --exe <VK> --data <gamedata> --slot <上述私有目录>/save/9.dat --packages <签名剧情套件> --output <另一个新目录>`：单进程隐藏预览，通过实际 Ctrl+B 购买，切换 return/mobile/base 并验证剧情热换被拒绝。剧情套件由 tools/mods/story/prepare.py 生成。需 4K 测试屏；只操作私有进度副本。冷重启与跨端往返可继续用 tools/mods/story/verify.py。
