# VK 离线作者 SDK · 0.5.0-p11-dev（不发布）

## P17 · 独立工程和 stdio MCP

解压后用 sdk-manifest.json 的 editor 字段定位 [编辑器工具](preview/tools/mods/dev/README.md)。
不需要源码树、空壳宿主或服务器端口。preview/ 保持开发版的相对路径；配套工具及基础工程
与 tools/、samples/combat/ 逐字节一致。目录为只读模板，勿把密钥和游戏资料放进 SDK。
旧压缩包如无 editor 字段不包含此功能。

另备同次冻结的 Windows 玩家完整运行目录和 pal4_mod.exe、author/functions.json、本机游戏数据、
可复制的 M01/1（10600）冷档、Python 3.11+（Pillow、MCP Python SDK 1.x）、Node、支持 wasm32 的
Clang。可选 pal4_editor.exe 通过 studio.py 启动；单用 Codex 不需要 GUI。以下变量均为本地绝对路径：

~~~powershell
$d = "$sdk/preview/tools/mods/dev"
$env:NODE_PATH = "$sdk/vendor/node_modules"
# 只在新建作者身份时执行 keygen。私钥位于工程外，只供本地 session 使用。
node "$sdk/tools/sign.cjs" keygen $newKey
python -B "$d/session.py" --session $fresh --workspace $work --exe $exe --host $hostExe --data $data --slot $dat --key $newKey --clang $clang --surface "$freeze/author/functions.json"
# 在另一终端，或将以下命令作为 Codex 的 stdio MCP server：
python -B "$d/protocol.py" --session $fresh mcp
~~~

传尚不存在的 $work 自动初始化三个可编辑示例；已有工程在根 profile.json 指定 base、enabled，
子目录名为包 ID。先 session.inspect 取 revision/generation，再 project.read、runtime.iterate、
visual.inspect。双端实战须在 session 启动时另加 --cross-lab，按 [实验室隔离条件](preview/tools/mods/dev/crosscheck.md)
配置，客户端超时至少 3660 秒。Android 冷回放不等同于热改手机进程。仅收录开源脚本、命令文本和
路线，不附 SDK 之外的原生程序、证书、游戏数据或玩家存档。

## P11 原生规则、编队与时钟

SDK 内 `samples/library/CONTRACTS.md` 是数据增量、进度分支与战斗时钟的入口。原来的 v1 不变；v2 的额外表位于 `reference/database_schema_v2.inc`。多个版本可以同时出现在生成的 TS 和 C 绑定中。`vk.combat.lineup@1` 让已有编队切换席位与布局，`vk.presentation.advance@1` 允许作者请求普通对白确认而不替玩家作选项。测试须使用带对应能力的 host；不能混用 P10 的命令行程序和新 SDK。

## P10 玩法扩展

离线包从 [玩法入口](samples/ports/p10/README.md) 开始；附编辑器用的 gameplay.d.ts、数据库字段名与已占 ID 段 reference/database_schema.inc，以及相同策略的 TS 和无 libc Wasm 示例。源码检出时见 tools/mods/ports/p10/README.md。P9 的战斗、队伍及持久交易入口保留；跨平台用同一签名包，不链接本机库。

## P8 合同

普通作者只需一次构建签名作品，PC、Android 读取同一份包。运行 `node tools/capability_sdk.cjs HOST NEW_DIR` 从实际宿主生成 pal4.d.ts、pal4.h 和 capabilities.json；版本和预算以该表为准。`tools/build.py` 的 JSON 输出中 `data.contracts` 给出按资源、入口、字面命令推断的最低契约、原因和未声明项。加 `--declare` 才将建议写入签名前的内存副本；不会改源码或已签归档。推断不是静态证明，动态生成的命令请显式声明。`requires.capabilities` 缺失会挡住激活，`optional.capabilities` 则由 plan 报告降级。设备功能与管理器/引擎版本不是一回事，投影请求即使有 API 也可能因为预算被拒。

- 故事节点支持 before / around / after 和 typed await；战斗的 participants、initialVitals 和 settlement 只影响临时阵型和作者私有票据。checkpointSchema 和显式迁移表负责续点，不要把整包散列当作唯一兼容依据。
- 场景导演可按需接收实例与采样快照，scene.patch 更新已装入轨道和可见性租约，camera.look 绑定道具或演员，fx.emit 投影短线或爆点，hit.bind 绑定场景按钮。退出归还。句柄仅对应当前实例，不能跨场景存档。
- view/observer 和 view/modal schema 3 由本包提供 camera.provider / travel.sample 的 structured.director，版本 1.x，输入输出 json，必须返回可序列化 state。bindings 的 key、touch 是同一动作的两个入口。viewport 为可选的独立角色投影视口。pose/layer 与 outfit/slot 要匹配真实帧数和索引，不支持任意重定向。世界地图保留抵达权。
- 调试使用 capabilities.audit、trace.inspect、project.check 和 reload.plan；实际提交用 reload.apply。trace.explain 的来源声明不证明回调已执行，trace.inspect 的成功回调记录也不等于 GPU 提交或存档已落盘。

