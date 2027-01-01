# 首次构建失败时继续创作

已有作者工作区包含错误的 TypeScript、包清单或依赖时，普通启动在创建 session.json 之前就会退出。需要让代理修复这类错误时，**在原有 session.py 或 studio.py 命令末尾追加 --repair-on-error**。默认启动策略不变；首构正常也仍自动进入预览。studio.py --check 不能与修复选项并用。

例如，在已配置编译工具和开发签名的私有环境中，先用桥接版，不启游戏窗口：

    python -B tools/mods/dev/session.py --session $new --workspace $privateProject --host $hostExe --clang $clang --key $privateKey --bridge $bridge --repair-on-error

另开客户端，以 Python 执行 `-B tools/mods/dev/protocol.py --session $new mcp` 作为 stdio 服务。studio.py 会打印本轮 mcp.toml。私钥、工具、设备和启动参数只由会话创建者配置，不是 MCP 参数。不要指向玩家安装目录。游戏版沿用原 --exe、--data、--slot 及显示器策略，runtime.start 将真实启动这一私有预览；桥接版不会启动图形进程。

## 工具调用

1. `session.inspect {}`：如没有 data.repair，按普通流程操作。修复模式有 runtimeGeneration=0、alive=false、空锁；data.diagnostic 保留构建器错误、cause 与已知的 stage、package、manifest、revision。manifest 只是定位所属包，未必是报错文件。data.repair 提供 packages、next、candidateRevision、candidateCurrent、cleanupRequired。读取文件时只能用 files 返回的项目内相对路径，别把构建器输出的临时快照位置直接发给 project.read。
2. `project.read {"path":"author.test/source.ts","raw":true}` 同时检查 draft。与作者协调现有草稿，只在明确保存当前原文时使用 saveDraft；正常的 project.check 会先落盘，失败后修订号也可能改变。修复模式仍支持 session.select、源码读写/草稿、已配置的 sdk.*；没有活动 VM 或“上次成功”，此时 runtime.restore、runtime.iterate、runtime.crosscheck、热更、轨迹与回放均返回 repair.required。
3. `project.check {"requestId":"fix1","expectedRevision":"上次回执的 projectRevision","expectedGeneration":0,"edits":{"author.test/source.ts":"完整修正后的源码"}}`。在其他编辑器修复后，先 inspect，再用空 edits 检查。成功得到 changeDisposition=first-start-required、impact=null、digest；这不是热更、不自动启动。存在未处理草稿时先读 project.read，保存或显式放弃草稿。
4. `runtime.start {"requestId":"start1","expectedRevision":"检查回执的 projectRevision","expectedGeneration":0,"digest":"检查回执的 data.digest"}`。仅限首构修复状态，不接受路径、额外参数或自行指定候选。启动前复核当前版本及不可变候选，启动后核对 VM 完整锁和摘要；游戏版还需真实稳定检查点。成功返回 started=true、executed=false、lock、revision、pid、processEpoch、checkpointId（桥接版为空），外层代号变为 1。它只证明已装载，不证明目标逻辑执行。再次 inspect 后用普通桥接 impact 或真实场景回放验证。以此真正启动的候选作为后续结构变更基线，不是之前未启动的中间修复。
5. 启动失败尝试关闭该私有实例，清除未发布候选，保留源码与 last-diagnostic.json，代次仍为 0。根据 inspect 返回的 next 重新检查再启动；cleanupRequired=true 则先退出会话并核实旧实例已结束。每次新操作换唯一 requestId；超时才使用完全相同的 ID 和参数取回原回执，避免重复启动。会话中若目录或 profile 被外部改坏，无法计算版本时返回 projectRevision=null 和 revisionError 或 revision.unavailable，不应盲目重试写入。operationCompleted=true 表示操作已经完成，只是不能核实最终工作区版本。

## 边界和验收

- 只覆盖可枚举的既有包源码、签名工具错误与计划失败。根 profile.json、包目录、私有路径、工具和跨端实验室配置必须可用；变更工程选择需重新开会话。并不开放任意建文件、编辑 profile、启动任意二进制或更改设备。修复态没有成功基线可恢复，不自动回写旧源码。未配置跨端实验室不能写设备。
- `python -B tools/mods/dev/test_repair.py` 走真实临时双包工作区、不可变快照、Session、IPC、账本和（安装了 mcp Python SDK 时）stdio 客户端。仅构建和预览为测试替身，未执行原生或游戏。
- 真实复验：在可正常预览的作者项目**副本**给某个 TS 文件临时加语法错误。按上面命令开桥接会话，确认出现原包名和失败诊断，修改后检查，分别用旧版本号、错误摘要试启动应拒绝。用正确检查回执首启，重试同一请求不改变代和 epoch；确认锁一致。另开游戏会话复验显示器、检查点、目标命中和截图。不要把离线测试计为实机通过。
