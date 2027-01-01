# VK 同帧可视化调试

## PC：先看当前画面，再按状态推进

已启动 [开发会话](README.md) 的编辑器、CLI 和 MCP 共用同一入口。调用 `session.inspect` 取得回执顶层的 `projectRevision` 和 `runtimeGeneration`；向前执行的 `visual.wait` 与原有写命令一样要求版本匹配，而 `visual.inspect` 只读取暂停时的当前呈现，不推进脚本，不触发购买、按键或包内处理器。

```powershell
$d='tools/mods/dev'
$r=python -B "$d/protocol.py" session.inspect | ConvertFrom-Json
python -B "$d/protocol.py" visual.inspect '{"x":741,"y":82,"width":98,"height":44}'
@{when=@{waiting=$true};timeoutMs=30000;expectedRevision=$r.projectRevision;expectedGeneration=$r.runtimeGeneration} |
  ConvertTo-Json -Compress | python -B "$d/protocol.py" visual.wait -
```

`when` 为空表示下一次有图的呈现。提供多个字段时全部满足才停；可使用：

- `world`、`name`、`story`、`state`（游戏状态号）、`ready`（章节世界可用）、`hud`（游戏 HUD 请求标记）、`panels`（实际有提交的 MOD 控件）、`camera`（本次主场景真正提交了镜头）。
- `script`（idle/prepared/suspended/finished 等）、`waiting`、`waitKind`（none/delay/external/entry）。回执有脚本层深、当前 context 和可用的 pending.context/sequence；64 位标识使用字符串。暂停不等于脚本挂起；不能以调试暂停绕过挂起脚本的热更保护。
- `map`、`flying`、`destination`（正在确认或飞行的零基目的地）。例如 `{"state":11,"waiting":true,"flying":true,"destination":18}`，再等待 `{"world":"Q04","name":"Q04C","ready":true,"camera":true}`。仅当真实剧情和输入会经过这些状态时才可满足，等待不会伪造事件。
- 超时为 1–90000 毫秒，默认 30000。PC 条件超时返回 `preview.timeout`，可重新等待。正在加载且没有可读图时不复用上一张，累计 `unavailable` 后重试；仅捕获专用的 `NoFrame`，显卡、磁盘和 PNG/BMP 错误不会被掩盖。没有有效暂停帧时 `visual.inspect` 返回 `preview.stale`；激活后尚未呈现会返回 `visual.stale`。两者均需执行 `visual.wait`。旧命令仍可指定步数做确定性回放，但不要据此猜测场景何时加载完成。

### 任意已安装组合（无需工程副本或重签）

将下列命令作为独立 MCP stdio 服务启动；只向该进程传入已审核的本地管理器候选目录和私有测试档。不启动玩家正常安装实例。提供全新输出目录。这里不开放修改或重新激活安装的操作，独立服务只列出 session.inspect、visual.inspect、visual.wait；版本号使用启动时核过的 lockSha256 和进程代次。原编辑器服务仍保留工程检查、热更、恢复等功能。

```powershell
python -B tools/mods/dev/visual_session.py --exe $vk --data $data --slot $slot --candidate $generation --output $newDir
```

候选目录含 plan.json、library、profile.json、trust.json。可成对传入 `--inputs` 和 `--waypoints`；默认不注入 M01 行走路线。仅启动独立隐藏预览，关闭客户端时结束该私有进程。首次仍按 PC 开发宿主要求在可用的非挂起探索档建立检查点。无窗口桥接模式不能提供图像或相机。

## Android：仅限可调试的专用 APK

不开放网络监听。须使用独立 applicationId、可通过 run-as 访问的 debuggable MOD 开发构建。**进入游戏章节前**显式创建应用私有 `files/mods/preview/preview.json`，未启用或非 debuggable 不读命令。默认只接收 wait，不暂停、不写包、不调用激活接口。使用同一设备的客户端应互斥，等待时需保持游戏前台。