## 从源码组装

在工程根目录指定本机的 TypeScript **5.9.3** 安装目录（含 package.json、LICENSE.txt、lib/typescript.js 与 lib/lib.*.d.ts）。ZIP 的成员顺序、权限和日期固定；逐文件长度、SHA-256 与工程清单写在 `sdk-manifest.json`。只收录样例清单明确声明的文件、编译器必需文件、离线核对快照和文档，不收录私钥、游戏包、装机缓存或已编译宿主。

```powershell
python -B tools/mods/sdk/test_sdk.py
python -B tools/mods/sdk/assemble.py assemble $newZip --typescript $typescriptPackageDirectory
python -B tools/mods/sdk/assemble.py verify $newZip
Expand-Archive -LiteralPath $newZip -DestinationPath $sdk
```

校验 ZIP 结构与完整性不等于校验发行签名、许可证或目标设备可用性。仅从可信的工作区使用本开发包。

## 从解压目录制作一个包

离线作者机需预装 Python 3.12+、Node、支持 wasm32 的 Clang 及对应的 `pal4_mod` 命令行宿主。以下命令中的路径均由本机提供；输出目录和示例私钥路径取尚不存在的位置。

```powershell
$env:NODE_PATH = Join-Path $sdk 'vendor/node_modules'
node "$sdk/tools/sign.cjs" keygen $privateTestKey
python -B "$sdk/tools/build.py" "$sdk/samples/render/demo.wet" "$out/demo.wet.p4mod" --host $pal4Mod --key $privateTestKey --sdk "$out/wet-sdk"
python -B "$sdk/tools/build.py" "$sdk/samples/combat/pal4.base" "$out/pal4.base.p4mod" --host $pal4Mod --key $privateTestKey --clang $clang --sdk "$out/base-sdk"
```

只生成一次开发密钥；已有密钥时跳过第一条 Node 命令。开发演练以一个显式测试密钥签署多个样例命名空间，**不表示真实的各作者互相信任**。包内的 TS、Wasm 和资源无需按玩家设备重新构建；GLSL 保留源码，由目标设备编译。仅在解压目录内改一份项目副本，不修改原始签名库。生成的 `pal4.d.ts`、`pal4.h`、`functions.json` 对应本次工程和编译器。

| 解压后的路径 | 可编辑的内容 |
| --- | --- |
| `samples/combat`、`samples/examples` | 官方 TS + Wasm、私有 Hook、A/B 接口切换、消费者和资源。 |
| `samples/render` | S6 的 detail、wet、lighting、grade 四个局部工程，rune 的两个可降级模块和 dusk 整体前向替换。基础模板在 `samples/combat/pal4.base/content/forward.frag`。 |
| `samples/story` | S4 支线、外观和商店；S8 的 demo.direction、demo.market，分别改剧情节点和商店交易。 |
| `samples/services`、`samples/actors`、`samples/network/example` | 形成阵容与演出配置、替换物理服务及其依赖、角色旅程和虚影/聊天输入策略。 |
| `samples/world` | 灯屿基础世界和可移除日志；用 lantern.isle 作为 base，不加载 pal4.base。 |

`samples/index.json` 列出 27 个作者工程。各子目录文档中涉及完整游戏、本机开发工具或测试程序的命令需回到源码工程；自包含演练只用以下命令。脚本与 ABI 详见 `tools/compiler.md`、`tools/guest.md`、`tools/resolution.md`。

## 管理器、真实调用与交叉验证

```powershell
python -B "$sdk/selftest.py" --sdk $sdk --host $pal4Mod --clang $clang --key $privateTestKey --output $newOutput
python -B "$sdk/matrix.py" --sdk $sdk --host $pal4Mod --key $privateTestKey --samples $newOutput --output $matrixOutput --contracts $nativeTestDirectory
```

没有原生契约目录时省略 `--contracts`，未运行项记为“未测”。也可在第一条命令末尾加 `--matrix --contracts $nativeTestDirectory`，直接在 `$newOutput/matrix` 生成矩阵，不再执行第二条。串行执行，不联网、不启动游戏或可见窗口。单独重跑矩阵时使用同一把密钥及上次成功的自测输出，另指定新目录。

