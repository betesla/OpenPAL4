# 从引擎函数目录到热重载

`functions.json` 来自特定引擎构建的源码扫描。不要把它与每个小包自己的 `sdk/functions.json` 混用。记录的 `id` 只定位签名，是否能挂取决于当前引擎的目标、通道与指纹；跨平台分发时检查条目的 `platforms`。目录可能同时有数字槽和 V2 帧通道，并非每个函数都有对象或帧。只打印实际声明的能力。

## 1. 离线查找与生成

从工作树根执行，使用本机目录，`$out` 为树外私有工作目录：

```powershell
$dev = (Resolve-Path tools/mods/dev).Path
$surface = Join-Path $generatedEngine 'functions.json'
$sdk = @('-B', "$dev/engine_sdk.py", '--surface', $surface)
python @sdk summary
python @sdk search 'PackageMemberStream::Seek' --channel frame --platform windows --limit 5
python @sdk search 'position_' --kind type
python @sdk inspect 'pal4::portable::PackageMemberStream'
python @sdk inspect 7fb20c031a359fe7
python @sdk types 7fb20c031a359fe7 --out "$out/seek.d.ts"
python @sdk hook 7fb20c031a359fe7 --phase before --handler adjustSeek
python @sdk hook ae91f0e410049f3c --phase after --handler inspectPosition --language wasm
```

示例 ID 对应本轮目录的 Seek / Position；请以实际检索结果为准。`search` 支持多个词同时匹配、按平台与通道过滤；单页 1–100 条，下一页把 `next` 传作 `--offset`。类型检索匹配类、字段、方法名。精确查询用 16 位小写十六进制 ID 或全限定类名；返回签名、源码位置、参数、成员可写性、方法、通道指纹等目录原始信息。离线命令不加载 DLL、不对游戏发请求。模板中的 `hook` 是清单 `hooks[]` 的一项，`source` 追加到 TS 全局脚本或 Wasm C 源。

类型生成按站点使用独立的 `Pal4Site_<id>` 命名空间，`Call` 是带请求重载的类型。生成的 TS 模板将同一组类型放在局部作用域，使用 `const frame = modFrame as Call`，不依赖 import、外部 .d.ts 或三斜线引用。已有 JS 运行时只认 `modFrame`，这些声明不新增全局对象。若使用自有编辑器语言服务，可加载 .d.ts 并在类型提示中选用 `Pal4Site_<id>.Call`。没有帧通道的老站点仅生成 `Channel` 和 `SlotHandler`。

## 2. 帧内操作

下例是 TS 模板对应的最小逻辑，**只**修改测试偏移；传递当前 token，不能持久化或异步使用。64 位整数传十进制字符串，避免 JS number 精度丢失。C++ 算术、字符串、可绑定记录、数组与可选值使用对应 JSON 表示；对象指针或借用引用通过本次帧内的数字句柄访问。

```ts
function adjustSeek(token: number): number {
    const pos = modFrame<string>(token, {op: "get", index: 0});
    if (pos === "71337") modFrame(token, {op: "set", index: 0, value: "71348"});
    const stream = modFrame<number>(token, {op: "self"});
    const prior = modFrame<string>(token, {op: "call", handle: stream, method: "Position", args: []});
    return token;
}
```

- `get/set` 使用从零起的参数索引。仅可写参数可 set，且不得在 after 或调用后写。示例仅适用于对应 Seek 帧，不要照搬到其他函数。
- `self` 只在有实例的站点使用。对象支持 `read/write`（handle、field，写入再传 value）和 `call`（handle、method、args）。只可访问该类型公开的目录项，句柄不是地址。类型的 `factory` 为 true 时可用 `create`（同类 handle、空 args）创建独立托管对象；`destroy` 只接受托管句柄，不能释放 self。
- `around` 中 `next` 继续余下链；`around/replace` 中 `original` 可直接调原函数。一次调用至多消耗一个续调，返回真实结果，void 为 null。结果就绪后 `result` 读取，`return` + value 改写。构造/析构及其它受限目标只允许目录给出的 phases。帧模板默认保留原语义；旧式 `.replace` 数字槽成功返回即阻止原函数，不能当无害观察器。
- Wasm C 使用作者编译器注入的 `pal4_frame(token, request, length, response, capacity)`，输入输出为 UTF-8 JSON，返回写入字节数，负数失败。模板使用 4096 字节响应缓冲，读大型记录时应按实际需要调整。SDK 的静态类型不会替代宿主限额、生命周期、权限和错误检查。

## 3. 连接现有 MCP / 编辑器

给 [常规 S3 启动命令](README.md) 的 `studio.py` 或 `session.py` 追加 `--surface $surface`，或在本机 studio 配置设绝对路径 `surface`。不传时旧流程可继续，SDK 请求明确返回 `sdk.missing`。MCP 与 CLI 走同一个 `protocol.py --session $session mcp`，不是单独的模拟注册表。

