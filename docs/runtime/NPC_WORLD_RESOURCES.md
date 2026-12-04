# NPC 的原生世界资源

**后续更正：** 原普通场景NPC的加载模式为1，实际Clump不在World内。此前正式
SceneNpcs漏写该字段而误走mode0。现已修复为显式角色阶段，同时保留原生根、动画
和检查点。下文“正式章节由世界遍历提交”的概括为已撤回的历史状态；世界资源
测试现显式指定mode0，仅证明该受控分支。详见[NPC资源模式修正](NPC_RESOURCE_MODE.md)。

2026-11-08。正式 ChapterHost 现在向 SceneNpcs 提供 `NpcSceneResourceFactory`，
不再只提供动画消费者、在每次绘制时覆盖根矩阵。NPC 和 GOB 复用同一个既有
`SceneObjectResource` Clump/root/world 边界；没有另写世界树、包围球、动画或排序算法。
工厂声明只依赖模型类型和前置声明，上层不引入 GL/EGL/SDL 或 librw 类型。

## 事件与绘制

SceneNpcs 持有实际资源，动作/移动仍借用原 ActorPlayback。原43C960先调用位置和
旋转setter，再选择记录的默认动作；新资源也按此顺序发出共享 Frame-only 重建事件。
根重建继续调用现有 `RebuildActorRootFrame`／GameResourceManager 的游戏代码。
没有把完整 bounds、shadow、附着特效流程声称为已经接入。

初始化和脚本显隐继续执行共享 `GameArenaNpcItemCallbacks`／
`GameArenaScriptCharacterCallbacks`。它们的真实 AddClump/RemoveClump 现在调用同一
资源的 EnterWorld/LeaveWorld，保留重复显示时的 Leave→Enter，不根据最终布尔值猜事件。
SetMotionPosition/Rotation 在原调用点更新实际根；Model 读取缓存，用于距离/外观。

正式章节在 Camera begin 前准备 NPC 外观，随后由已有世界扇区遍历提交。同一已入场
NPC 不再在显式角色阶段重复绘制，也不允许 PrepareAnimatedNpc/DrawActor 覆盖其根或
调色板。几何延迟项继续进入原章节共用队列。未绑定世界资源的旧隔离消费者仍保留
原入口，便于既有动画事件的独立 SDK 对照；它不是正式章节的回退路径。

原667510在资源word6为0时不显式 RpClumpRender，与原NPC世界入场条件相配。
复核的43C960、51BB00、51CAA0、51CA00、5D3BC0、666550、6666E0、667510八个完整函数，
共2446字节与原始PAL4.exe和实际原版进程一致。这是函数及调用顺序证据，不是整帧验收。

## 退休与恢复

NPC 同时检查实际动画借用、世界句柄和原生状态，捕获后先冻结，再分离producer并退休
实际资源。移除成员时若出现分配失败，保持冻结和原检查点，允许再次完成剩余退休。
CPU NPC、任务、移动所有者及播放器都不重建。

ChapterRuntimeState 的既有 actor/world/global Frame 检查点同时保存 NPC。恢复工厂
借用已恢复的成员句柄；全体候选的模型、原生状态、成员和消费者验证完成后才统一
CommitResume，不重新播放显隐或根事件。中途失败的候选不移除尚未接管的世界成员。
后续 GOB 绑定失败会再次退休已经提交的 NPC，再释放候选 renderer。

意外上下文丢失使用独立 CanAbandonGraphics/AbandonGraphics，要求后端已通知丢失；
不能在已丢失的设备上调用普通状态捕获。正式 ChapterHost 的成功/失败/丢失清理均使用
这条接线。实时报告新增 world_resources，表示实际资源包装所有者数，退休时仍保留；
它不是当前存活GPU租约数。

## 验证与未完成范围

`pal4_npc_world_resources GAMEDATA N01|Q01 NEW_OUTPUT` 从原CPK加载全部五个NPC。
显式激活、移动和J01等待属于受控资源输入，不是AI或剧情回放。测试实际世界句柄、
成员/静态环境、重复显隐、移动、禁止重复绘制/根覆盖、失败重试、两个新Engine恢复、
隐藏恢复及之后真实入场。图像同时保存并排和绝对RGB相减图。

最终原版构造顺序曾暴露Q01测试的错误假设：初次HAnim更新和之后Frame树重算的
节点LTM可以有个位float位差，相同根位置不能直接要求这两段不同历史的球全同。
初始及移动返回阶段的实际关联球分别交给公开SDK球API逐位检查；成员ID/顺序、静态
环境继续严格比较，并要求相同移动事件序列重放后的球/成员全部逐位相同。
不修改球值、不放宽误差，不把数值边界检查扩大为完整原版姿态/事件历史验收。

`compare_npc_world_spheres.py` 比较SDK的实际输入和WorldAssociations球值，
其拒绝反例包括1位球差、不同输入、未知Atomic、重复关联及截断输出。
NativeActorState中的原Atomic未消费world-sphere缓存可能仍为零，不能把它当成实际
世界关联球。早期诊断的这份原始缓存输出保留，但不用于SDK验收。

最终五个NPC共960个公开SDK数值案例、2066条实际关联的球值全部逐位相同。
最后一次已分离producer退休保护修正后，重新采集的全部输入/关联文件逐字节相同，
因此复用已有SDK输出并再次严格比较，未重复计数。四组世界/隐藏恢复、两组既有姿态
回归及一组实际ChapterHost恢复图像全同。CPU合同还注入首次退休分配失败，验证冻结
与重试；球比较器六个正/反例通过。公共头文件在不链接后端的目标中编译通过。

Linux最终集成构建及静音离屏800x600主菜单/新游戏通过。Android x86_64最终APK
已安装并读回核验，正常菜单至N01第4句；实际world_resources=1，原生NPC=1。
同PID EGL1→2时完整NPC/脚本/随机/相机状态和画面保持，单步及恢复正常更新通过。
这是N01实际运行；Q01四NPC的正数世界测试来自Linux组件，不是Android青鸾峰/第一章
实测。Switch九条实际生产命令语法检查通过，无应用ELF/NRO。

证据根目录：`H:/PAL4/artifacts/librw-original-targets-20261107/npc-world-20261108`。
`production-audit.json` 索引源码、SDK、CPU、图片及各平台范围；最终组件目录为
N01-release、Q01-release和host-release，Android为android-context-release。
原始失败目录保留。原EXE同帧完整NPC画面/混合队列、阴影/附着及其它NPC渲染回调、
怪物世界事件、非空玩法/第一章、ARM64和设备性能仍开放。UI未迁移；Apple环境暂缓。