```powershell
$a=@('--adb',$adb,'--serial',$serial,'--package',$developmentId,'--output',$observations)
python -B tools/mods/dev/visual_android.py @a arm
# 启动自己的测试章节，然后单次检查或接入独立 MCP stdio：
python -B tools/mods/dev/visual_android.py @a wait --when '{"ready":true,"panels":true}'
python -B tools/mods/dev/visual_android.py @a mcp
# 退出该章节后移除下一次启动的授权标记：
python -B tools/mods/dev/visual_android.py @a disarm
```

默认 Android MCP 只提供 visual.wait；不需要 PC 工程版本，拿到的是那次提交的静态证据，并不保证取回时游戏还停在原位置。每次仅保留一份设备侧 observation.bmp，回执发布后才复制，取图后复查请求身份，PC 输出按唯一编号分目录。arm/disarm 控制后续章节启动，应用已运行时需退出本次游戏进程才能停止已启用的观测。

### 可选：已签名的全屏后处理热更

限带 shaderc 的调试版、当前 live 配置、已启用的纯 `render/pass/*` 扩展。先用原作者密钥按原工程签出候选，保留原签名包。校验不读取外部信任表：以运行代持有的签名公钥为准，mod.json、其他成员、资源归属和路径均须不变。入口在安全帧替换完整图，不接受脚本、网络路径、裸 GLSL 或新公钥。

```powershell
# 用上面同一组 $a。首次进入章节前授权，MCP 启动时指定不可变快照（最多 16 个，各 ≤1 MiB）
python -B tools/mods/dev/visual_android.py @a arm --signed-post
# 启动私有章节后：
python -B tools/mods/dev/visual_android.py @a mcp --signed-post --post-package $original --post-package $candidate
# 会话结束后：
python -B tools/mods/dev/visual_android.py @a disarm
```

`post.status` 返回 lock、generation 和可选档案的 SHA256（available）；`post.plan` 与 `post.apply` 的参数相同：`{expectedLock,expectedGeneration,packageSha256}`，由工具选取预先载入的包字节。先计划，再按相同前置条件提交，确认代次 +1、lock 与计划 digest 相等。再次 visual.wait 获取新帧验证像素。失败时读 post.status 核对当前代，不盲目重发。重新提交原包可恢复画面；没有向管理器安装新包，不改 live/lock.json，退出后自然恢复。更换待测文件需重启 MCP，不接受聊天参数中的路径。正常 disarm 立即撤销后续写请求权限。

### Android 同进程脚本替换（仅开发应用）

```powershell
python -B tools/mods/dev/visual_android.py @a arm --signed-code
# 从管理器启动隔离的私有测试章节。两个文件由同一把开发密钥签出。
python -B tools/mods/dev/visual_android.py @a mcp --signed-code --code-package $original --code-package $edited
# 退出 MCP 后撤回权限
python -B tools/mods/dev/visual_android.py @a disarm
```

用 `code.status` 取得当前 lock、generation 与可选择的文件摘要。先 `code.plan`，再以相同的 `{expectedLock,expectedGeneration,packageSha256}` 调用 `code.apply`。预演不改变运行代；应用会重新验证、构造新脚本实例，成功后在游戏线程的安全点换代。对象由既有继承协议接续，**JS 全局变量不是持久状态**。用 `visual.wait` 观察新一帧及实际行为；上一份签包也可作为新候选恢复。不会修改管理器已安装的档案和锁，退出重启仍读取原文件。

代码与后处理分别授权，`--signed-post` 不赋予脚本变更权限。仅可更新当前已加载且同签名者的一个扩展中的 TS 编译结果、源码映射及入口，或 WASM 模块及其源文件；SDK 生成的源码行号和实现指纹可变。其他成员与函数签名、依赖、资源、设置及活动锁（除该包摘要）必须保持一致。其他包已钉住的 Hook 不允许静默失配。上限与后处理相同，每类最多 16 个内存快照，每个 1 MiB。新增入口、变更接口、切换分支或需重建场景的改动仍走冷启动；不开放任意路径、命令、网络监听或未签内容。

