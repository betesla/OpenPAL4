# PAL4Mods「玩法」→ VK 数据库工程

以下主流程仅指 22 个纯数据库玩法。其余 25 个条目的分类、8 个混合版本、1 个特效附加项、1 个离线攻略资料包的独立生成方法见 [EXTRA.md](EXTRA.md)。

本目录仅迁移独立玩法目录内由三份数据库构成的 **22 个发行版本**，不是普通作者目录，也不是把 RW 压缩包放进 VK。包含 21 个小型版本和核对成员后补入的《魔改 2.7》；不含 BGM、另行分发的特效/奖励插件、脚本、模型、攻略或混合素材版本。工程以原版 CPK 为基线，不附带原库或解包资产，不执行 RW 代码。原作者、版本、原始下载地址、外层 SHA-256、各成员哈希及公钥见 [sources.json](sources.json)。五个版本的签名清单写“原作者待考”，目录另有署名，故同时保留 author 和 signedAuthor。原包签名只用于来源验证，VK 需重新签名，不能冒充原作者签发。

## 生成与复核

使用 Python、cryptography 及原版 database.cpk 在私有目录中解出的三成员（原始 SHA-256 在 stock.json）。下面的目的目录必须是尚不存在的工作树外新目录。无参数自动下载的行为不存在；首次转换只按固定清单读取已核对的非音乐三库包，可断网复跑。

```powershell
$p = 'tools/mods/library/gameplays'
python -B "$p/convert.py" --stock $stock --cache $cache --out $new
python -B "$p/test_convert.py" --stock $stock --cache $cache --out $new
# 下载缓存齐全时：convert.py 再指定 --offline 和新的 --out。
# 单独签一个项目（聚合器也可遍历同一个 projects 目录）：
python -B tools/mods/build.py "$new/projects/dbqw.lxfx_hard_v34" "$new/dbqw.lxfx_hard_v34.p4mod" --key $key --host $hostExe
```

`projects/<原始ID>/mod.json` 是可编辑源码入口，`content/*.json` 只含相对原版的增量。生成根的 `sources.json` 记录每版新行数、删除与重排、内部分配编号、受损文本处理、2501 数值、移植摘要和工程相对位置。签名候选的冲突表包含其他版本；每次只开一个完整玩法，启用前冷重启，使用宿主独立进度分支。仅将扩展加入不懂分支的旧宿主不受支持。启动游戏前原作者 ZIP 已无运行依赖。

刷新上游记录时使用 `upstream.py --catalog <exp-author-catalog.json> --cache <私有目录> --out <新清单>`。固定名单之外拒绝读取；本地缓存同样重新检查大小、SHA、P-256 签名、成员列表、成员哈希、版本和签名身份。新增版本需单独审查，不能直接扩大抓取范围。ABI 头部由 `schema_v2.py <stock>` 复现。

## 协议和边界

* schema 1 不变，仍限每资源 256 KiB、合计 2 MiB、4096 条。schema 2 要求 `vk.rules.database@2` 和 `vk.save.branch@1`，扩展总上限 6 MiB、24576 条，分片 ≤256 KiB。最大实际工程 17545 条、2736588 字节；新增 Skill 表行安全上限 16384。主库与 Good 商店库分别在真实读库路径应用，商店不会抹掉怪物经验归属。未改的 combatDb 翻译不分发。
* 新版增加固定主键表 CombatPrize、Role、UpgradeData、Introduction、GameString，以及 Good。字段仍按原字段类型校验；装备加成和怪物速度保留有符号 32 位模式。文本 `{"prefixBytes":n,"append":"…"}` 引用本行原文 UTF-8 边界的前缀，不重复存储被截短的游戏原文。原作者包个别 A3A0 私用空白规范为全角空格；梦华幻斗 Introduction #10 末尾无效 C1 1C 截断，未补造漏文。纯零尾填充、编辑器枚举说明不参与战斗。
* 原键修改用 set，新键 clone 始终取未编辑模板。AiConfig、AiProperty、Skill、Stunt、Good 的 layout 仅列需要恢复的顺序和有效 ID，拒绝重复、未知 ID 或吞掉其他编辑。AI 真实匹配按 AI_TYPE、TEAM_STATE、ENEMY_STATE（game/core/characters/ai_action_target_catalog.cpp），不能按作者重复使用的 ID 吞掉不同策略；AiProperty 与 Good 保留每条记录、为重复序号分配原区间外唯一编号。Skill/Stunt 等被外部引用的重复 ID 不改引用，按原位置末值覆盖；每个非等价重复项在报告中列出，尚未对照 RW 全流程确认行为。
* 空名只在原版不存在、无技能/价格/奖级/效果/操作标志的非活动投掷物上作为保留位处理；逐表检查整数、浮点和文本引用，另对照 1–6 级奖励池 ID 与顺序。魔改 2.7 共 5 个这样的未使用占位（3282、3285、3286、3289、3294），不生成新物品，逐包在 unusedReservations 明示。出现外键、可用标志或非零奖励等级则拒绝转换；不放宽宿主 PA_NAME 校验。参见 game/core/combat/combat_reward_processor.cpp 的 AddRandomReward、ApplyRankRewards。
* DropProperty 按有序物品列表处理，允许重复，校验每个物品存在；《魔改 2.7》保留六项并经真实读库提供给 combat_tables。当前战斗评奖代码（game/core/combat/combat_reward_processor.cpp）按物品类型抽取，未确认其使用 DropProperty；不将此表数据可读称作实际掉落已匹配。技能 FUNCTION、动作、配套 RW 修复程序与整场剧情同样需额外实测。

## 实际测试口径

`test_convert.py` 复验全部上游签名、各变体实际字段/记录次序及原生 AI 权重范围。另将 `live.cpp` 按 P10 原库测试的依赖编译，参数为原版 gamedata 目录和生成根；验证正式 Reader、计划、物品与商店、新增行、布局、冲突拒绝。最后用同一初始隔离档 M01/1 的两个 2501 怪物分别冷启：原版 30 精/15 经验，龙啸飞雪困难 50/15、木神 180/7、魔改 2.7 为 72/10。单只基础经验不等于角色最终经验。离线重放不替代实机战斗、支线和存档回归。
