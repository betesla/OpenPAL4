# 剧情镜头

2026-11-13 实际APK11更新：CameraTrackGeometry通过既有orientation-math接口接入
公开Wine顺序的binary32 Arcsine适配，generic HostOrientationMath与Win32 native边界未改。
原版04保持同一首对白现场，实际Android的eye/target/angles/distance/requested_distance
五项现均逐binary32一致，2ULP历史残差已在此实际输入上消除。证据
`H:/PAL4/artifacts/android-pc-newgame-20261113/dialogue-0001-fixed-08-wine-math/checkpoint.json`。
独立Android/Linux各4112向量与Win32原MC001路径通过，许可与来源见
`game/third_party/wine-pc24/PROVENANCE.md`。下文标注日期的std/旧SDK报告保留历史范围；
它们不代表已接此适配后的当前终值。CRT仍有269次粒子消费差异，整检查点/章节未通过。

公共 `CameraTracks` 接入287 `giCameraPrepare`、288 `giCameraRunSingle`。原始路径为 `用户scenedata.cpk → Q01\N01\MC001.cam → ReadSceneCameras → 原任务容器/镜头算法 → GameCameraSystem → 世界与玩家共用渲染矩阵`，不依赖JNI、libnx或GPU对象。

## 复用与所有权

本轮在IDA复核0x5E4660、0x5E46C0、0x592680，复用已有 `ScriptCameraSequences`、`CameraTaskObject`、`GomTaskContainer/GomTaskBase`、参数设置和插值代码。镜头记录、BinaryXml、任务、任务名称和等待状态均由模块拥有；原32位地址槽只存检查过的数值句柄。

任务基类使用真实C++对象；原算法通过受限字节接口读取其对象表示，不把字节数组或64位指针强转成原对象。主机原生逃跑诊断通过 `PAL4_PORTABLE_RUNTIME` 排除，其余任务容器逻辑共用同一实现。

287先清理当前任务，再从原包读取指定镜头文件。288选择已准备记录、建立原32字节等待状态、加入任务并开始等待。脚本令牌只在原等待处理器关闭后完成；非阻塞调用仍推进真实任务。替换镜头后，旧等待同样观察新容器，等新任务结束；文件或记录不存在返回0，不伪造播放成功。

## 时钟与渲染

MC001原文件628字节、2条记录。001使用mode1：原Enter直接设置目标、角度和距离，将任务时间设为记录的2秒并标记完成。随后仍经过原容器的进入、运行结束和清理三个阶段；这个时间字段不表示额外等待2秒。

002为mode0、时长4.5秒，使用原方向处理、插值和角度差算法。目标锚定与眼睛锚定分别更新目标和眼睛；后续帧矩阵保持相应锚点。主机夹具覆盖立即、插值、眼睛锚定、替换等待、非阻塞、无记录、非法输入，以及脚本栈挂起/恢复和重复完成拒绝。

原音频监听器的坐标转换被保存在公共状态中；空间音频后端尚未接入。摄像机默认仍为MainCamera；其他相机选择、循环镜头、完整镜头与控制器联动尚未完成。默认投影配置和原场景绘制边界见[游戏相机](GAME_CAMERA.md)。

## 数值对照的未解决项

旧 `H:/PAL4/objs/pal4-android/camera-geometry-sdk-oracle/comparison.json` 保留 Android8/HMM 适配器的历史失败结果，最大角差 `0.00444793701°`。该报告早于当前生产实现，不是当前代码的新编译结果，也不通过放宽 `0.001°` 阈值处理。

当前 `CameraTrackGeometry` 使用原 PAL4 `GameMathTables` 方向 clamp、经原版 PID 40968 取证的 `rw_math::Normalize` 表、librw `Matrix::getRotation(Sqrt,InvSqrt)` 和既有共享 game `ToEuler`。`GameCameraSystem::Rotate` 复用 librw public `Matrix::rotate`；仅映射矩阵 XYZ 与 flags，不复制 padding。

SDK 独立 Win32 oracle 对当前实现执行 256 个确定性非退化方向以及 8 个 trace/主轴/tie 矩阵。在 PC24-before-init profile 下，方向归一化、quaternion、Euler 和 001 初始/002 最终 camera basis 全部逐字匹配；8 个分支用例也全部匹配。另直接调用 `_rwSqrt/_rwInvSqrt` 对比 4096 个表索引：当前表与 SDK 在该 profile 下均为0项差异。`rw_math_tables.h` 中的两张4096-word表来自原 PAL4 PID 40968 内存，SHA-256留在该文件头部，不是从 null SDK 生成。

