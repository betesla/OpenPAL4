# ChapterHost 图形资源交接

2026-11-08。正式 AdvanceArenaLoad 现在把 ChapterSceneRenderer 的原生资源工厂
交给同一个 SceneObjects；不再只在诊断程序启用。UI 不迁移，资源仍在 C++ 中
从原始 CPK 读取；恢复使用已有 CPU 资源，不生成离线缓存或重新播放游戏脚本。

ChapterGraphicsHandoff 组合完整 ChapterRuntimeState、实际 MonsterSceneGraphics
检查点和宿主暂停边界。Suspend 在原上下文仍 current 时捕获全部 Frame/相机、
物件、内部主角、特效资源及显式怪物资源，然后退休实际绑定。冻结期间拒绝
AdvanceChapterHost、PrepareChapterRenderFrame、DrawChapterSceneModels 和新游戏入口。
游戏、音频、随机源、场景、距离对象、播放器仍属于原 owner。

Resume 先选择新设备目标，再恢复怪物和章节候选资源、完整 Frame 层及同一个
SceneObjects 资源绑定。只有全部成功才发布 renderer 和解冻；失败释放候选并保留
检查点供重试。墙钟动画起点/报告期限平移暂停时长，movement_frame 从恢复时刻
重新计起；脚本计时、模拟时钟和随机数不补跑。MonsterGraphicsRuntimeState 绑定
实际 SceneMonsterInstances owner，保留注册标志、CPU 帧缓存与原 distance 对象，
不是可移植存档。

Android Activity 在 onPause 中向 GL 线程排队 nativePauseGraphics，并等候完成，
再暂停 GLSurfaceView。超时/中断记录错误，不当作成功。surface 重建时有检查点
则恢复，不再 LoadArena/BindPlayer/UploadMonster 重放；异步媒体/音效回调排队，
输入、媒体命令领取和调试步进冻结，恢复后的正常帧才释放回调。1024 项溢出
进入明确终止状态，不伪造完成/自动继续。未提前捕获而意外丢失上下文时，必须
先通知后端 AbandonLibrwContext，再 AbandonChapterGraphics 安全拆除 CPU 成员关系；
没有精确恢复保证，要求重新启动应用。未通知的弃置必须在修改前拒绝。

验证工具 pal4_chapter_host_handoff 从原始 Startup/Q01 CSB 开始，只通过真实
MediaServices 命令/SkipMovie 完成令牌跳过两段影片，推进至 Q01/N01 首句对白。
使用正式 Prepare/Draw 入口，检查资源创建失败/重试、Frame 和内部主角完整状态、
同一游戏/场景/物件 owner、模拟/脚本/随机输出与实际图像。另做正常 StopGame，
重新从新游戏进入场景，再真正销毁宿主拥有的 SDL GL context、通知弃置和清理；
最终 Frame 分配为零。取图是测试端读取已结束的 GL 帧，不修改游戏渲染接口。

pal4_monster_checkpoint 使用原始 M01(8)/M02(12) 的受控可视化夹具，检查 20 个
实际怪物的状态、18 组画面、2 个保留的未注册标志和部分创建失败重试。
该夹具显式激活模型、固定动作/位置/相机并禁用 RNG/移动，不是 AI、裁剪或
主线通过证据。与原 EXE 的整帧/数值验收是另一道门槛，不能用恢复前后相同替代。

本轮证据目录：H:/PAL4/artifacts/librw-original-targets-20261107/chapter-host-handoff-20261108/。
所有图像比较附未配准的绝对 RGB 相减图，历史失败保留。最终构建/回归结果以
production-audit.json 为准。Android Q01/N01 已通过 x86_64 模拟器实际1→2→3代EGL生命周期验证，见
[Android实测](../history/android/ANDROID_LIBRW_LIFECYCLE.md)；其他场景和ARM64仍待验收。Switch 仅语法检查、不构建应用 ELF/NRO；macOS/iOS
按用户要求延期。第一章、机器任务/奖励组合、非预期 context loss 的精确恢复及
历史原版背部117像素差异仍开放。

## 最终执行记录

正式宿主从原 CSB 新游戏推进580步至首句对白，两段影片均通过真实跳过令牌结束；
Frame/主角状态、CPU对象身份、脚本/时钟/随机报告和恢复前后图像相同。
部分场景资源创建失败后不发布并可重试；正常 StopGame、重新新游戏以及实际
销毁借用的 GL context 后的通知/弃置/StopGame 均通过，最终 Frame 分配为零。

怪物20实例、18图像对、2个未注册标志、2次部分候选失败/重试通过。人工查看时
发现早期测试包围盒取值发生 C 数组退化/别名，导致相机过近；已改为独立
std::array并重跑，完整模型取景/状态/图像均通过。此修正只改测试，不改游戏。
monsters-framed-final 为最终记录；早期目录保留诊断，不能作为最终视觉证据。

内部双主角/特效三轮新 Engine 及既有物件/全局 Frame 回归通过。原版既有 held
观察记录的队列/空间关联数值比较 exact=true；本轮没有推进原版进程。
23项GL3回归22通过，历史背部117像素差仍开放，当前对上一native输出差0。
verified-images含26组并排图及绝对RGB差图，25组零差，仅历史背部一组非零。

Linux O2/符号j6全量构建、800×600静音离屏菜单和新游戏通过；Android x86_64
APK构建通过，SHA256 fb28cef0ad4379695c125530c9088d76a57c5adfb491048e6c6b88179ea72ff4。
ADB当前无设备，尚未安装/执行，也没有ARM64验收。Switch44源文件/45生产命令
语法通过，未生成应用ELF/NRO。生产源在构建前完成编辑，没有边构建边改源。

## 后续实际 Android 验证

同日已有原始CSB新游戏/Q01/N01首句对白的实际Android运行与两轮HOME/EGL重建
证据，不再只限APK构建。两轮同PID、模拟/脚本/玩家/随机/相机状态保持、暂停
像素零差、新renderer实际单步通过；正常运行恢复检查也通过。完整配置与失败
边界见[Android实测](../history/android/ANDROID_LIBRW_LIFECYCLE.md)。此前“未安装/执行”
是本文件上一阶段的历史状态，不能覆盖这份后续实测；ARM64/第一章仍未验收。

2026-11-08后续：SceneNpcs 的实际原生动画 producer 已纳入同一交接协调器，
候选资源恢复后重新绑定；后续物件绑定失败时先退休 NPC/主角候选消费者，再销毁
候选 renderer。实际 ChapterHost 合同现同时检查 NPC 报告、播放器身份和晚期失败
后的分离状态。详见[NPC 原生动画](NPC_NATIVE_ANIMATION.md)。

后续正式NPC改为完整世界资源：同一交接同时恢复实际Clump、根和成员句柄，不重放
显隐/移动事件。失败注入点移至NPC候选已经提交后的GOB查找，明确验证NPC和主角
均再次退休，再允许重试。意外丢失使用NPC独立Abandon接口，不在已丢失设备上捕获。
新宿主与两场景资源、SDK和Android证据见[NPC世界资源](NPC_WORLD_RESOURCES.md)。
