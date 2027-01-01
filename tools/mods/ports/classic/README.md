# 北风7P：七项 RW 作品在 VK 的落点

**M01 当前开发路径**：[classic.xuliang 2.0.0](../../story/patches/README.md) 使用有旧值校验的 `story/patch` 单参数补丁，不再打包 M19.csb。下文的 xuliang.py、verify.py、export_member.py 保留为上一版整文件覆盖的本地差分证据，不是新版分发或验收步骤；不可与新版一起挂载。

[P4 复测](../P4.md)：`battle.py --case set5` 用相同的原始 161100 存档分别进入 M19/1；签名节点补丁下真实请求 2726，原版请求 2573。两次都已到达战斗初始化停点，不是下文旧版的仅对白验证，也未判定战斗胜负。

这里是独立的代码验证移植，**不加载 RW DLL、不代表原作者签名、不随包分发游戏脚本**。编号沿用[验收矩阵](../../../../docs/architecture/VK-MOD作品覆盖与验收矩阵.md)。源代码按本机 `pal4plus-mods` 的 `origin/host-v2` 提交 `007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22` 读取，不改本地检出；本地 `host-v2` 分支较早，缺少部分更新。M03 作者目录及更新源仍为 1.3.0，同提交的源码清单是 1.3.1；这里按功能对照，不把未上架源码登记为发行版。

## 哪些不用重做

| 项 | 实际检查与处置 |
| --- | --- |
| M01 脚本修正 1.3.2 | **部分移植**。RW 的 `cs_scripts/implementation.cpp` 改为文本 CS；VK 读原 CSB，不直接加载这 37 份文本。虚凉对手未内建修正，见下。VK 的 `csb_execution.cpp` 直接解释带符号索引的全局读写（99/100）及 M10.func7006 字符串拼接（系统调用 26），`game/tests/scripting/csb_tests.cpp::CheckStringConcatOperandOrder` 有顺序用例；这些不等于逐个验证了文本版对全局变量、酒关提示和定时脚本的改动。未导入其它章节。 |
| M02 对白音量 1.3.0 | **部分移植**。VK 已有对白标记及动态样本增益；`classic.voice` 只加调节入口，不重建混音器。RW 可到 300% 且有热键 OSD；VK `SoundServices` 与 SDL_mixer 样本增益限 0–100%，不通过放大总线伪造增益。 |
| M03 SDL 手柄 1.3.0（源码 1.3.1） | **沿用内建**。`game/core/session/modern_gamepad.cpp` 双杆死区 7849/8689，移动分档 .62/.88；`game/core/objects/game_camera.cpp::Orbit` ±89° 与 RW 的 `camera_pitch_guard.h` 相同。SDL 主循环处理热插拔、鼠标接管、战斗 A/B/方向。依赖 `PAL4_MODERN_GAMEPAD=ON`，当前 PC VK 缓存已开，Android Gradle 默认开，不能据此推断所有构建或所有设备无卡键。 |
| M04 画质 1.4.0 | **沿用部分内建**。`vulkan_render_device.cpp` 取颜色、深度和格式交集并选择 4/2/1；`scene_sampling.h` 对场景材质选 AF 2–16 并限制到设备值。RML Vulkan 视频按最小缩放完整居中；关闭保持比例会拉伸，并非 RW 的 `fill_width_crop`。未见 8× MSAA、按宽等比裁切或 XR 让权；抓帧与缩略图有独立代码，未验证像素。 |
| M05 第三人称 VR 1.3.0 | **缺宿主**。RW 的 `vr_session.cpp` 真正等待头显姿态并分别提交左右眼；本次 P3 SDK 未找到相应 XR 入口，未连接或假定存在头显。不生成假立体包。需先有 XR 帧、眼位、双眼目标和大屏切换/断连恢复接口。 |
| M06 宽屏与 HUD 1.3.4 | **沿用内建布局，非逐项可配置**。RML 的 minimap 左下锚、portrait 右锚、TutorialWindow `di` 铺满视口，`UiViewport` 有 800×600 双向换算；Vulkan 飘字从屏幕反投影。这里核对的是 RML 与 C++，而非把 `assets/rmlui/widescreen_rules.json` 历史快照当运行时。4:3→16:9 截图、点选命中与独立参数仍待验证。 |
| M13 重开无声 1.0.0 | **沿用内建的状态隔离**。RW 的 `audio_focus_fix.cpp` 令保存读原音量；VK 玩家设置将持久值写入 snapshot，启动读 snapshot，`Audio::Pause` 仅暂停/恢复，不把临时静音写回。后台事件按宿主路径处理；PC 失焦暂停策略还取决于是否启用 `presentation/services` 和 `pauseOnBlur`。不修复此前已经保存为零的用户音量，不重复接管总线。 |

