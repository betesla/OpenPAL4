# 原特效句柄与 GOB 显隐

`EffectPlayback` 是每个场景的公共 C++ 所有者，管理 Dialog、active、pending 和可复用实例；不持有平台/GPU对象。`GobEffectInstance` 只桥接原 GOB 配置与显隐调用。原包与 BinaryXml 解析沿用 EffectDocuments，不增加 CS→CSB 编译或发布原资源。

## 2026-11-04：控制器flash与缺失文档

IDA 62F0C0在RwFopen失败时返回空；62CD30透传空对象；630990在AcquireEffect失败时
返回默认无效句柄{-1,0}。用户原始Effect.cpk确认有INVINCIBLE.eft而无FLASH.eft。
便携EffectDocuments现在用专门的MissingEffectDocument表示“成员确实不存在”，
EffectPlayback只在取得实例时将这种缺失转换成无效句柄，保留共享创建算法的失败路径。
CPK读取/解密错误、无效XML、尚未支持的对象或任务仍会抛错。

ControllerFlash使用426330共享算法，参数向量核对IDA84B1DC为(0,1,1)，
先创建，再进入原CreateEffectObject对应的等待/播放状态，最后挂到玩家根变换。
模式2重建、模式切换释放、锁定停止、根变换更新和切场清理由真实播放所有者处理。
存在特效时的生命周期用Cylinder夹具验证；缺失FLASH时另用用户原CPK验证无效句柄，
随后成功创建真实H_077，确认创建作用域已释放。夹具不是原版flash画面验收。
Switch真机结果见[控制器](CONTROLLER.md)。

## 原处理器与容器边界

复用原 CreateEffectObjectWithoutPause（630E10）、EffectHandle 查询/Release/UpdateContent（639FA0/63A740/63A820）、UpdateActiveEffects（631AF0）和 UpdateSecondaryTimers（631F40）。本轮所有权分类与 IDA 核对后，增加三个可覆盖的容器接口：NextActiveNode、NextPendingNode、QueuePendingCompletion。原 x86 默认路径保留原存储访问，公共实现使用 std::map 的查找/后继/emplace，不构造 VC6 私有树。四项原处理器回归仍测试默认路径。

创建时先准备 Dialog，原 GobEffect::SetVisibleAndCreateEffect 再设置父级、BeginWaiting。自然结束先原 Reset，下一次 active 更新才递减次数并回收。-1 按原无限重播，0 按原立即退役；不是额外的粒子定时器。

隐藏通过原 UpdateContent 保存世界 LTM、原 Stop(detach=true)、恢复世界矩阵，再从 active 转入 pending，并使 GOB 句柄无效。粒子继续耗尽。原 pending 在 remaining>0 时只减时间，即使减到零也要下一遍才回收。重复显示会 force Release 原 active 句柄；若旧对象已经 pending，新显示必须使用另一份实例，不能重置仍在耗尽的对象。

## CameraObject 宿主边界

`EffectSequence`、`EffectDialog` 和 `EffectPlayback` 可借用
`IEffectCameraObjectHostFactory`；factory 为每个 CameraObject 创建独立 host，owner 复用共享的
CameraObject 配置、生命周期、变换和属性算法。owner 负责对象状态、相机任务 facet、更新与退役；
host 必须真实管理 XML 文档、RenderWare 源帧/快照、当前 Dialog 相机上下文、队列事件和父变换。
未绑定 factory 或 factory 返回空 host 会立即抛错，不会将 CameraObject 当成可见 dummy。

当前 `EffectDialog` 的父 frame 仍是 CPU token/矩阵，没有可供 CameraObject 克隆与恢复的
RenderWare `RwCamera` frame；`GameCameraSystem` 也只提供数值相机状态。因此接口接线不代表有
可用的 production host，资源 CA11 在宿主和队列上下文接通前仍不可播放。

句柄含独立组编号和单调 ID，均为受检查 token，不含宿主指针；跨场景/旧 ID 不会误命中新实例。自然回收保留 CPU 实例，重播恢复原池的 position=(0,1,1)、rotation=0、scale=1 和缓存标志。现代缓存目前最多 1024 个槽，未接原按使用次数淘汰策略。场景清理释放 active、pending、缓存和 GPU；不是存档/读档机制。