SDK 普通初始化会在 `0x9001F` 控制字下初始化 inverse-sqrt table，再于启动后切换到 PC24。这个 profile 下sqrt表仍0项差异，但 inverse-sqrt 有1432/4096项不同，方向扫描也暴露差异；保留为初始化条件反例。PC24-before-init才与原版表来源相符，不能据普通 profile 差异推翻原版捕获表，也不宣称任何 SDK 初始化序列等价。

当前 shared MC001 task pipeline 终值为`(241.9993591,15.9990788,0)`，与SDK/std words相同。PC checkpoint pitch为`15.9990807`（word `1098906684`）：SDK/std 相差2 ULP，SDK/legacy CRT逐字匹配。原版 PC record001后的初始pose仍未直接捕获，因此不据此宣称完整 PC/Android 镜头等价。实际 `CameraTracks` 合同从原始CPK读取628字节、CRC32 `3320430238` 的 `Q01\N01\MC001.cam`，推进001/002共96帧并完成两条任务；最终 target、eye、distance与当前 task 报告一致。

对同一 final SDK quaternion 的诊断显示，std/asinf 路径和legacy CRT的asin输入相同（word `1049436250`），输出分别为`1049557560`与`1049557561`；yaw/roll的atan2输入和输出words相同。此1-word asin差在减去16度入口pitch后使最终保存值相差2个float words。`std::asin(float)`、`asinf(float)`及`std::asin(double)`转float在该单一输入上都等于std结果；这不是已验证的通用替代实现。详见SDK oracle报告。

可重复构建SDK对照工具：

```powershell
cmake -S tools/portable/camera_geometry_sdk_oracle -B H:/PAL4/objs/camera-sdk-taskpipeline-20261113 -G "Visual Studio 17 2022" -A Win32 -DPAL4_RW_SDK=H:/PAL4/pal4_rewrite/refcode/renderwareGraphics/Graphics/rwsdk
cmake --build H:/PAL4/objs/camera-sdk-taskpipeline-20261113 --target camera_geometry_sdk_oracle --config Release --parallel 3
H:/PAL4/objs/camera-sdk-taskpipeline-20261113/Release/camera_geometry_sdk_oracle.exe --mc001 I:/Games/original/gamedata/scenedata.cpk H:/PAL4/objs/camera-sdk-taskpipeline-rerun-20261113.json
H:/PAL4/objs/camera-sdk-taskpipeline-20261113/Release/camera_geometry_sdk_oracle.exe --mc001-pc24-before-init I:/Games/original/gamedata/scenedata.cpk H:/PAL4/objs/camera-sdk-cw-before-rerun-20261113.json
```

留存的带archive provenance的CW对照报告为`H:/PAL4/objs/camera-sdk-cw-after-provenance-report-20261113.json`和`H:/PAL4/objs/camera-sdk-cw-before-provenance-report-20261113.json`；两份含MC001来源、SDK archive SHA-256与task pipeline结果。

## 设备验证

`verify-media.ps1`比较设备与原包全部镜头字节、原首记录目标/角度/距离、三个任务阶段、等待恢复顺序、实际世界/玩家渲染矩阵及EGL恢复。`camera-frames.jsonl`保存001三阶段及002插值期间的脚本与绘制状态，`camera-track-probe.json`保存最终快照。当前APK和通过范围以[STATUS.md](../history/android/STATUS.md)及报告为准。

原133音效、292淡入和239等待已接通，002插值完成后进入首条中文240。淡入后的木屋实际截图已检查；NPC/GOB绘制、富文本对白与战斗仍未接入，第一章尚未完成。

2026-10-27 APK `B55C4B092AF8BED4674320BB1F6D6EFA94F7F9FE1B9B2860FB5DC01BDEFAEA2B`，模拟器5706完整自然播放后29次调用，在240显示等待；冷重启7685。001目标(-74.1172028,12,-119.752701)、yaw242°/pitch16°/roll0°、距离145.600006；002用4.5秒推进，记录120个合计任务帧，实际距离和矩阵变化、脚本等待及两次完成均通过。主机/设备最终矩阵最大误差0，EGL恢复通过。该一致性不能证明原SDK数值等价；上述SDK角差失败仍开放。

历史AE23包的001单镜头报告已归档为 `emulator/media-verification-through-camera001.json`。

扩展流程已实际调用MC003、MC005与MC004；第十四句后请求290 giCameraWait并真实等待MC005/002完成，再继续至第二十句与室外资源装载后的97边界。附加镜头不纳入MC001两条记录的数值等价结论；SDK差异仍按前述失败保留。

服务290为 `void giCameraWait()`：复用原 `CreateWaitHandler(0x5E4B20)` 与 `UpdateWaitHandler(0x5E4BB0)`，建立独立等待并在相机完成后恢复令牌，不清除任务或重置镜头。空闲相机也挂起至下一次更新。公共测试覆盖空闲等待、非阻塞镜头继续推进及脚本恢复；设备验证状态以最新报告为准。
