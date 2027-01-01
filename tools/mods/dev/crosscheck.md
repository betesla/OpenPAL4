# P17 · MCP 私有双端复验

使用现有 session 单写者、不可变项目快照、签名校验、热换边界、IPC ledger 和 M01 实机回放。不运行编辑器服务端口、不接受 MCP 提供的程序路径、设备或 shell。**只支持一次固定实战路线**，不是任意剧情或地图的验收；Android 是同包冷重启验证，不是对手机进程热写。普通 runtime.iterate、visual_android.py 的只读约束不变。不给玩家公开版本增加权限。

## 启用

仅在已由 [实验室回放工具](../ports/android_game/README.md) 预置且有部署标记、安装指定封版的专用可丢弃 AVD 使用。该操作将重启 org.pal4.port.vkmods.library 实验包、重新安装其测试 instrumentation、替换实验包安装和启用配置并写入隔离录像。不要复用其他开发者的实验室，不同时运行其他 ADB 操作。保持独立扩展 ID 和持久开发签名密钥。创建本机私有 lab.json（不得提交），以下为键和值形状：

    {
      "disposableReplayLab": true,
      "seal": "I:/.../sealed",
      "serial": "emulator-5554",
      "avd": "PAL4_Lab",
      "adb": "I:/.../adb.exe",
      "instrument": "I:/.../replaysetup.apk",
      "instrumentSha256": "<测试包预先核对的 SHA-256 小写十六进制>",
      "ui": "I:/.../ui"
    }

seal 包含 seal.json、android/base.apk。PC exe 与同目录宿主 DLL、已装 APK 都必须和封版一致。session 使用原开发扩展密钥，不需要官方私钥。基础包实际加载的是 APK 内已签名的原件；工程构建产物除了独立签名的最后 64 字节必须与其完全一致，否则拒绝，不能把不匹配的 SDK / 私改基础包当作双端一致。该模式用于编辑扩展。工程目录不要包含密钥、实验室配置、输出目录。不要用已装同名不同签名的包。

在常规 session.py 参数后增加 --cross-lab <lab.json>，提供原 --exe、--host、--data、--slot（M01/1 原始 10600 进度档）、--session、--workspace、--clang、--key。不可与 --story 或 --bridge 联用。若通过 studio.py 启动，在本地 settings 加 crossLab 和 crossKey 两个绝对路径。按 README 的 protocol.py --session <目录> mcp 接入。显式启用前 session.inspect 的 crosscheckEnabled 为 false。

## Codex 迭代

1. session.inspect 取 projectRevision、runtimeGeneration；project.read 取原文。必要时 runtime.pause，确认不在动作内或挂起脚本中。先 project.check 测无改动工作区，再用一次空 edits 验证实验室基线。
2. runtime.crosscheck 参数示例：{"requestId":"review01","expectedRevision":"<版本>","expectedGeneration":1,"edits":{"my.extension/src/main.ts":"<完整文件>"}}。遵循已有草稿所有权。一次调用会等待两端实跑，使用足够长的 MCP 客户端超时，重试同一请求 ID 和原参数获取缓存结果，勿换 ID 重复写入。会话为单写者，期间不要编辑基线或切换实验室。
3. 回执顶部是当前暂停 PC 的热更凭证（executed=false 不谎称当前帧已触发）；crosscheck 是独立 PC 和 Android 冷实跑证据。比较签名锁、私有源档、种子 1、实际敌人、战前/后状态、倍率、唯一胜利与回场。可继续在原 PC 会话 visual.wait、trace.explain、replay.until。查看 crosschecks/<id>/ 的完整诊断与日志；endToEndMs 含校验、上传和启动，不是帧时间；lastReportedFps 是最后一次真实状态采样，缺失时 null，不是稳定 FPS 或平台可比基准。
4. 任一失败留存证据，并走原 PC 源码和运行代回退，不覆盖并发改动。若已开始 Android 阶段，用上一 PC 签名候选重新构造并冷回放，只有锁与实战收据通过才报告 previous lock replayed。不是设备任意原状态的快照：不撤销信任记录、未启用包或测试日志。unconfirmed、进程被杀、设备断联时不得宣称恢复成功；检查原始失败日志与 ledger 后重新验基线。
5. 自测 python -B tools/mods/dev/test_crosscheck.py；仅测离线协议、策略与故障恢复，不代替双端测试。
