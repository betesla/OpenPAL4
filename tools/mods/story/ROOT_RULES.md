# S8 剧情冷入口映射

若要在**未预登记**的脚本里按服务名和原始参数修改节点，或让多个包分别修改同一调用的不同参数，请使用 [story/patch 与 story/actions](patches/README.md)。下文的单一 `story/replacement` 是已命名基础节点的既有协议，仍然可用。

这里有两种不同的迁移单位。**模块**保留玩家本地 CSB 的函数、跳转、全局状态和字符串，按签名选择需要改写的服务参数。**冷入口**可将指定的原版函数转为 AngelScript，由同一个脚本栈调度。二者都不把程序计数器或 VM 栈写进存档。原版素材、对白与脚本不随包分发。

## 编辑与加载

1. 基础包资源 `story/rules` 来自 [story.json](../combat/pal4.base/content/story.json)。`module + entry` 对应原始无参函数；`nodes[].id` 是补丁目标，不依赖 VM 中的指令地址。带 `import: "csb"` 的入口按 `from` 和 `op` 校验原始服务顺序，并导入参数。基础包作者可另给 `args` 或插入有名操作。必须以一个 `return` 结束。
2. 第三方样例 [demo.direction](demo.direction/content/direction.json) 通过 `story/replacement` 点名替换进场淡入、对照用镜头和等待时间。服务名不能来自扩展字符串；只有镜头、淡入淡出和计时参数可改。改写基础进度、发钱、重复或不存在的目标会被拒绝。扩展自己的奖励仍使用 S4 层账本。
3. 与 [S4 打包器](prepare.py) 相同，使用 `tools/mods/build.py` 分别签名基础包和该目录，安装至同一库，信任各自公钥。对比只启用 `pal4.base` 与额外启用 `demo.direction` 的两个配置。不需要把游戏档案复制进包。
4. 宿主在创建或更换 ScriptStack、切换代后，在冷栈调用 `InstallStoryRules(stack, scriptArchive)`。路径由宿主传入，不从包或存档读取。正在运行或等待时返回 false，调用者在冷栈重试。缺少映射资源时保留原入口。装载或编译异常时不替换上一套映射。一个完整视图以签名锁、代号及两个内容摘要标识。

## 模块和结构化入口

旧版 format 1 不必增字段。新基础包的 `moduleImport: {format:"csb-2.2",scope:"*",bindings:[...]}` 适用于脚本栈加载的所有 CSB 模块，包括设置策略前已加载的模块。每次从未改写的源模块构造候选，已运行的初始化器不再执行。未选中的模块与代码仍交给现有 CSB VM；这不是将所有章节反编译成 AS。选择器按加载模块名（ASCII 不分大小写）和函数名匹配；另起名字的计时器副本不会猜测归属。

例如基础包为 Q01 的第一条等待声明：

```json
{"module":"Q01","entry":"func2002","id":"openingWait","op":"giWait","occurrence":0,"expected":[1.0]}
```

扩展可在已有 `story/replacement` 的 `edits` 数组中追加：

```json
{"module":"Q01","entry":"func2002","node":"openingWait","args":[0.75]}
```

`occurrence` 是该服务在函数指令流中的零基序号，不是执行次数。只支持独立语句中的直接标量常量，按原类型逐位比对 `expected`。缺少目标、重载歧义、重复选择器、类型不符、跳进参数段、隐式零需要增加操作数等情况都拒绝。可授权的表现操作为 giWait、giCameraSetMode、giCameraCtrlDist、giFlashOutBlack、giFlashInBlack。模块改写对模块内部调用也生效，停用后从原始指令恢复。

`roots` 内的 `{"module":"Q01","entry":"func2002","import":"structured"}` 从同一模块候选生成 AS。它支持无参 void 函数、明确语句边界、常量服务调用、原始字符串临时量、服务整数返回值、局部整数和 global_mvar 的等值/不等值前向分支、进度赋值和末尾返回。未知结构不跳过，不支持的根须留在 CSB 执行。加载时复核生成的控制流，运行时再由当前模块字符串表及其解码器取文本。与 `import:"csb"` 的显式 nodes 不混用。

## 回放和诊断

`ReplayStoryRules(scriptArchive)` 使用隔离脚本栈和记录型服务；不会把镜头、物品或进度写到游戏中。它对照原始 CSB / 自编 AS、仅基础映射、实际激活映射。检查 JSON 的 `baselineEqual`、`changed` 以及各组 `calls`、`waits`、`reward`、`story` 和 `returned`。只启用基础包应无差异；示例扩展改变表现参数，但不能重复奖励。原始进场的八个服务由真实 CSB 调度，镜头和淡入淡出的完成由回放宿主提供；独立对照的计时由真实 ScriptStack 递减。回放还覆盖 S4 gate 阻塞及交还、过期令牌、失败候选不覆盖前代。

Windows VK 的 MOD 构建可直接调用（无需打开窗口）：

```powershell
$env:PAL4_MOD_ROOT = '<已签名并信任的配置根>'
& '<pal4-windows-vulkan.exe>' --replay-story-rules '<玩家本地 gamedata 目录>'
```

新版基础包应额外输出 `segments`。Q01.func2002 覆盖未触发及三个问卷查询的八种答复，核对物品、装备、过图和 10300 进度；M01.func2003 覆盖未触发及 10600→10601，含立即模式、镜头和等待。每条路径用真实 CSB、基础映射 AS、所选模块 CSB、所选映射 AS 分别运行；比较完整服务流、每一步的进度、令牌、等待及返回。报告不输出原版对白。isolatedEdit 是隔离构造的测试扩展，验证 1→0.75 秒与陈旧锚点拒绝，不代表用户安装了扩展。`pal4_trial / Reward` 仍是自编 AS 对照，不是原版事件。服务端回执和玩家答案由回放宿主提供，不表示实机播片、镜头渲染或背包写入已验收。

生产路径沿用原 `Push` / `PushPreempting`、上下文令牌、服务、`original_steps` 和暂停处理，DebugReport 的上下文保留原入口，并附 `mapped`、`root_revision`。原始模块必须仍能解析目标声明；AS 冷入口不抢占嵌套 VM 调用。