## 平台与场景

Android 只负责读取用户 Effect.cpk、绘制公共粒子/圆柱、EGL 丢失后的重新上传。GPU 缓存按 Dialog token 分开；透明效果在世界、GOB、NPC 和玩家之后、屏幕淡入淡出之前绘制。

SceneObjects 的类型 8 分支读取原 GobEffectParameters，使用原 GOB 位置/旋转/比例挂接 EffectPlayback，并沿用原 ScriptObjectVisibility 及场景增删回调。无模型的特效 GOB 仅有变换根；不把它计为可绘制 Actor。

2026-10-29 修复碰撞系统已绑定时显示无模型特效 GOB 的报错：变换根不含碰撞几何，显隐回调不再尝试注册其模型碰撞。主机回归覆盖绑定碰撞后的显示、隐藏、零碰撞形状和特效生命周期。安卓 x86_64 无资产构建通过；模拟器真实新游戏从第 21 句继续，两次触发 `Jeffect001` 后执行 NPC 动作、移动和相机，进入第 22 句。未以画面对照验收特效，也未验证 Switch 实机及后续全章。

初始可见环境特效经 SupportIssue 预检后自动激活，不支持的引用类仍保留 initial_effect_pending 和具体原因。N01/H_076三组粒子及dummy Clump已接入；DistanceClip调用共享校验，默认半径1200。CameraStart非1现在交给共享原版概率算法及实际CRT随机流；真实非dummy Clump也已有实际资源绑定，具体特效仍需分别验证。Q01其他效果及完整章节未因此验收。

## 已验证

主机 59/59，包括新增场景类型 8 的原脚本显隐桥接，以及原句柄/Create/active/pending 四项默认接口回归。原 H_077 主机测试覆盖十任务自然回收、保持世界矩阵的停止、两次重播、过期/其他组句柄和清理。

安卓独立完整预览 effect_H077_playback：原 GobEffect 显隐驱动，471 帧按设备实际 float 时间步与命令在主机重新读取原包重放，全部报告数值差 0；两个 pending 重叠耗尽、缓存复用、后台 0.889 秒处冻结、EGL 1→2 和同进程切 Q01 两类实例归零通过。实际变化像素 8621，截图已目视。此预览证据属于 49C1 包/进程 3746；后续真实场景包需单独核验。

篡改 active 数量、任务顺序、pending 时间和父级矩阵均被核对器拒绝。Switch 章节入口已部署测试，音频首段视频失败正单独修复；此处生命周期设备证据仅属于安卓。

命令：verify-effect-playback.ps1 验证完整独立生命周期；verify-scene-effects.ps1 验证真实 CSB 的两次 Jeffect001。后者复用 verify-dialogue.ps1 的 CollectInputOnly 模式收集原 21 句实际输入，再独立核对后续原调用顺序、实际绘制与自然回收；输入检查点本身不充当场景通过结果。

## 真实CSB场景验收（2026-10-27）

最终公共宿主 APK 8ADD7F31…，模拟器进程8320：两段视频自然完成、21句原对白与实际输入、原调用顺序145次一致；两次 Jeffect001 分别有64/65个非零绘制帧，最大210/238三角形。两个生命周期均观察到十任务全部完成/删除，再自然回到缓存；第二次复用实例。最终停原273/giNpcEndAction，尚未接该等待。

核对器原先仅在非零绘制帧查 started==10，漏掉最后 HideobjTask 已隐藏、句柄下一遍才回收的帧。现对整个active生命周期要求finished、started/completed/deleted均10、十任务全部phase4且非live；绘制证据仍单独要求。缺失完成、零绘制和错误CSB调用三类负例全部拒绝。

同进程切Q01后粒子/圆柱实例均0。两次效果截图已目视；报告位于输出目录 emulator/scene-effect-{verification,comparison,negative-verification}.json。该证据不覆盖原SDK整体等价、初始环境特效或第一章后续战斗。


## librw 3D 提交接入（2026-11-07）