### M01：只改一个操作数

源清单锁住 `pal4_descripts@51f345c6c7434cc161c6c4d857ce412c4f7182cc`。其 GB18030 `script/M19.cs:237` 是 `giAddCombatMonster(2726, 1)`。本机 Steam 的 `script.cpk` 取出 `M19.csb` 为 115518 字节，SHA-256 为 `98741fd8977c63808834b2fa01c40336cf3d0f7e9e24acc9e9269b5d6c6f4490`。按 VK 的 CSB 2.2 指令宽度、`void func2001()`、进度 161100、系统函数 92 和倒序实参定位，原值是 **2573**，第二参数为 **1**。VK 的 `game/core/combat/scripts.cpp` 在 case 92 原样入队。当前 `story/rules` 没有这个节点，且 `game/app/mods/story_rules.cpp` 不允许第三方改战斗参数。不能靠全局替换怪物 ID 冒充节点修复。

[xuliang.py](xuliang.py) 拒绝未知基线、重复修补和不唯一的调用；不靠固定偏移搜索。写回前后均解析函数；此样本定位到字节 8208，结果为 `2c2749359d87735344b921b52a081ff1bccc3323adb5828a1b62d442f3ad0c8a`。产物是本地签名的 **整模块 VFS 覆盖**，不是运行时节点合并。`physical_provider.cpp` 发布挂载，`game/core/session/game_session.cpp::LoadWorldScript` 走 `PackageReader::Read(name+".csb")`，`story_rules.cpp::Read` 也走同一路径。资源名大小写折叠，所有读取同名成员且走该路径的请求都可能命中，不限定某一个 CPK；直接读原始流、`Find`、已经缓存的模块不适用。切换后重新启动章节。它与同键补丁不能自动合并，游戏更新时必须先重新提取并运行检测；**签包后不会自动复核玩家换掉的 CPK**。不要将这个私有包公开或跨不同基线分发。

### M02：复用正在播放的声音

[dialogue](dialogue) 用 P3 `SoundServices::DialogueGain() const noexcept` 的 after 帧乘当前结果。音频线程之外的宿主轮询在播放前和播放过程中调用 `RefreshVoice`；其他样本、背景音乐以及原本为零的声音不变。不占用 `presentation/services`，与其他倍率相乘。可控探索时打开 MOD 面板点击 ±5% 或重设，不占快捷键；剧情中面板本身不接管输入。已绑定接口的其他 MOD 可在游戏线程经 `classic.voice@1` 调用 `adjust(delta)`（零表示恢复配置）或 `level(0)`。当前值仅本代有效，`settings.classic.voice.percent` 是初值，不读写主档。

## 离线复测

使用同一主机工具链、标准 [作者构建环境](../../compiler.md)、含 P3 帧的 CLI、同版本已签名官方包。以下在工作树根运行。令 `$out` 指向全新的库外私有目录，`$base` 指向含 `library/pal4.base.p4mod` 和 `trust.json` 的官方配置根。自行用本地 CPK 工具将已合法安装的原版 `script.cpk` 中的 `M19.csb` 置于 `$out`，不覆盖原文件。测试密钥与生成数据均只留本机。