## 读图和误报边界

每次输出 `frame.png`、`overlay.png`、`receipt.json`，MCP 同时返回结构化内容和标注 PNG。坐标为居中 800×600 设计空间的 [x,y,width,height]，左上含、右下不含。用 viewport、origin、scale 转到实际 UI 像素，再按 image/viewport 映射到截图；宽屏 HUD 可超出设计画布。蓝框为可见的具名 RML 元素，黄色为面板开关，红框为存在遮挡风险或当前不能命中的按钮，绿框为未发现冲突的按钮。

- `visual.regions` 源自当前 RmlUi 文档的可见边界，排除透明整屏容器；`controls[].overlap` 给出几何交集、控件名称和是否覆盖中心，`rmlHit` 是中心点在 RML 本身的拾取。它们不是逐像素的最终不透明度，也不包括系统导航条、未具名特效或所有直接绘制的覆盖层。超过观测预算会拒绝给出安全结论。
- `controls[].hit` 用实时面板输入系统的副本执行中心点按下/抬起，验证实际 owner、handler、value 和索引，绝不重放用户动作。MOD 的输入路由先于 HUD，因此能点击和虽能点击却被挡住可以同时发生。可选 x/y 返回该点包含的控件和障碍，不会移动光标。modFocus、pointerHeld、selected、focus 和 rmlFocus 区分面板获得键盘焦点、导航选中和 RML 焦点。
- `placement` 是避开测量到的 HUD、开关和当前面板的新增控件建议，默认 98×44；无可用空间为 null。它不是硬编码位置或安全保证，仍需下一次呈现确认。
- `camera` 是本次章节主场景 BeginFrame 实际消费的眼位、基向量、投影半窗与裁剪面；未提交时为 null。读取不额外调用 Pose/RenderPose，不污染 Hook 命中。另给出可用的 actor 槽和世界坐标。这不是所有副相机，也不把地图二维 UI 当成三维镜头。

## 验证

```powershell
python -B tools/mods/dev/test_visual.py
python -B tools/mods/dev/test_visual_mcp.py
python -B tools/mods/dev/visual_acceptance.py --exe $vk --data $data --layout $layout --mix $mix --slot $m13 --out $newDir
python -B tools/mods/dev/visual_acceptance.py --exe $vk --data $data --layout $layout --mix $mix --slot $m13 --out $otherDir --case mcp
```

前两条不启动游戏，分别验证几何/模拟私有邮箱和真实 MCP stdio + 模拟帧数据。第三条用 [对白布局升级与组合实验](../ports/README.md) 的两代真实安装和混合配置，依次启动隐藏 VK。可用 `--case layout` 或 `--case flight` 分开跑。前者要求两版同名操作仍可命中，但只有旧版右侧控件与真实头像按钮交叠；后者要求实际脚本等待、原世界地图起飞、Q04 真实落地一次、飞行步进 Hook 命中、航程更短以及提交眼位和投影改变。

第四条单独启动真实 MCP stdio + 1.0.1 测试组合，检查不可能条件超时后仍能捕获真实控件、同帧读取并核对 PNG 哈希。MCP 真实编辑会话另可用原有 `acceptance.py --story`：按脚本挂起状态等待后，校验图像、同帧读取和拒绝热更，不再跳到固定第六帧。

### Android 二进制画面传输

即使要求 `adb shell -T`，Windows 端仍可能把 BMP 像素中的换行字节扩成回车和换行。`visual.wait` 用设备端 `sha256sum` 加 Base64 传输，解码后核对 BMP 长度与源文件摘要，再确认该次响应未被其他客户端替换。`preview.transfer` 不能当成成功获取帧。出现彩条、错行或源图大小不符时用新版工具重新采集；不要批量替换原始字节，也不要将旧彩条图算作渲染结果。
