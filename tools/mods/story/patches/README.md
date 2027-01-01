# 剧情语义补丁与可等待操作

同一份签名包、同一套 C++ 校验/导入器用于 PC 和 Android。修改原始函数中某次服务调用，用 **story/patch/**；玩家主动启动、含跨帧等待的操作，用 **story/actions/**。都不需要重编玩家或复制 CSB。基础包声明的具名 AS 节点仍走 [story/replacement](../ROOT_RULES.md)。

## 一个参数补丁

[classic.xuliang](classic.xuliang/mod.json) 的 2.0.0 是内容示例，不是原作者签名。先移除旧的 1.0.0 私有整包，不可与同名 CSB 的 VFS/流覆盖共用。包内唯一资源是 [patch.json](classic.xuliang/content/patch.json)：

~~~json
{"format":1,"edits":[
  {"module":"M19","entry":"func2001","op":"giAddCombatMonster","occurrence":0,
   "count":1,"expected":[2573,1],"args":[2726,1]}
]}
~~~

- 每个包用自己唯一的资源键，如 `story/patch/classic_xuliang`。同一个资源键先由原有 profile 选胜；不同键中的补丁再合并。无需基础包逐个预注册地图、事件或函数。
- 锚是模块名（ASCII 大小写折叠）、唯一的非成员函数名、游戏服务名和函数内第几次调用（从 0 起，按字节码顺序，不是实际走过的分支次数）。count 为函数中该服务的总调用次数，expected/args 按源码参数顺序。使用完整旧值；未改的参数表示不占用这个位置。同参同新值可合并，非重叠参数可合并，旧基线不一致或同参异值在锁验证时报告冲突和双方来源。不要用排序解决冲突；先停用其中一个，或将两份文档做成同资源键并在 profile 选择胜者。
- 签名校验和合并不要求管理器拥有游戏。玩家安装冷栈映射前从本机 script.cpk 预检所有目标，再在每次实际模块导入时复验。不存在、重载、次数或旧值漂移、动态表达式、跳入参数区、索引跳转、与基础节点改写不一致、被手写根遮住都失败，不发布部分结果。只锚定声明的局部语义，不要求不相关的整个 CPK 哈希相同；若上游只改了剧情条件而锚点未变，仍需作者复测分支。切换剧情资源需要重开章节，禁用后重新从原包加载。
- 当前支持服务目录中签名唯一、返回 void 的独立常量调用（int、bool、float、double、string &in）。按位校验数值，隐式零不能改写；文本要求 CP936 可往返，改写使用单独新字串，不覆盖共享字符串。单份 ≤64 KiB、≤128 条；总计 ≤512 条，补丁加操作文档共 ≤1 MiB。既不是任意指令拼接，也不是给 MOD 提供直接向主档发钱、改技能/物品、改正式成员或解锁的接口。此类奖励请走有所有者的扩展账本。正常原版事件与战斗产生的进度仍由原游戏负责。

本地数字常量草稿示例。工具只读提取出的玩家文件，目标限无参 void 入口；最终以原生导入校验为准。不要将游戏私有文件放进项目：

~~~powershell
$p='tools/mods/story/patches'
python -B "$p/anchor.py" "$private/M19.csb" func2001 giAddCombatMonster '[2726,1]'
python -B "$p/anchor.py" "$private/M01.csb" func2003 giWait '[0.2]' --occurrence 0
python -B "$p/anchor.py" "$private/Q01.csb" func2002 giWait '[0.75]'
python -B tools/mods/build.py "$p/classic.xuliang" "$private/classic.xuliang.p4mod" --host $hostCli --key "$private/dev.pem"
~~~

[demo.pacing](demo.pacing/content/patch.json) 同时改 M01 和 Q01 的第一个等待。原版的条件、发奖和后续等待不变，原始 CSB 导入与结构化 AS 根读取同一个候选图。

## 操作序列

[demo.duel.action](demo.duel.action) 用真实 UI 按钮调用同包 TS。start、cancel 须为该所有者已发布的 ui.actions ^1.0.0 方法；返回 0 表示否决，非零才触发。receipt 须为 story.actions ^1.0.0 的已发布方法。三者均为现有 i32→i32 ABI，可换为 Wasm 导出。这个协议的入口是经宿主验证的 UI 操作回执，不是调用一个同名普通函数就能伪造引擎事件。

- 每章一个队列槽，最多 32 个动作文档，每个 1–32 步，重复启动不重入。等待场景控制开放、脚本栈空闲、没有原有章节入口交接时才发下一步。每步只发一次；跨帧靠脚本上下文 ID 或本次战斗提交序号认领回执，不根据画面或耗时猜胜负。
- wait 的 seconds 范围 0.001–3600，使用游戏脚本 giWait，不是墙钟。dialogue 的 text 为单行 UTF-8，可选 voice 标识，复用游戏 giTalk 的原生挂起、语音及操作回执。battle 传 world 和正整数 monster；省略 party 沿用现有阵形，或显式给出 1–4 个不重复的原版角色 1001–1004。该字段是现有战斗阵形接口，不接受自定义角色字符串。真实资源是否存在由玩家本地游戏数据决定。
- 战斗使用隔离命令队列，借用真实已注册的 Combat 宿主，不改主队员名册；返回后先恢复原阵形再继续。1 胜利/全部完成，0 失败，2 逃跑或脚本结束，−1 取消，−2 宿主错误。非胜利不执行后续步骤。取消计时会提前解除自己的等待，已交给引擎的对话、战斗等其原生回执后再终止后续步骤，不能强杀真实战斗或撤销已发生的原版结果。章节销毁只清场，换代不向新脚本重放旧回执。序列是章内跨帧续跑，不保存原生栈，也不保证退出后重入；持久剧情锚仍用 [S4](../ENTRY.md)。
- `story/actions/duel` 示例会等待 2 秒、对白、临时 1002 挑战 2501、胜利后恢复并再次对白；TS 仅保存最后一次结果，不写存档。只有显式自动化测试输入和种子同时开启时，PAL4_TEST_STORY_ACTION 才可按资源键代按按钮。

## 复验

1. 使用与当前游戏配套的 pal4.base 目录（含 library、trust.json），将测试配置保存到全新库外目录。fixture.py 只复制已签名基础包；其它示例、负例用本地开发密钥。不要分发私钥、第三方游戏文件或测试档。

~~~powershell
python -B "$p/fixture.py" --host $hostCli --key "$private/dev.pem" --base $official --output "$private/packs"
python -B "$p/verify.py" --mode all --packages "$private/packs" --host $hostCli --exe $vk --data $gamedata --slot $m01_10600 --output "$private/runs" --timeout 240
~~~

2. 可拆分运行：guest 只验签名包回执（不会启动游戏）；plan 用更新后的 CLI 拒绝争用同一怪物参数；replay 运行玩家 --replay-story-rules，核对多包合并、原生 CSB 与 AS 的 M01/Q01 全部分支、错旧值拒绝和停用还原，游戏服务由记录器应答。cancel 与 battle 才是实际玩家 M01/1 私有档回归，要求可用 4K 自动测试屏幕，沿用 voyage 的显示器枚举和隔离根，按真实等待/回执、战斗与阵形还原日志判定；不会把脚本回放视作实战。
3. 跨平台原生单测源 game/tests/mods/story_patch_tests.cpp 与 game/app/mods/story_patch.cpp，依赖 pal4_portable_csb 和 nlohmann/json.hpp。执行参数依次为 M19.csb、M01.csb、Q01.csb、此样例目录。调用同一个 CsbExecution，对照 M19 的真实 216 次服务、36 条对白、161200 防重入及合并后参数。场景名 M19B、槽 2 仅用于局部替换/字符串隔离测试，服务由记录器确认，不能视为现实中存在对应场景或已赢得战斗。