```powershell
$p = 'tools/mods/ports/classic'
$pub = node tools/mods/sign.cjs keygen "$out/test.pem"
python -B "$p/audit.py" $rwRepo $scriptsRepo "$out/M19.csb" $functionsJson --cache $pcCmakeCache
python -B "$p/xuliang.py" "$out/M19.csb" --host $cli --key "$out/test.pem" --output "$out/library/classic.xuliang.p4mod"
python -B tools/mods/build.py "$p/dialogue" "$out/library/classic.voice.p4mod" --host $cli --key "$out/test.pem"
Copy-Item -LiteralPath "$base/library/pal4.base.p4mod" -Destination "$out/library"
$keys = Get-Content "$base/trust.json" -Raw | ConvertFrom-Json
$trust = @{'pal4.base'=$keys.'pal4.base'; 'classic.xuliang'=$pub; 'classic.voice'=$pub}
[IO.File]::WriteAllText("$out/trust.json", ($trust | ConvertTo-Json -Compress))
[IO.File]::WriteAllText("$out/profile.json", '{"base":"pal4.base","enabled":["classic.xuliang","classic.voice"]}')
python -B "$p/verify.py" $cli $out "$out/M19.csb"
```

[audit.py](audit.py) 只读源证据和可选缓存；未发现关键实现、已知缺口出现新入口或 SDK 帧变化时要求复查，不能据字符串匹配判定运行效果。[verify.py](verify.py) 用真实 CLI 会话激活两包，核查签名资源摘要、设置初始化、UI 和服务调用 80→75→80→0→100→80，停用后检查资源与服务消失及旧句柄失效；不把 CLI 验证当作已击败虚凉、实机音频或 XR 验收。

## M19 原生解释器差分

[export_member.py](export_member.py) 通过真实 CLI 激活上述私有配置，向当前代请求 `vfs/m19.csb` 句柄及读取回执。CLI 只返回长度和 SHA-256，不在 JSON 中传送二进制；工具按句柄从已验签包读取对应成员，同时核对 VM 回执与原档锚定变换结果，只写入库外新文件。

```powershell
python -B "$p/export_member.py" $cli $out "$out/M19.csb" "$out/M19-vk.csb"
g++ -std=c++20 -Igame -Igame/third_party/unicode-cp936 "$p/m19_probe.cpp" game/core/scripting/csb.cpp game/core/scripting/csb_execution.cpp game/core/base/gbk.cpp -o "$out/m19_probe.exe"
& "$out/m19_probe.exe" "$out/M19.csb" "$out/M19-vk.csb"
```

[m19_probe.cpp](m19_probe.cpp) 直接链接与 `pal4_portable_csb` 相同的三个实现文件。两份真实字节码均从 161100 与 161200 进入 `func2001`；后者必须无服务调用。前者在每次服务请求处挂起、记录并恢复，逐项比对所有服务 ID、当时进度与实参，仅允许 `giAddCombatMonster` 第一参数 2573→2726。预期 216 次服务、36 条语音（46619–46654）、一场 `M19A`。服务侧为回执桩：相机整数返回 0，其余 void 自动确认，不播放语音、不提交战斗、不修改存档；脚本跑到 161200 不代表真实战斗胜利。

**本轮实测**：`export.json` 确认活动代命中 `classic.xuliang`，115518 字节、摘要与上文一致。原生解释器 `interpreter.log` 已通过上述全序列差分，包括 216 次服务、36 个配音编号、唯一对手变更和战后不重入。[独立玩家路线](battle.py) 用真实 161100 播仙镇战前档，经原御剑入口进入 M19/1，限时内观察到 46619、46620 等对白请求，**尚未进入实战**。路线使用空音频后端，不能作为 M02 听感、对白响度或真实混音的验收。