- `selftest.json`：分别构建、验签和安装示例。每套配置都经管理器解算后由本机 session 复现锁，逐个读取资源并与源文件散列比对。实际调用 TS/Wasm 私有函数、切换提供者、调用聊天输入和连击，驾驶独立世界点灯、战斗、到达终点并记录徽章。另验证升级、回退、关闭和卸载。session 读到 GLSL 不等于 GPU 运行，世界内存演练不等于跨进程存档。
- `matrix.json / realDiagnostics`：由真实示例触发 8 条拒绝（缺服务、重复物理提供者、缺私有目标所属包、接口与私有 Hook 错配、缺网络授权、漏排 Hook、无效着色器来源、跨世界缺前置）。拒绝后检查已发布的管理器配置未变。
- `presets`、`conflicts`：按 `reference` 下既有快照保留全部 44 个案例、三套推荐次序和八组确切成员。另建本地签名 `matrix.mNN` 资源/独占接口探针，不使用历史作者身份。推荐列表与相应真实 SDK 工程一起激活；冲突先拒绝，再逐一选择每位候选并核对真实运行锁和来源。这是 **VK 配置、能力归属和装载演练**，不是下载、执行或移植了 44 个 RW 作品，也不表示还原了原整合包玩法。
- `cross / X01…X12`：每项都有组合配置、调用和资源回执、关联的独立原生契约，以及未覆盖的实机条件。X06 不启用套接字，X07 不捏造外部图谱。设备项保持“未测”。
- `native`：可选目录应同时含 `pal4_actor_extension_tests`、`pal4_presentation_tests`、`pal4_layer_trade_tests`、`pal4_layer_archive_tests`、`pal4_scene_inspector_tests`、`pal4_mod_render_tests`、`pal4_formation_rules_tests`（Windows 加 .exe）。只调用现有程序，核对退出值、成功标记、二进制与日志散列。这里包含 shaderc 编译、角色采样、时钟/手势与交易契约，并非同一帧的设备联合实测。若显式要求契约但缺程序或任一失败，整次演练失败。

## P7 · 从目标宿主生成能力 SDK

以下用解压后的路径；在源码树里把 `tools/` 换成 `tools/mods/`，测试脚本在 `tools/mods/sdk/`。使用可信的本机 `pal4_mod`，不从作品清单读取可执行程序路径。生成不要求私钥，目录必须尚不存在。

```powershell
$env:NODE_PATH = (Resolve-Path ./vendor/node_modules).Path
node tools/capability_sdk.cjs $cli $newTypes
python -B test_capabilities.py --host $cli --base $signedBaseDir --clang $wasmClang --out $newTest
```

- `capabilities.json` 是该 CLI 的 `capabilities` 结果 data。对应 `pal4.d.ts` 的 `Pal4CapabilityTable` / `Pal4Capability` 及 `pal4.h` 的 `PAL4_CAP_VK_SCOPE_1`、`PAL4_CAP_VK_SCOPE_1_BUDGET` 等。TS 为类型而非运行时全局变量。它们不授权访问，也不代表目标机已装同一版宿主。用 manifest 的 requires.capabilities 声明必需项，optional.capabilities 的未满足项按实际宿主回退。
- `build.py ... --sdk DIR` 额外导出项目自己的设置、服务、函数表和上述能力元数据。声明 events、scene.director 提供者或 vk.* 能力的项目，构建时自动使用这些 TS 类型和 C 宏；旧项目不因导出提示而更改签名字节。直接调用 `node tools/compile.cjs PROJECT NEW_STAGE --host HOST` 也可显式开启。
- 事件示例清单：`"requires":{"capabilities":["vk.scope@1","vk.story.await@1"]},"events":{"story.await":"resume"}`。TS 导出 `function resume(i:Pal4ScopeInput):Pal4ScopeReply {return {commands:[{op:"story.resume",branch:true}]};}`。仅发给本包的 story.await 可返回一次分支。每批至多 64 条命令，state 最多 8192 字节；after 的 events 是该作用域后续事件次数（1–65535），不是毫秒，ID 不得重复。独立的场景协议用 `Pal4SceneInput` / `Pal4SceneReply` / `Pal4SceneCommand`；scene.spawn 需声明 track，或同时给 duration 和 camera。命令字段通过类型检查不代表资源、票据或数值已通过运行时校验。
- C/Wasm 入口用一次 `PAL4_JSON_WORKSPACE()`，再用 `PAL4_JSON_EXPORT(resume)`。input/length 与 output/capacity 是只在调用内有效的 UTF-8 字节区间，不保证零终止；返回实际写入长度，不能越过 capacity。固定回包可用 `PAL4_JSON_LITERAL`，动态回包自行解析、校验并写入。完整双语言样例在 test_capabilities.py。
- 验收需要 `$signedBaseDir/library/pal4.base.p4mod` 和相邻根目录的 trust.json。测试使用一次性临时密钥、只复制基础包，校验逐字段生成结果、错误命令静态拒绝、旧 C 包导出前后相同、两个真实签名包在 CLI session 中的分支、延迟完成和关闭重置，输出 receipt.json。不启动游戏或设备。