| MCP 工具 | 参数与回执 |
|---|---|
| `sdk.search` | query，kind=function/type，platform，channel，offset，limit。|
| `sdk.inspect` | id。会话存活时额外给出该函数在实际锁中的 hooks、累计 hits、失败信息；不能把注册成功当作调用命中。|
| `sdk.types` | id。返回 namespace 和 declaration 文本，由调用者决定保存位置。|
| `sdk.hook` | id，选填 channel、phase、handler、language=ts/wasm。先用会话的 `pal4_mod engine-describe` 比对指纹；加 package 可获得已有工程的完整文件 edits，不落盘，不覆盖编辑器草稿。|
| `runtime.iterate` | 带上最后回执的 expectedRevision、expectedGeneration 和 edits。从 S3 快照、缓存、签名、原生 plan 到 apply，最终再次核对运行时锁和代次。传入目录时，候选的 `sdk/engine/<id>.d.ts` 仅为通过原生指纹校验的活动站点生成。成功回执 `executed:false` 仅表示装配完成。|
| `runtime.restore` | 保留原有显式恢复路径。普通项目检查失败仍保留编辑稿；iterate 失败会撤销本次自身写入，保留其他磁盘改动。|

快速循环：`session.inspect` → `sdk.search` → `sdk.inspect` → `sdk.hook(id, package="demo.power")` → 在返回的 `edits` 修改函数体 → `runtime.iterate(edits, expectedRevision, expectedGeneration)` → 触发真实游戏动作 → `sdk.inspect`。写请求可带稳定的 requestId 重试。只允许在动作边界、暂停且没有挂起脚本时更新；身份、资源、持久状态或结构性变化仍需重启。原生纯数值路由及其本次生成的处理函数可动态装卸。失败时以 `error.rollback` 为准，若 runtime 为 unconfirmed 不要假定已经恢复。编辑器 `project.read` 默认规范化换行，精确保存原始版本请传 `raw:true`。

## 4. 无窗口宿主与自动验收

没有游戏资源与显示器时，可在树外私有目录启动同一 `pal4_combat_v1` 共享库和新作者工作区。它使用真实签名小包与 VM，但没有帧、GPU、存档或游戏现场；不会伪造截图或 native hits。需要当前构建的 CLI、配套 DLL、Node / TypeScript、Python MCP SDK、开发密钥和作者工具链。切勿指向玩家目录或生产密钥。

```powershell
$session = Join-Path $out ('host-' + [guid]::NewGuid().ToString('N'))
python -B "$dev/session.py" --session $session --surface $surface --bridge "$vm/pal4_combat_host.dll" --host "$vm/pal4_mod.exe" --clang $clang --key $developmentKey
# 在另一终端：使用上面的实际 $session 路径与同一 Python 环境
python -B "$dev/acceptance.py" --session $session --output "$out/seek-test" --native 7fb20c031a359fe7 --phase before
python -B "$dev/acceptance.py" --session $session --output "$out/position-test" --native ae91f0e410049f3c --phase after
New-Item -ItemType File -Path "$session/stop"
```

测试仅面向新建的 S3 三包工作区。它经标准 MCP stdio 读写同一个会话，核对签名、锁、PID 和代次，故意提交一次 TS 语法错误检查回滚，最后恢复原始文件与锁。无窗口模式还用 `runtime.bridgeImpact` 在真实宿主内连续提交三次固定物理输入，比较修改具体公式设置前后的数值；这不是实际关卡战斗。游戏模式会推进一帧，可加 `--require-hit` 对选定的帧内必经方法强制要求命中。完整回执见输出的 `transcript.jsonl` 和 `result.json`。本地快速单测在 `tools/mods/dev` 下运行 `python -B -m unittest test_project test_engine_sdk`，可设置 `PAL4_SDK_SURFACE` 扩展到真实函数目录，只读，不调用编译器。

## P3 语义审计与证据边界

若 `functions.json` 同目录有 `semantic.json`，SDK 自动加载并严格核对其 `catalogHash`
等于函数目录原始字节 SHA-256；不匹配拒绝使用，不传语义文件则明确标注未验证。
`semanticComplete=false` 不是全量覆盖。`sdk.audit(id)`（CLI 为 `engine_sdk.py --surface
<functions.json> audit <id>`）按稳定 ID 返回 restriction/reason/status、已声明通道和
阶段、borrowFrom、替代路径、源码摘要及语义工具实际观察的平台；这些是编译输入
证据，不是设备运行或函数命中。会话存活时附当前锁、代次、实际 hook 命中与失败，
缺少命中不可推断为运行。`sdk.inspect` 也包含同一 audit。

代理执行闭环：先 `sdk.audit`、`sdk.hook`（真实宿主比对 fingerprint），再
`project.check` 查看 `changeDisposition`、`rebuiltPackages`、`reused` 和
`requiresRestart`；只有 hot-reload-candidate 可以 `runtime.iterate`。它验证实际运行锁，
失败后对真实运行时重新读取旧/候选锁，按需恢复，若无法确认明确返回 unconfirmed。
重建包不等于已加载；重启项不允许误报热换。随后通过 `checkpoint.capture`、
`replay.until`、带 runId 的 `trace.explain` 和 `capture.diff` 验证相同代次的实际调用、
战斗提交和新 VK 画面；没有实机截图或命中不得用预演替代。既有 `acceptance.py`
执行实际 MCP 的失败候选回滚及画面/战斗流程，`--native` 流程同时核对原生 Hook。

P3 在 Windows VK 私有会话用 `verify.py --surface <sdk/functions.json> --native 90b69e8cb5a76e14`
执行真实 `VulkanFrames::Present` 帧 Hook。`sdk.audit` 同时返回匹配的编译证据和当前
锁下的真实命中；同一 PID 内应用、错误候选拒绝与恢复均验证通过。目录与 `semantic.json`
需同目录且摘要一致。`--native` 选择一个回放时必经的函数，不把仅加载或 mock 视为命中。