Linux 主后端的菜单 ZJM 和章节 EffectPlayback 已复用同一 EffectRenderer/Im3D 接口。
模拟、随机、原 GeoCylinder 生成器、显隐及调用顺序不变；GPU资源由后端工厂持有设备
lease，章节按原缓存 token 管理并随场景清理。特效材质/混合状态是平台无关数据，
渲染器不推进时间、不采随机数。Android/Switch 当前旧路径仍供未迁移平台使用。

16合同及2实际程序冒烟通过，GPU专项8图同输入逐字节一致，覆盖模型/颜色/UV/软alpha/
混合/隐藏/空提交和10002顶点。真实新游戏断点捕获240顶点、SrcAlpha/One的章节效果提交。
证据H:/PAL4/artifacts/librw-effects-20261106/。这是GPU迁移/调用链验证，非全章、原版
特效同帧或五平台验收。原版比较与剩余项见RENDER_BACKEND_MIGRATION.md。UI由其他
分支处理；本次不迁移UI，也不展开此前搁置的香炉缺陷研究。

## 2026-11-11 frame-cost attribution

`effects.advance` now contains `effects.active`, `effects.timers`, and
`effects.objects` scopes. Object updates additionally report particle, cylinder,
strip, billboard, sound, and nested kinds. Labels have static lifetime and no
event is emitted per individual particle. Scopes observe the existing call order
and do not change delta time, visibility, RNG or object retirement.

The Switch 0.3.2 baseline measured about 7.4 ms/frame in `effects.advance`,
nested inside `game.advance`. These added scopes still need device capture;
they are source changes after the archived 0.3.6 build, not part of that NRO.
Check dropped-event counts before interpreting the finer trace.

## Completion listeners (2026-11-11)

Finish notifications support one registration per owner and run synchronously
in registration order while the effect is still active. Dispatch snapshots the
registrations; unbinding takes effect immediately, and an owner rebound during
dispatch receives subsequent notifications only. Callbacks must not remove the
finished effect or clear or advance its group. The focused playback contract
passed on 2026-11-11, including mutation and duplicate-owner cases.

`SetLiveTarget` associates a named, live vector reader with one effect Dialog.
CameraObject target-position reads consult that reader on every query; stored
look-at and the existing external resolver remain separate. The reader must
retain its actor and is released on cache return or destruction. Cached Dialogs
do not retain targets from their previous effect. Original native CameraObject
and ThunderObject both query the Dialog facet as a vector; portable ThunderObject
is not implemented here. The focused playback contract passed dynamic reader
and cache cleanup checks; the original CA11 CameraObject contract passed two
changing target reads, stop restoration and zero host count. The actual actor
attachment owner now consumes this API. FinalHit task integration remains
outstanding; these tests do not establish complete combat behavior.

## Static ClumpObject effects

The portable effect owner loads original static Clump DFF geometry and its
original textures, including the ice model used by `H_XS001`. Position,
face-target, color, visibility and render registration use the reconstructed
ClumpObject facets. This path is limited to non-dummy configurations: for
`Attr_Dumy <= 0`, the original configuration branch is independent of the
effect system flag. The separately existing dummy path does not establish the
actual system flag. Clump animation, UV animation and MatFX are rejected until
their original behavior is bound. Cached renderer checkpoints containing a
ClumpObject are also rejected; they cannot restore a live model yet. The
original asset and GPU contract must pass on the target backend before treating
the rendering path as verified.
# Scene CameraObject composition

The chapter playback binds CameraObject hosts through the active render backend.
The librw backend creates the same real CameraObject adapter used by combat;
scene rendering applies pending camera overrides after setting the base camera
and before beginning the frame. The stable playback-facing proxy releases its
device factory during graphics suspension and binds the resumed device factory
before simulation continues. Live or cached CameraObjects currently prevent
graphics suspension and abandonment because their native frames cannot yet be
migrated. Empty factories do not block either operation.

`pal4_ca11_camera_object_contract GAME_DATA_DIRECTORY --scene-h082` loads the
retail H_082 document through PackageReader and exercises scene backend factory
creation, playback, camera override and GPU frame lifecycle. This is a focused
contract, not evidence of complete scene or platform equivalence.
