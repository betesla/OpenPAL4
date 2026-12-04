> **历史迁移记录（非现行构建指南）**：本文保留当时的工作树、CEGUI／RmlUi 和 GL3／GLES 迁移过程及验证证据；其中“当前”、默认选项和旧路径仅适用于原记录日期。现行架构见 [架构说明](../ARCHITECTURE.md)，平台入口见 [Windows VK](../../game/ports/windows_vulkan/README.md)、[Android VK](../../game/ports/android/README.md)、[Switch VK](../../game/ports/switch/README.md) 和 [R36S](../history/linux/README_中文.md)。

# librw 主渲染后端迁移

2026-11-10 NPC与全局Frame已接准备/提交协调：原生产者保持冻结至全局验证成功，
失败或CPU owner析构会取消候选并归还阴影身份。三端验证与剩余host域见
[NPC_FRAME_TRANSACTION.md](NPC_FRAME_TRANSACTION.md)。canonical player与SceneObjects等
完整host协调仍开放，不启用不完整的自动恢复。

2026-11-10默认章节NPC恢复工厂与显式全局阴影Frame入口已接通。CPU object快照保留
原shadow/hook/UV元数据，正式工厂复用真实canonical prefix；三端新Engine/context
恢复验收见 [CHAPTER_NPC_SHADOW_RECOVERY.md](CHAPTER_NPC_SHADOW_RECOVERY.md)。自动host
跨域事务及canonical player尚未启用，原保护继续保留。

2026-11-10 SceneNpcs显式组合批量恢复与实际canonical分配校验已接通；不放宽
actor-only或ChapterHost拒绝。多NPC验证定位并修复辅助相机未生成zScale/zShift的
错误读取，完整状态继续逐项比较。见 [NPC_SHADOW_BATCH_CHECKPOINT.md](NPC_SHADOW_BATCH_CHECKPOINT.md)。

2026-11-10补齐真实SceneObjectResource的主角色/阴影组合检查点、显式正常退休，
以及借用实际canonical prefix与导入world entry的prepared恢复候选。
批量/章节接线尚未启用，见 [SCENE_SHADOW_RETIREMENT.md](SCENE_SHADOW_RETIREMENT.md)。

2026-11-10 显式阴影全局Frame检查点三端通过：完整实际Frame集合、跨owner顺序、
新Engine/上下文重建后同端六对图像精确相同，各16项拒绝检查通过；章节接线仍开放。
本夹具跨后端整图差异仍失败，见 [SHADOW_GLOBAL_FRAME_CHECKPOINT.md](SHADOW_GLOBAL_FRAME_CHECKPOINT.md)。

2026-11-10 实际场景 owner 接管恢复：校验 main 完整检查点、规范分配身份和
带 provenance 的真实姿态源，接通 ActorResourcePose 独立根服务。三端入场/
离场、位置/旋转及资源续行的 main/shadow 数值与图像一致，错误 main 明确
拒绝。批量 SceneObjects/ChapterHost/global Frame 仍未装配，不放宽退休保护；
见 [SCENE_SHADOW_ADOPTION.md](SCENE_SHADOW_ADOPTION.md)。

2026-11-10 binding 恢复：规范数值条件与逻辑身份分离，mask 候选成功后才发布
新11..13字段；独立根服务须显式重绑，无 Enable/姿态/UV 回放。三端启用/禁用、
新身份、UV重映射及失败回滚通过。SceneObjectResource/ChapterHost/global Frame
装配和既有整帧门槛继续开放；见 [SHADOW_BINDING_CHECKPOINT.md](SHADOW_BINDING_CHECKPOINT.md)。

2026-11-10 mask 组合恢复：实际 actor/light、双相机及已发布 RGB 图像可共同
恢复，三端四角色冷/延迟/活动图像与续行通过，EGL/Android 包含实际 Engine/
context 重建。像素传输在独立后端模块保留 native 状态，不进入正常帧循环。
binding/global Frame/章节接线及既有整帧图像门槛仍开放；详见
[SHADOW_MASK_CHECKPOINT.md](SHADOW_MASK_CHECKPOINT.md)。

2026-11-10 actor/light 共同恢复：新增显式借用姿态资源快照，复用普通 actor
codec 与候选提交，恢复真实父根后才恢复 light。三端四角色冷/热状态与遮罩
恢复通过，EGL/Android 包含实际新 Engine/context；普通 actor 九次恢复及
实际 CSB ChapterHost 拒绝保护回归通过。mask/binding/global Frame 与章节
完整恢复、跨驱动/原版整帧仍开放，详见
[SHADOW_ACTOR_CHECKPOINT.md](SHADOW_ACTOR_CHECKPOINT.md)。

2026-11-10 light 组件检查点：三端实际四角色资源链通过，恢复后的 288×34 字
与当前同输入 SDK 全同；父 actor 根不一致、活动帧、退休和失效上下文继续拒绝。
重新挂接 light 的父根变化已由真实失败证明，完整 actor/light/global Frame
协调及章节恢复继续开放。未迁移 UI 或构建游戏包；详见
[SHADOW_LIGHT_CHECKPOINT.md](SHADOW_LIGHT_CHECKPOINT.md)。

2026-11-09当前阴影状态：限定BOX查询与真实场景owner已通过SDK/Linux/Android完整
对照；真实查询到共享投影数值闭环通过。新增原角色owner到Q01 BSP GPU集成，实际原版
相机/盒体一致，原留存93顶点全部9字与SDK/Linux/Android一致。SDL/EGL六图完全一致，
Android六图仍失败；原版六个遮罩阶段RGB全同。章节shadow owner激活、原版整帧和
第一章仍未完成。详见[真实世界阴影](SHADOW_WORLD_INTEGRATION.md)。

2026-11-09图像次序后续：两片组合诊断将角色差异定位到可独立复现的Atomic15/26，
当前及原版完整队列均26→15，历史即时为15→26。原版时刻29个差异组合中22个
有双回调证据的相对次序全部与当前一致；7个默认回调组合未据此验收。最新实际
资源工厂的120/301队列及14,381关联再次严格通过，未回退生产排序、替换基线或
关闭历史117像素门槛。原版同帧全组成仍待完成，详见[章节图像门槛](CHAPTER_IMAGE_GATE.md)。

2026-11-09 初始Machine显示已按原59A5C0/5A2850顺序接线：实际章节服务在构造前
准备，每对象在位姿后、世界注册前复用共享显示/触发函数。14项Linux/Android
报告逐字节一致；受控自动开箱三次librw Engine恢复及三组800×600图像/CPU状态
完全一致，均有并排与绝对RGB差异图。六条Switch及六条ARM64语法检查通过；
未构建NRO/APK，未迁移UI，原版整帧/第一章仍开放。详见
[MACHINE_INITIAL_VISIBILITY.md](MACHINE_INITIAL_VISIBILITY.md)。

2026-11-09 Machine帧入口：便携MachineFrame复用原59FEC0共享函数和实际主/次任务
容器，完成与LocalFloat同owner图像的任务更新→平台位移采样组合。10种受控分支、
320帧在Win32/Linux/Android输出逐字节一致，原16,384次队列回归不变；异常传播后
禁止重放半帧。IDA函数与规范EXE字节全同，Switch/ARM64各四条语法检查通过。
完整任务工厂、动画/场景/角色服务及type2 owner仍未接通，不记第一章或全帧图像
验收通过。见[实际组合范围](MACHINE_FRAME.md)。

2026-11-09调度复用：PC既有NativeScriptObjectRuntime的容器/生命周期分派已抽为
共享ScriptObjectTaskRuntime，原生层保留直接指针与memcpy，便携端使用真实typed
对象的逻辑内存view，不再需要另写Machine调度器。128组配置、16,384次队列更新
在Win32/Linux/Android跨存储逐字节一致；原生Machine/行为/脚本事件三个消费者
编译通过。这是抽取与存储适配验收，不是原EXE完整玩法验收。实际任务工厂、
LocalFloat owner和章节门槛仍开放。见[共享调度边界](SHARED_SCRIPT_TASK_RUNTIME.md)。

2026-11-09 LocalFloat跟随边界：新增便携逐帧服务适配，直接复用共享
GobLocalFloat::UpdateMachineAndActor，实际librw根资源新增Matrix-only操作并保留
最后才通知Frame的原顺序。六原DFF的48个受控跟随案例在SDK/Linux/Android
输出逐字节一致，7,200碰撞/根查询不变；任务失败禁止重放。完整Machine任务与
角色bounds提交仍需真实owner接线，type2未启用。图形后端/借用上下文检查通过，
五张章节图与前版全同，历史117像素门槛仍失败。详见
[LocalFloat逐帧适配及验证边界](LOCAL_FLOAT_FRAME.md)。

2026-11-09根旋转查询：已通过获准的隔离数学层补齐LocalFloat实际消费的轴/角度，
30,464数值输入与六份原始DFF的7,200根查询在SDK/Linux/Android逐字节一致。
ActorRenderer/SceneObjectResource读取实际Clump根modelling，完整资源状态检查证明
没有触发LTM同步；碰撞结果保持原样。Switch/Android ARM64各五条语法检查通过。
只覆盖轴/角度，不宣称完整SDK旋转中心API或LocalFloat任务owner已接通。
详见[根旋转查询与验收边界](ROOT_ROTATION_QUERY.md)。

目标平台为 Switch、Android、Linux、iOS、macOS。发布运行时不依赖原版 Windows DLL。
UI 层由其他分支移植，本任务不迁移 CEGUI 渲染器、布局或控件交互；保留既有 UI 供集成测试。
原始 EXE 与 DLL 只供原版对照工具使用，不进入移植运行时链接图。

实际章节角色阶段已进一步复用 PC 的 Player -> NPC -> Monster 连续分派，
修正此前 NPC/Player 顺序，并加入整组怪物渲染入口和提交计数；非空玩法 owner
仍待完整绑定。渲染侧 CollisionActor 回调已进一步回归实际 actor，图形服务
仅提供当前相机剔除和模型提交，避免让后端拥有游戏回调。原版字节证据、严格门禁和验收范围见
[章节角色阶段](CHAPTER_CHARACTER_FRAME.md)。

共享 ChapterHost 后续已将具体 GLES/MSAA 资源隔离到图形组合层，公共头和共享
章节实现不再调用这些具体类型。章节库现可在 PAL4_ENABLE_GLES=OFF 下独立编译、
链接并运行原始 CPK 合同；兼容图形服务由平台装配并单独链接。UI 未迁移；
边界和验证要求见 [Chapter graphics composition](CHAPTER_GRAPHICS_BOUNDARY.md)。

## 当前平台验收状态（2026-11-07，SDL/HOST 接线后）

| 平台 | 当前主要 3D 路径 | 已有证据 | 尚未证明 |
| --- | --- | --- | --- |
| Linux | librw GL3 / 借用 SDL2 上下文，默认 ON | 真实菜单/新游戏冒烟；固定 Q01；资源/设备合同 | 原 EXE 全画面一致、第一章/完整战斗 |
| Android | librw GL3 / HOST，默认 ON | API35 x86_64 模拟器实际菜单/新游戏至 N01；256-vector 驱动；ARM64 模块编译；EGL 合同 | ARM64 手机 GPU、完整章节及全范围 Surface 生命周期 |
| Switch | librw GL3 / SDL-owned HOST，源码默认 ON | ON/OFF 交叉配置图；关键源文件纯语法检查；共享 SDL/HOST GPU 合同 | 应用 ELF/NRO 编译/链接、真机驱动和性能 |
| iOS / macOS | 现有原生 HOST 接口可作为组合边界 | ES300/桌面330 共享接口与 shader 基础 | 专用平台工程、Apple 工具链/设备运行，不能以 EGL 合同替代 |

本轮没有生成 Switch 应用或部署真机，未改变“第一章通过或明确指定后再构建 NRO”的约定。
下文包含历史阶段验收，不能把旧阶段的待办或通过范围当成当前整体验收。

## 当前已落地的分层（2026-11-06）

```text
共享 Scene / Actor / 已求值 UV / ActorPlayback 矩阵 / 已求值粒子与圆柱
    → portable::RenderBackend / SceneRenderer / ActorRenderer / EffectRenderer / RenderDevice
    → LibrwSceneRenderer / LibrwActorRenderer / LibrwDevice
    → librw GL3 对象、状态、实例化、Skin/HAnim 与 Im3D 提交
    → SDL 适配器或 HOST 原生上下文提供者（借用宿主上下文与呈现）
```

公共接口 `include/pal4/portable/{render_backend,render_device,scene_renderer,actor_renderer,effect_renderer}.h`
只包含共享数据与标准 C++ 类型。相机向量/viewWindow为标准数组，非rw::V3d/V2d。
其中不出现 SDL、GL、EGL、RenderWare World 或窗口句柄。材质/UV/时钟仍由共享游戏代码
求值，后端只消费结果，不能引入第二套游戏时间或规则。

仅设备组合入口包含 `include/pal4/graphics/librw_scene_renderer.h` 并借用真实 World。
所有 GPU 对象仍由 librw 持有，必须先销毁场景资源，再停止设备。Build 保留事务替换约定。

原 probe 的场景桥、PAL4 shader、GPU角色和设备已迁至 `src/librw/`，分别由运行时目标
`pal4_librw_scene`、`pal4_librw_actor`、`pal4_librw_sdl_device` 编译一次。
完整 Q01 组合验证已通过 `unique_ptr<portable::SceneRenderer>` 调用相同实现。
probe/scene_bridge.h 仅保留旧合同名称的类型别名，不再保存第二份实现。
actor_bridge.h与device.h也只保留历史合同别名。`pal4_librw_backend`将设备与资源工厂
组合为游戏侧接口；场景/角色的设备lease保证GPU对象先析构，最后才销毁World/Engine。
游戏侧RenderDevice接口不暴露手动shutdown，避免提前退休仍被资源使用的设备。

合并主线`388520e7`后统一重编，8组GL3合同全部退出0。环境、场景+角色、完整UI组合
三份RGBA与提取前逐字节相同（changed_bytes均为0）。公共接口编译依赖检查没有SDL/GL/
EGL/RW头文件；本次Linux验证程序的动态链接检查未出现Windows SDK DLL依赖。
原版并排/绝对差异图及输出SHA256保存在本次证据目录。

后续角色/设备/工厂提取的统一重编与10组GPU合同全部通过，证据为
`H:/PAL4/artifacts/librw-runtime-20261106/runtime-validation/validation.json`。
真实ActorPlayback三组矩阵交接精确一致，三类非法姿态拒绝后CPU/GPU状态不变。
SDL已有上下文经历两轮设备初始化/关闭后宿主仍可绘制，窗口及宿主纹理保留，设备VAO释放。
工厂先析构、场景/角色继续绘制、最后设备lease释放后重建通过。四个公共接口的编译依赖
不含平台头，环境/角色/组合三份RGBA与提取前均逐字节相同；不代表原版全画面通过。

## 实际 Linux 主循环接入（2026-11-06）

Linux `PAL4_LINUX_LIBRW` 现默认 ON。SDL 宿主借用同一个已有上下文，
FramePresenter 提供 800×600 目标，外部输出按 4:3 留黑边。后端借用目标 FBO，
不拥有宿主附件；借用上下文的 present 不 swap，由宿主完成 UI/呈现后统一 swap。

`ChapterSceneRenderer` 管理世界、环境、场景角色和玩家资源；
`PrepareChapterRenderFrame` / `DrawChapterSceneModels` 复用共享相机、动作、显隐、
距离与材质生产者，提交真实 SampleFrames 矩阵，正常路径不逐帧生成 CPU 蒙皮顶点。
启用明确的 CPU 轨迹捕获时仍保留采样以供对照。时钟属于共享模拟，后端不推进剧情。
场景 ambient 初始化复用 GameArenaSceneResourceLoader::Load（IDA 0x518A40）
的白色环境光赋值；不是按截图拟合灯光。

统一构建后 12 项渲染合同退出 0，含借用 FBO/宿主状态污染恢复、动态材质恢复、
设备所有权与章节资源管理器。当前 Q01 环境/场景角色/UI 三份输出与此前基线逐字节一致。
实际 Linux 程序的菜单及 45 秒新游戏冒烟均退出 0；后者达到 Q01/N01 小山猪首句对白，
story=10100、29 次服务调用、脚本 suspended、GL error=0。测试显式跳视频，仅用于冒烟，
不改变产品默认行为；并未证明第一章或存读档通过。

证据根目录：`H:/PAL4/artifacts/librw-chapter-20261106/`。
权威清单为 `validation-final/validation.json` 与 `linux-smoke-final/smoke.json`。
`linux-product-ldd.txt` 是实际产品依赖；`public-header-dependencies.txt` 是含新增章节接口
的编译依赖。固定原版 Q01 对照见 `original-pair.png` 与
`original-absolute-rgb-diff.png`，绝对 RGB MAE=4.794625，未配准，视觉验收仍未通过。
`linux-new-game-n01.png` 为独立的真实游戏冒烟截图，不是同帧原版等价证据。

## 主菜单真实消费者接入（2026-11-06 后续）

Linux 创建实际 ChapterMainMenuUi 时传入平台无关 RenderBackend，ZJM 世界和透明云层
资源由 SceneRenderer 创建/绘制；原 CPK 的 UiWorld、相机、UV 求值、球心距离排序与
alpha cutoff 继续复用已有生产逻辑。旧 GLES 构建/移动端仍可显式不传后端，待平台接入后清理。
没有把粒子改到云层之后：顺序仍为 world → ZJM效果 → trans → CEGUI。

新增 RenderDevice::resumeAfterExternalDraw，是迁移期与旧效果渲染器交接的通用边界：
重建该帧的后端状态、相机、目标 FBO 和视口，不清颜色/深度、不 swap、不推进时间。
SDL/librw 适配层执行具体 API；菜单只调用通用接口。合同包含宿主修改 FBO/VAO/视口/
混合/剔除/贴图状态后的恢复、后方几何仍被既有深度遮挡及连续恢复无像素中心累积。
不是任意第三方 raw GL 状态、上下文丢失或多线程交接的全量保证。

菜单 Draw(0) 依然执行真实的粒子更新，不等同纯重绘。新增 Redraw 只重绘当前状态，
不调用效果 Advance 或 UI 时间推进；生产 Draw 语义不变。专项合同使用真正暂停重绘
验证逐字节一致，另测 UI 销毁/重建与实际 CEGUI 新游戏按钮，不覆盖伪造状态。

当前证据根目录为 `H:/PAL4/artifacts/librw-menu-20261106/`。旧 GLES/librw 并排和
绝对差异图属于迁移诊断，不替代原 EXE 验收，粒子随机时间亦未在不同进程间锁定。
首次统一 runner 实际使用 llvmpipe，跨驱动逐字节比较失败；记录保存在
`validation-software-diagnostic/`，未放宽断言或替换 D3D12 基线。

最终相同 D3D12/RTX 4080 SUPER 复测：15 项合同退出 0，Q01 三份 RGBA 仍与固定
硬件基线逐字节一致；实际菜单/45秒新游戏两项冒烟退出 0，菜单报告实际选择 librw，
新游戏再次到 Q01/N01 首句对白。权威清单为证据根目录的
`validation-final/validation.json`、`linux-smoke-final/smoke.json` 和 `integration-audit.json`。
实际产品动态依赖均解析，未见 Windows DLL；公共章节/渲染接口编译闭包无平台头。
原版 Q01 对照 MAE 仍为 4.794625，视觉验收保持未通过；菜单新路径还缺原 EXE 同帧
对照，不能用旧 GLES 对照或跨进程未锁随机时钟的图片差异代替。

## 3D 粒子与圆柱后端（2026-11-07）

EffectRenderState 从 GLES 头文件提取为平台无关数据，EffectRenderer 消费原模拟器已经
求值的顶点、三角列表、模型和材质。具体实现复用 librw Im3D 的 VBO/VAO/提交及现有
PAL4 材质 Shader；没有新建一套动态缓冲区渲染器，没有重写粒子模拟、随机数或圆柱生成。
纹理上传与材质状态作用域从 SceneRenderer 提取共用，避免第三份相同实现。

Linux 实际菜单的 ZJM 粒子和 ChapterSceneRenderer 的 EffectPlayback 粒子/圆柱都接入
createEffect 工厂，资源持有设备 lease。章节效果仍在世界/角色之后、屏幕淡入淡出之前，
菜单仍为 world→效果→trans→既有 UI。同帧不再需要菜单旧粒子交接；通用交接合同仍保留。
旧 GLES 仅供尚未接入新后端的平台及诊断，不作为 Linux 新路径的粒子消费者。

修复了实测暴露的 librw 边界：Im3D 绑定错误的 Im2D VAO、动态 VBO 固定 10000 顶点、
U/V 地址缓存比较写反导致 Clamp 未设置。补充与 Im2D 同样的借用 Shader override，
供 PAL4 材质使用，调用结束恢复。空/全隐藏绘制未绑定 Shader 时不能调用 uniforms flush；
适配层保留 dirty 状态到下一次真实绘制。GPU 合同覆盖隐藏和零 count，未用默认着色器
或伪造 draw 来掩盖空提交。

最终 16 项合同及 2 项实际程序冒烟退出 0。效果专项8图与同输入旧 GLES逐字节一致，
包含混合、UV/材质、模型变换、透明零 alpha、隐藏和空列表；实际 VBO 上传10002顶点，
GPU 分配360072字节，另测错误输入拒绝、纹理替换失败保留资源及工厂提前销毁。
Q01 三份历史图像仍逐字节一致，没有更换基线。

证据 `H:/PAL4/artifacts/librw-effects-20261106/`，最终清单为
`validation-final/validation.json`、`linux-smoke-final/smoke.json`、`integration-audit.json`。
实际新游戏 GDB 在预定断点确认 DrawChapter→DrawChapterSceneModels→DrawEffects→
Im3D 效果消费者，捕获240顶点、SrcAlpha/One、depth-test开启/depth-write关闭。
该断点仅作调用链观察，不计为剧情验收；正常退出的45秒冒烟另有证据。
公共接口用编译器 -M（含系统头）审计，无 SDL/GL/GLES/EGL/librw 头依赖。

这些同输入迁移合同不是原 EXE 特效同帧等价。原版静态 Q01 并排/绝对差异图继续保留，
MAE仍4.794625；阴影/特殊效果、真实圆柱场景、章节与五平台生命周期仍待完成。没有
迁移 UI、构建 APK/NRO 或声称 Switch 性能通过；按用户要求不展开此前搁置的香炉缺陷研究。

## 后续真实消费者迁移

1. 主菜单世界/透明云层已接入（见下段），继续 PTank/集合 billboard、圆柱、阴影、怪物真实消费者；保留
   原版调用顺序、显隐、透明排序及效果时钟。菜单/场景粒子及圆柱已接 Im3D；UI 移植由其他分支负责，媒体宿主仍需接入。
2. ChapterHost 仍含旧绘图 facade 成员，尚未完全分层；公共包含链已不再引入原生 GL/EGL/SDL 头（见文末）。UI 归其他分支，本任务继续清理 3D 消费者。所有消费者迁移后移除其 GPU
   上传/销毁成员及临时 legacy A/B 路径，不复制一套新的游戏规则。
3. 继续真实场景切换、leader 切换、存读档、第一章与战斗验证。正常设备重建合同不代表
   任意初始化失败回滚或上下文丢失恢复已完成。
4. Android Java/EGL surface 已接入 HOST 并借用现有上下文；继续实机 Surface 生命周期验证。
   Switch 已完成源码组合与配置图，仍需按构建门槛验证应用链接/真机；macOS、iOS 尚需平台工程与 Apple 环境。当前 pinned shader
   已加入 GLSL ES300 分支并用实际 EGL ES3.0 验证；仍不能由 Linux 成功推导 iOS 平台通过。
5. R36S 旧包保持显式 legacy 构建，待其固件 GL3 路径实测后再切换；Linux 通用入口
   默认 librw。没有生成或安装新 APK/NRO，也没有五平台完成结论。

## 验证与完成门槛

- 每次改动首先检查模块归属；不重写已有游戏规则或已被库覆盖的通用算法。
- O2、符号、j6；第一章通过前不主动构建 NRO，除非用户明确指定。
- 原版在 1600×900 副屏上使用 800×600 窗口，与跨平台版 side-by-side；测试静音，
  不抢焦点，不进入全屏，不在主屏弹出。offscreen GPU 回归可先运行。
- 保留相同输入、相机、动画时间与资源来源，使用内存对象/画面对照工具定位首处分叉。
  每次截图对照必须同时输出并排图与绝对 RGB 差异图，不做配准来制造一致。
- GPU 资源合同通过不等于剧情通过；Linux 通过不等于五个平台通过；原版工具链接原 DLL
  不等于移植产品依赖 DLL。检查最终产品的实际链接图、包内容和运行行为。
- 完成必须覆盖真实主循环、全部消费者、平台设备生命周期、无原 DLL 的可分发构建及
  对照结果；当前目标保持进行中。

历史功能证据见 `../ports/tools/librw_gl3_probe/README.md`；本次合并/提取证据目录为
`H:/PAL4/artifacts/master-merge-20261106/` 与
`H:/PAL4/artifacts/librw-migration-20261106/`。

## 公共设备层与原生上下文（2026-11-07）

`LibrwDevice` 统一 World/Camera、帧、FBO 与计时；SDL 子类只负责平台组合。
`LIBRW_GL3_GFXLIB=HOST` 通过 `HostGlContext` 借用 current 上下文、函数解析器和
实际 drawable 尺寸，不创建、切换、销毁窗口或上下文，不交换缓冲。
`graphics/librw_host_backend.h` 不引入 SDL/EGL/GL/librw 类型；资源 lease 使用公共设备。
`pal4_portable_chapter_renderer` 独立编译 3D 资源编排，无需 GLES/CEGUI，消费既有
共享资源与矩阵，不另写模拟。UI 控件、布局及 renderer 由其他分支负责。

公共设备和资源入口检查 current，Render 还要求 active frame。所有 GPU owner 必须
在原上下文仍 current 时释放；解绑/同上下文重新绑定已验证，真正 context-loss 尚未实现。
Android 新上下文不能直接销毁旧 GL 名称，两轮正常 Engine 重建不等于丢失恢复通过。

统一证据 `H:/PAL4/artifacts/librw-context-20261107/`：16 项 SDL 渲染合同、2 项实际
程序冒烟及原生 EGL 合同，清单分别为 `validation-final/validation.json`、
`linux-smoke-final/smoke.json`、`host-final/report.json`，总审计 `integration-audit.json`。
原生 EGL 在 ES3.1、RGB8/alpha0/depth16/samples0 下从原 CPK 加载 Q01，固定相机、
动画时钟和现有资源生产路径，环境/场景角色两图与 SDL 基线逐字节一致。初始 RGBA8/
depth24 差异独立保留，没有换基线或放宽断言。HOST 图不含 UI，不能当整屏验收。
原版 Q01 对最新 SDL 组合画面的并排/绝对 RGB 差异仍为 MAE4.794625，未配准，原版
视觉验收未通过。原生探针链接无 SDL/GLFW/Windows DLL；公共头以编译器 -M 审计完整闭包。

Android 真实 Surface/JNI 生命周期、其余 3D 消费者和第一章仍需完成；shader 门槛为
ES3.0/desktop3.3（后续已验证 ES300 分支），iOS 尚未实际构建验收。用户暂无 Apple 环境，保留 macOS/iOS 目标，
先推进现有设备。未构建 APK/NRO，桌面 GPU 测试不证明 Switch 60FPS。
复现见 [HOST 合同](../../tools/portable/librw_host_probe/README.md)。

## Android 接线与上下文丢失退休（2026-11-07 后续）

本节更新上文“真正 context-loss 尚未实现”的阶段状态。新增平台组合入口
AbandonLibrwContext：宿主确认原生上下文失效后明确通知，后端不可逆地拒绝提交，
旧 owner 仍通过 librw 正常析构释放 CPU 存储，但 GL3 销毁路径不调用失效上下文。
全部旧 lease 退休、Engine 到 Dead 后才允许新设备；不替换全局函数表为生产 no-op，
不泄漏旧 CPU 对象、不保留旧 GL 名称，也不把普通 unbind 自动当成 context-loss。

实际 EGL 测试在 Q01 帧内通知、销毁原上下文、建立不共享新上下文，然后才清理旧
ChapterSceneRenderer/Backend。监测删除和状态入口调用数为零，新纹理/缓冲/VAO/
program 保留；复用 CPU arena/player/clip 重建 GPU 后环境和角色两图再次逐字节一致。
GL3 Geometry 原析构误用 glDeleteBuffers 处理 VAO，现使用 glDeleteVertexArrays；
这修复正常退休的命名空间错误，不改变绘制算法。

Android 默认 PAL4_ANDROID_LIBRW=ON，直接借用 GLSurfaceView 的当前 EGL 上下文。
正常主菜单 3D/章节世界、环境、GOB、NPC、玩家和 EffectPlayback 接共享 librw 消费者。
原游戏 UI 保留已有实现；小地图仅改包含 CPU 数学头，避免聚合 rw.h 带入 GLAD 冲突。
旧 GLES 仍用于诊断预览及尚未迁移消费者，OFF 可作显式诊断回退，不宣称完全删除旧路径。
onSurfaceCreated 在重建时先通知旧后端，退休 UI 持有的 3D/章节 GPU owner，再建立新后端，
只重建 GPU 资源，保留共享游戏状态。Activity 退出在 GL 线程停止后走同一 CPU 退休路径。

Android x86_64 原生库已编译通过；实际 Surface 生命周期、画面对照与第一章仍待设备运行
验证。原生 EGL 合同不代替 Android 真机验收。新增证据根目录：
H:/PAL4/artifacts/librw-context-loss-20261107/。Apple 与 Switch 的已有验证限制不变。

最终构建补充：已生成无游戏资产的 x86_64 调试 APK，并核对包内原生库 Build ID 与
当前 O2+符号构建一致，许可证存在，动态依赖无 SDL/GLFW/Windows DLL；详见证据目录
android-audit.json。另以 NDK arm64-v8a 交叉编译公共后端和章节资源模块，ELF 头确认
AArch64；它不是完整 ARM64 手机 APK。模拟器进程仍在 WHPX 初始化、ADB offline，
因此 Android 实际运行与 Surface 恢复尚未验收。现有 16 项 SDL 合同、两项实际程序
冒烟和增强后的原生 EGL 丢失/重建合同全部通过，integration-audit.json 为总审计。

## ES3.0 能力边界（2026-11-07 后续）

该阶段更新此前 ES3.1 shader 门槛：后端加入 GLSL ES300 声明，ES3.1+ 保留 ES310，
桌面保留 GLSL330。HOST 默认请求 ES3.0，仍先核对真实 API/版本再加载函数表。
未重写材质、光照、蒙皮或粒子算法，上层接口不增加平台分支。

原生探针新增 es30 模式，强制并核实实际 ES3.0、选择 ES300；对原 CPK Q01 环境与
角色两图、Scene/Im3D 及销毁上下文后重建使用原有严格断言。另关闭可选各向异性扩展，
已证实修改前会在初始化产生 GL error1280。现按实际扩展能力保护查询和采样参数，
缺少扩展时上限为1，不伪造支持；删除无消费者的重复查询与静态变量。

证据根目录 H:/PAL4/artifacts/librw-es30-20261107/，保留修改前失败报告；最终合同
分别为 host-final（ES3.1）、host-es30-final、host-no-anisotropy。并排/绝对 RGB
差异图继续与同一个 SDL/原版输入比较，不能把本次 API 验证当作原版画面或 Apple
平台通过。Android 实际运行、剩余3D消费者、第一章和五平台验收仍开放。


最终验证：16项既有渲染合同、2项实际程序冒烟，以及 ES3.1 / 实际ES3.0 / 无各向异性
扩展ES3.0 三套原生合同全部通过。每套环境/角色图在上下文销毁重建后仍与固定SDL
基线逐字节相同；总审计 integration-audit.json 保存实际版本与扩展标志。固定原版
Q01 组合画面的绝对RGB MAE仍4.794625，未改变视觉验收状态。所有对照都有并排和
绝对差异图，没有配准或改golden。Android x86_64 APK及ARM64后端/章节模块再次构建
通过，无游戏资产APK和动态依赖审计见同目录android-audit.json。APK仅供x86_64
模拟器；Android实际运行、Apple构建及五平台验收仍未完成。未构建NRO。

## 怪物图形 owner 迁移（2026-11-07 后续）

MonsterSceneGraphics 公共头移除 GLES 类型，仅依赖共享 Actor/Distance/RenderBackend。
核心目标可在 PAL4_ENABLE_GLES=OFF 下构建；GLES legacy 仅为条件编译的私有回退。
Upload(RenderBackend&) 通过现有 ActorRenderer 创建实例资源，Draw 消费真实 Playback
SampleFrames、实例变换和已有 AtomicDistanceInstance 的材质结果，不生成 CPU 蒙皮顶点，
不推进动画、不另建随机源、不重复编写怪物行为。上传先建立全部资源再发布，部分失败
保留旧画面；碰撞/淡出借用的距离 owner 不随 GPU 重建替换。平台先通知后端 context-loss
再调用 Abandon，随后可借用新后端 Upload。ChapterHost 按现有 scene_renderer 选择同一
共享工厂，空场景也走正常生命周期。

现有怪物图形测试的原始 CPK/共享 actor 调度夹具已提取为 monster_render_fixture.h，
新增 HOST 合同沿 MonsterSceneActor::Render 的实际共享调用链绘制 M01八只/M02十二只。
该夹具明确设置原点/Z01/活动值和拟合相机，视锥回调为受控可见，不执行 AI/障碍/RNG；
不能当作实际入洞或原版视锥验证。原旧夹具残留已移除的2.f绑定参数，已按当前绑定结构
删除；生产半径/碰撞算法不变。原GLES测试复用相同夹具并独立复测。

合同检查真实绘制、时钟不变、失效/注销句柄、当前实例变换、部分上传失败保留资源、
正常重传以及真实上下文销毁重建后的图像精确一致。旧GLES参考渲染器只进入独立的
测试目标，不进入无GLES的怪物运行时模块。20组旧GLES/librw并排及绝对差异图保存在
H:/PAL4/artifacts/librw-monsters-20261107/，它们不是原EXE画面验收：RGB MAE约
0.0013～0.2761，透明叶片有可见差异。旧路径固定0.1 alpha cutoff及透明draw重新排序，
librw保留自己的原子/材质提交和默认alpha状态；尚未对这些差异完成因果归因。

已从固定原版主帧抓取JSON重新审计768个800x600提交，捕获无失败/溢出，其中748个
开启深度读写的提交使用alpha GREATER/ref0。原始JSON SHA256为
4b9ca6d374aa894d476513875b9811a18d786ac4e8e5656db9fb18211a2e4dd0，摘要保存在
original-main-render-states.json。该数据不是M01/M02怪物分组证据；下一步需以实际原版
状态及同帧几何确认透明/alpha语义，不能调新后端去迎合旧GLES截图。

ChapterHost 非空怪物场景门禁仍保留，缺少真实生产渲染/视锥/碰撞服务不能绕过。
本轮只接图形owner和资源工厂，不新增简单遍历来取代原渲染调度器。UI迁移范围不变。


### 缺失顶点颜色流的上下文状态泄漏

本批曾在 monsters-current.log 出现一次 M02 上下文重建后图像不相同，保留该失败记录。
增强逐实例恢复截图后，又构造了可重复失败的宿主属性污染测试：M01/M02 原始几何
标志0x77不含PRELIT，librw蒙皮着色器仍读取in_color。OpenGL通用属性值属于上下文，
与VAO无关，且启用数组的绘制后该值可为未定义。原setupVertexInput没有为缺失颜色流
提供值，显式设置通用颜色为(0.25,0.75,0.5,0.125)会使M01/0稳定变色。

修复位于librw的gl3render.cpp：每次几何提交若无ATTRIB_COLOR，显式提供标准默认值
(0,0,0,1)。每次提交处理，不能只在创建上下文或帧开始处理，因为此前网格也会改变
该状态。没有改网格颜色、动画、着色器或材质公式。before-attribute-poison并排及
绝对差异图、monsters-attribute.log保存修改前证据；修复后相同污染断言及20实例的
上下文重建图像断言通过。原间歇失败和多轮复测记录保留，不以重跑通过抹除失败。

最终复验：修复后16项渲染合同、2项真实Linux菜单/新游戏冒烟、ES3.1/实际ES3.0/
无各向异性扩展ES3.0三套原生合同、原legacy怪物合同及新20实例合同全部退出0。
另3轮20实例压力测试均通过通用颜色污染与真实上下文销毁重建的精确图像断言。
final-steps.json记录逐阶段退出码及原生可执行文件SHA256；integration-audit.json
核对当前二进制、图片、平台无关公共头闭包和无GLES怪物archive未定义符号。
Android x86_64原生库和ARM64模块已重编并审计，见android-arm64-build-audit.json。
没有新增APK/NRO。历史间歇失败及污染复现保留，原版视觉验收仍未通过：20组旧GLES/
librw并非逐字节相同，最大RGB MAE0.2760715；固定原版Q01 MAE仍4.794625。

### 严格 alpha 比较接入（2026-11-07）

librw 原来只有 ALWAYS/GREATEREQUAL/LESS，没有严格 GREATER；这会让alpha0
在GREATER/ref0条件下仍写深度，挡住后面的几何。新增值3，不改变既有枚举值。
GL3普通uniform与UBO写入路径均补严格下界标记；本轮运行实际覆盖普通uniform路径。
D3D映射也补GREATER，但没有编译librw D3D后端，不将其列为运行验收。

PAL4 SDL/HOST工厂默认采用原版主帧捕获的GREATER/ref0。裸Device默认不变。
旧Q01回归显式设置original_alpha_test=false来保留原历史输入；生产默认使用true。
chapter_contract的original-alpha选项单独导出当前默认状态的三张图，不拿旧golden
覆盖或放宽成“原版通过”；HOST可用同选项对这些新SDL结果做精确恢复验证。
场景/特效自定义管线仍保留已有cutoff/排序，并恢复调用前状态，尚不能据此认定
全部透明效果与原版一致，也不把主帧统计冒充M01/M02怪物特定状态证据。

独立隐藏system D3D9测试与原生EGL测试各覆盖96组：4种比较、3种ref、8种alpha，
检查近处透明片元是否错误遮挡后方几何。修复前14组失败；修复后96组均通过。
API测试、原始CSV、旧失败、原版状态来源、后续跨后端图像均保存在
H:/PAL4/artifacts/librw-alpha-20261107/。D3D9探针说明见
../ports/tools/d3d9_alpha_oracle/README.md；这不是整个原EXE画面验收。

构建时发现Windows CRLF源码被shader Makefile嵌入生成C字符串导致编译失败，
已在输入阶段去除CR并重新生成两份header inc；失败日志保留。Apple环境暂缺，
按用户选择继续现有设备可验证部分，不用通用EGL通过替代Apple实测。

本轮最终复验：16项SDL合同、2项真实菜单/新游戏冒烟、ES3.1/ES3.0/无各向异性
三套HOST合同、20怪物实例及旧GLES合同均退出0；新默认状态SDL与ES3.0 HOST的
Q01环境/人物两图逐字节相同，重建后恢复一致。96组GL与system D3D9的接受/丢弃
CSV逐项一致。Android x86_64原生库链接及ARM64模块编译通过，动态依赖无原Windows
游戏DLL/SDL/GLFW；这不是Android设备运行验收，也未构建APK/NRO。
LF/CRLF输入生成shader inc完全一致且与签入文件相同。

原版Q01同固定输入整帧RGB MAE为4.7967076389（历史状态4.794625），未获视觉改善，
不能把正确的alpha边界解释为整帧等价。新旧状态三组并排及绝对RGB差异图、当前对原版
并排/差异图均单独保存，没有替换历史golden或移动图像配准。原版视觉验收仍为false。

## Switch 源码接入及共享 SDL 组合（2026-11-07）

Switch 入口现以 PAL4_SWITCH_LIBRW=ON 为默认源配置，使用 librw GL3/HOST。
SDL 仍创建/持有唯一 ES3.0 上下文；librw 不创建窗口、切换上下文或执行 swap。
章节世界/环境/GOB/NPC/玩家/EffectPlayback 与菜单世界/云层/ZJM 效果都使用现有
RenderBackend 工厂与共享消费者。CEGUI 渲染器、布局和交互未迁移。

新增 sdl_game/librw_backend.{h,cpp} 只在平台组合层把 SDL 当前上下文交给已有
HOST（Switch）或 SDL2（Linux）设备。回调 user 使用真实 SDL_GLContext 身份，
不借用工厂栈变量；同窗口换另一上下文也会拒绝绘制。没有新增窗口/设备所有权。
librw_chapter.cpp 提取 Linux 既有的 ChapterHost 工厂及当前 FBO 绑定，不增加游戏
渲染规则。Linux 与 Switch 主入口共用；上层 ChapterSceneRenderer 不接触 SDL/FBO。
后端必须晚于 ChapterHost/资源/回调销毁，而 SDL 上下文最后销毁，入口声明顺序已对应。

PAL4_SWITCH_LIBRW=OFF 选择原 legacy-GLES 应用路径及 RW_NULL 辅助库，供明确对照。
build-switch.sh 记录该开关到已有配置参数缓存；O2/-g/-mtp=soft/LTO OFF 保持。
网络性能报告新增 render_backend，以实际 scene_renderer 是否存在判断选择。

边界：本轮 Switch 仅源码接线与交叉构建图配置，不编译/链接应用 ELF、不转换 NRO、
不部署或重启真机。第一章通过或用户明确要求后再进行 Switch 应用编译验证。
Linux/SDL HOST 的成功不能代替 Switch 编译、驱动与帧率验收。
证据根目录 H:/PAL4/artifacts/librw-switch-host-20261107/。

本轮验收完成：SDL-owned HOST 使用隐藏800×600实际ES3.0上下文，通过精确上下文
身份拒绝、资源lease晚于工厂、两代Engine重建和图像一致测试；Linux真实菜单与45秒
新游戏冒烟均退出0且script未failed/GL error0。共享ChapterHost绑定在固定Q01输入下，
历史alpha与当前alpha两组共六张RGBA与提取前逐字节一致；每组并排/绝对RGB差异图已保存。
当前alpha对原EXE仍MAE4.7967076389，视觉验收false。

Switch ON/OFF配置均通过，构建图核对HOST与RW_NULL分支、O2/-g/软TLS/无LTO。
使用真实devkitA64对main、SDL适配、章节绑定、HOST设备、工厂与GL3设备共六文件执行
-fsyntax-only，均通过；不产生对象、应用ELF或NRO，不是完整链接和真机验收。
最终主入口另在移除场景前冗余GLES BeginFrame后重做纯语法检查，通过。
Switch原4:3 FramePresenter保持800×600，输出继续留边，不拉伸。

最终清单：H:/PAL4/artifacts/librw-switch-host-20261107/integration-audit.json。
早期/root目录权限失败、CEGUI缺路径、旧生成图漏新源导致的链接失败均保留日志；
指定现有已验证CEGUI源码并显式重新配置后再完成上述验证，没有删除失败证据或放宽图像断言。
OFF图初审误把上游无条件列出的gl3device.cpp文件名当成GL3启用，已改查实际RW_NULL/
RW_GL3/LIBRW_HOST编译宏及应用适配源，说明保存在switch-audit-fixture-note.txt。

## ChapterHost 原生头边界清理（2026-11-07）

保留的 GlesRenderer/GlesOverlay facade 公共声明不再包含 GLES 头，私有句柄存储使用
固定宽度标准类型；原生调用与GL类型只在具体源文件出现。SceneMultisample 的原生
Begin/Release/Resolve 实现从公共头移至 scene_multisample.cpp，由原 GLES 适配目标
统一编译。移动保留原采样数选择、目标恢复、resolve/scissor与Abandon行为，不改变
默认单采样，也没有重新实现librw或游戏算法。需要原生读回/绘制的SDL组合与GPU探针
自行包含GLES头，不能再依赖ChapterHost的传递包含。

新增 pal4-render-public-header-test，不链接渲染器、不继承其原生包含路径，覆盖完整
ChapterHost及公共渲染/章节/怪物接口。CPU-only编译通过；故意预先包含GLES头时明确
失败。另用编译器-M核对包含系统头的完整依赖闭包，不含SDL/GL/GLES/EGL/librw头。
本轮证据目录 H:/PAL4/artifacts/librw-header-boundary-20261107/。

边界：这清理了公共声明中的原生API泄漏，不是已经删除旧facade、ChapterHost所有GPU
成员或旧GLES链接。librw仍是各主要入口的新3D路径，旧路径及Android诊断预览暂留；
CEGUI/UI迁移范围不变。剩余消费者接完后再退休相应旧实现。

本轮最终复验：公共头门槛可执行程序仅依赖libc；SDL16项渲染回归、2项真实菜单/新游戏
冒烟、剔除与旧/新20怪物合同、原生上下文销毁恢复及96组alpha测试均通过。包含源文件
移除后的SceneMultisample在原生archive中Begin/Release/Resolve各只有一个定义；三个
方法体与HEAD原实现除缩进外一致。旧单采样/4x及目标FBO恢复的既有GPU断言随实际
VerifyWorldDepthContract执行。没有改变产品默认采样数。

当前默认alpha的固定Q01三图与清理前逐字节相同，SDL/HOST环境/人物两图亦相同，
每项保存并排及绝对RGB差异图；原EXE整帧MAE保持4.7967076389，视觉验收仍false。
Android原生库/ARM64模块/两架构公共头门槛编译通过；两个独立Android探针经NDK
纯语法检查通过。Linux菜单/教程独立目标完成编译链接，未扩展为本任务的UI行为验收。
Switch主入口、章节绑定、旧GL绘图/overlay、多重采样、GPU合同、场景探针及公共头
门槛共8源文件通过真实devkitA64纯语法检查，没有对象/应用ELF/NRO输出或部署。

公开头变化暴露的菜单/怪物探针传递包含编译失败保留日志，修正为探针自行包含GLES后
仅重跑受影响阶段，原失败记录未删除。最终权威清单为上述证据目录的integration-audit.json，
其中final-steps.json保留首次原生构建失败，native-steps.json是补齐独立包含后的成功阶段。

## 世界材质过滤准备接通（2026-11-07）

本轮定位到真正的原版分叉：ArenaSource原包BSP与环境加载遗漏GameWorld材质过滤
准备，漫反射一直沿用三线性默认值；原版主世界阶段实际为LINEAR/mipNONE，光照贴图
保持mip过滤。现复用共享GameWorldMaterialParams/RwMaterialFlags，提取原构造默认
模式表并接到真实Scene纹理引用，GL3继续由librw负责具体采样/纹理对象，不做全局覆盖。
六种原版过滤模式完整映射；现有世界/环境消费者在GPU上传前准备，UI/角色/特效规则
不变。详细代码边界、原EXE/IDA证据、测试和新旧基线见[世界材质过滤](WORLD_MATERIAL_FILTERING.md)。

固定Q01对原EXE全帧RGB MAE从4.7967076389降至1.6097159722（66.4%）；没有图像配准。
SDL/HOST两张生产状态图逐字节相同，17回归、真实菜单/新游戏、六模式GPU检查、
原包Q01/N01、三项原共享测试及Android/ARM64编译通过。旧三线性golden保留，新
linear-world-regression-baseline带显式输入与原版状态证据清单。它不是整帧原版等价。
本轮证据H:/PAL4/artifacts/librw-world-filter-20261107/integration-audit.json。
整体及原版视觉验收仍未完成；没有新增APK/NRO部署。

新增过滤器已纳入标准runner，最终17项均通过；独立版本基线复验记录为integrated-validation.json。
Switch本轮14个受影响源文件通过纯语法检查，未生成对象或应用ELF/NRO。

## 离屏目标与正交相机前置能力（2026-11-07）

新增平台无关 RenderTexture、后端创建/设备选择入口与显式平行投影，具体
CAMERATEXTURE/ZBUFFER 和投影数学继续复用 librw。公共对象保留设备租约，
设备仅保留已选资源，避免循环引用；完成离屏 pass 不交换窗口。
实现、生命周期约束、验证及未完成阴影接线见 [离屏目标](RENDER_TEXTURE.md)。
这项工作不表示角色阴影已接入或原版整帧等价。Apple 环境目前不可用，优先
验证现有 SDL/EGL、Android 编译及 Switch 纯语法路径。

本阶段最终验证：18项离屏图形回归、SDL/EGL ES3离屏目标及真实上下文丢失/重建、
Linux实际菜单/新游戏、Android x86_64/ARM64编译通过；Switch17个源文件纯语法
检查通过，未生成应用ELF/NRO。审计：
H:/PAL4/artifacts/librw-render-target-20261107/integration-audit.json。

## 原版阴影纹理处理适配（2026-11-07）

RenderDevice增加平台无关的降采样及往返滤波入口；直接复用CameraTexturePass的
原版游戏流程，librw adapter只翻译真实raster/camera/状态与Im2D顶点。独立D3D9
对照定位并修正半像素转换造成的顶部漏行。详见[纹理相机处理](TEXTURE_CAMERA_PASS.md)。
这仍不代表生产角色阴影或整帧验收完成。

## 原包角色阴影资源与遮罩（2026-11-07）

新增原CPK阴影DFF/纹理独立加载，显式绑定主HAnim索引域与真实矩阵，保留阴影自身
帧树；角色/场景/特效共用librw纹理上传。RenderDevice的普通RGB遮罩入口直接复用
CameraSceneFrame的原版清屏/模型/反相流程，并恢复相机/目标/混合运算状态。
实际连续角色资源验证复现并修复librw删除FBO时的绑定缓存失效问题。
实现与尚未完成的生产接线见[角色阴影遮罩](ACTOR_SHADOW_MASK.md)。
这不是角色阴影或整帧原版等价验收；旧的ActorResourceFrame拒绝门仍保留，直到
HNT前后回调、实际光源/相机、动画生命周期与地面投影已绑定。

本阶段最终20项图形回归、角色CPU/共享相机测试、8张SDL/EGL遮罩、12组独立D3D9
纹理处理及Linux真实入口通过。Q01生产图像逐字节保持原基线，实际PC原版RGB
MAE仍1.6097159722；Android两架构编译、Switch26源纯语法检查通过。原版EXE与
活动IDA的来源差异已核对并记录，不改EXE/IDB。权威审计：
H:/PAL4/artifacts/librw-shadow-mask-20261107/integration-audit.json。

## 原版HNT与实时阴影标志（2026-11-07）

复用ClumpManager、TextFileScanner与CameraAtomicUserData现有重建函数，读取原始
Common/rpHookNameTable.hnt松散资源。前清除、后置位0x60，保留HNT例外和原版
userdata索引行为。librw按原几何映射更新真实GPU批次，拒绝改变顶点格式。
详情与验证边界见[阴影Atomic标志](SHADOW_ATOMIC_FLAGS.md)。生产owner调度、
实际光源相机、动画生命周期和地面投影仍待绑定，不能视为原版阴影验收完成。
本轮证据目录：H:/PAL4/artifacts/librw-shadow-flags-20261107/。

## 原版阴影相机计算接入（2026-11-07）

RenderBackend增加平台无关ShadowCamera工厂；librw实际持有camera/frame与引擎租约，
复用原版CopyFrame、UpdatePosition、UpdateTarget、裁剪和范围计算，保留局部矩阵与
LTM的区别。匹配SDK快照与新增真实CPK遮罩验证见[阴影相机](SHADOW_CAMERA.md)。
这仍不是生产光源/完整相机资源owner、地面投影或原版整帧验收。

## GPU根帧与原版阴影光源（2026-11-07）

所有真实GPU批次共用ActorRoot，阴影方向光源沿用原GameResourceManager初始化规则，
挂到同一根帧并向ShadowCamera提供实际局部/世界矩阵。librw既有旋转入口补充PAL4
舍入选项，修正度弧换算与1−cos的舍入差异；未新增私有SDK数学算法。详细所有权、
SDK对照与生产边界见[阴影光源](SHADOW_LIGHT.md)。

## 原版遮罩流程组合与资源所有者（2026-11-07）

新增纯接口ActorShadowMask所有者，组合实际GPU阴影模型、光源、相机和遮罩表面。
RenderScene的原游戏函数控制前后回调、绘制、降采样和滤波顺序，未另写近似流程。
详见[原版遮罩组合](ACTOR_SHADOW_SEQUENCE.md)。完整CameraRenderObject与主线
GameResourceManager接线、原世界地面投影仍未完成；盒查询扩展提案等待用户选择。

后续已取得实际原版六张阴影中间目标。相同原版相机/根矩阵/C01时间重放的初始
64×64遮罩仍有14像素差异；原版遮罩作为输入时，降采样及四次滤波输出RGB全同。
已将首处分叉缩小到角色剪影生成，不能视作整个阴影通过。工具、差异图和边界见
[原版阴影阶段对照](ORIGINAL_SHADOW_COMPARISON.md)。

进一步对照实际原版133个节点后，发现当前共享采样与librw原生HAnim均未逐位
通过；直接提交133个原版节点矩阵后，遮罩仍是同样14像素差异。动画数值缺口
与本次图像分叉不能混为同一原因。生产采样未贸然更换，诊断工具现保留实际
skin draw的GPU uniform及三种姿态输入的独立报告，详见同一专题后续章节。

最终已在原EXE 788A09三角形解码指令确认漏交换前两个顶点的资源边界错误，修正
后正常采样的六张阴影阶段图与原版RGB全同；上两段14像素为修复前历史。131个
主模型与40个shadow geometry的有向拓扑验收通过，Linux实际新游戏和Android EGL
重建也已复测。固定原版整帧MAE仍1.607648611111111，不能宣称完整画面/主线通过。
生产阴影owner、地面投影和动画数值缺口仍见专题当前结论。

## 原 BSP 结构保留（2026-11-07）

原 CPK 内存加载现在保留不可变 world/plane/sector 几何与碰撞树，实际渲染网格
从这些数据生成。Q01、N01 和 ZJM 的全部保留结构与匹配 SDK 逐字节一致。
详见 [BSP 数据所有权](BSP_WORLD_SOURCE.md)。本轮没有新增 BOX 查询算法，
原版地面投影与生产阴影接线仍未完成。

原包材质名的空格传递已修正，N02/N02Y 从原 CPK 加载通过，六份原 BSP
结构与匹配 SDK 一致。后续已核对原版缺失纹理时继续保留材质的分支，N03/N03Y
也已通过原 CPK 加载；原版整帧画面仍待验收。见
[原始世界加载](ORIGINAL_WORLD_LOADING.md)。

## 当前相机视锥与怪物渲染服务（2026-11-07）

RenderDevice 提供当前真实相机的球体视锥查询，MonsterSceneRenderServices 将
共享原游戏分派接到实际 GPU 和调用方碰撞回调。librw 通过可选归一化回调复用
已验证数学兼容模块，修正平面接触点剔除分叉；未新增私有查询算法。3600 项
受控分类及 M01/M02 真实资源渲染链通过。平面快照仍有浮点位差异，非空章节
owner 与实际绘制调用尚未完成。详见 [视锥服务](FRUSTUM_RENDER_SERVICES.md)。

后续扩展相机对照已定位透视角点运算顺序、平行角点变换顺序和对侧平面
重复计算的分叉，仍在 librw 内做有原版字节依据的最小适配，并复用已许可的
数学接口。当前验收用 36 相机/32400 查询及完整矩阵、角点、平面字位报告，
替代上段历史四相机样本；最终回归记录见 librw-frustum-corners-20261107。
本轮不扩展 BOX 查询权限、不构建 Switch NRO，Apple 验证按用户安排延期。

## 实际 Android 最低 uniform 限制（2026-11-07 后续）

实际模拟器恢复后暴露了桌面 EGL 合同未覆盖的启动崩溃：其驱动仅提供 256
顶点 uniform 向量，原 64×mat4 骨骼已占满。GLES3 改用 64 个仿射矩阵的
3 KiB uniform block，恢复矩阵后沿用既有乘法表达式，CPU 不参与顶点蒙皮。
仅改存储与提交，不减少骨骼、不另建游戏规则；桌面 GL 的 uniform 路径保留。
HOST 诊断回调让真实编译/链接日志进入 Android logcat，平台 API 未进入共享接口。

实际无资产 APK 从原 CPK 启动菜单和新游戏，到达 Q01/N01 首句对白。
显式暂停截图现可跨 EGL 丢失保留，并以独立单步检查重建后的实际渲染；它只在
调试暂停时保留内存像素，不是原资产缓存，不影响正常帧的读回开销。
生命周期工具与边界见 [Android 验证](../../game/ports/android/README.md)。本轮不修改 CEGUI
层或移除非空怪物玩法门禁，证据目录为 librw-android-device-20261107。

## librw 原生 DFF 读取验证（2026-11-07 后续）

直接使用公共 Clump::streamRead，从原 CPK 内存成员读取12份主模型及4份实际存在的
阴影模型通过；115803个绘制角点的顶点/法线/UV/权重/逆绑定数据与共享适配器逐位
一致，骨骼映射及实际GPU mip链通过。纹理由现有ArenaSource解码和上传，无离线缓存。
原版三角形顺序的权威仍是EXE指令及此前独立BinMesh验收，本轮不是替代原版真源。

测试发现并修复librw层级销毁漏减Frame存活计数；内存原已释放，不修改遍历或所有权。
每份资源销毁后8类计数全部恢复。测试入口、数据与边界见
[GL3验证工具](../../tools/portable/librw_gl3_probe/README.md)。这证明公共读取器可继续集成，
尚未将生产绘制整体切换到原生Clump；动画数值、地面阴影投影、非空怪物章节接线和
第一章验收仍独立待完成。按用户安排Apple环境延期，当前未构建Switch应用。

## 原生 Clump 的实际 GPU 提交（2026-11-07 后续）

进一步测试已修复原始172节点Skin写入GL3固定64矩阵数组的越界风险：按原usedBones
映射有效GPU索引与矩阵，源Skin/HAnim不改。补注册公共BinMesh插件后，564个原生蒙皮
Atomic的真实GPU缓冲和矩阵读回通过。22项回归、Q01原输出像素和六个原版阴影阶段
均未回退；Android GLES3库编译通过。本轮仍未切换生产Clump owner或安装新APK。
详见[原生DFF渲染验证](NATIVE_DFF_RENDERING.md)。

## 原始CPK角色现默认使用原生Clump（2026-11-07）

前文“原生读取器尚未接生产”的记录属于接线前阶段。当前原CPK的角色/物件/阴影
已通过平台无关ActorDffSource接入NativeActorResource，持有真实索引Clump资源；
按原版Atomic/BinMesh顺序绘制，消费共享姿态和材质状态，不失败回退到展开桥接。
旧离线格式与合成测试的桥接仍保留。16资源、22项回归、原版六阴影阶段和Linux实际
新游戏入口已有当前证据；Android运行验证与各平台限制见
[原生资源所有者](NATIVE_DFF_RENDERING.md)。整帧/主线及所有设备验收仍未完成。

原生owner的Android实际章节复测已完成：无资产APK安装读回一致，同PID EGL重建保留
暂停画面与玩法状态并恰好单步一帧。初始模拟器宿主崩溃与最终software模式的通过证据
分别保留，不能将其解释为所有Android驱动或ARM64手机通过。

## 原生 DDS 压缩纹理存储（2026-11-07）

原 CPK 纹理现保留不可变 BC 压缩块，并由生产 librw 上传器按设备能力选择原生存储
或 RGBA 回退；多层原始 mip 在两条路径均保留。CPU codec 独立于玩法和 GL/SDL。
85 份原纹理的生产 GPU 读回与 D3D9 全同，22 项合同、16 资源、六阴影阶段、Linux
实际新游戏及 Android 同进程 EGL 重建通过。此处纹理读回不等于整帧绘制验收。
同一冻结原版第二帧的整帧 MAE 由 1.612317361111111 降至 1.3633958333333336；
此前不同原版帧的 1.607648611111111 是历史记录，不可混作本轮基线。
实现、失败路线、mip 策略和平台边界见 [DDS GPU 存储](DDS_GPU_STORAGE.md)。

## 下一处分叉：环境 Clump 边界与场景尾部队列

原版 held 对象观测确认 clip3646/clipNA100 个 Atomic、water18/sky3；当前章节环境
此前按材质合并，且未发现 water 层。保留原 Atomic 的独立诊断使固定帧 MAE 从1.3634
降为0.7533，再使用原版距离平方键降至0.7443。该诊断阶段尚未修改生产，不能将诊断展开
资源直接启用为移动端修复。下一步应使用原生索引Clump并复用原游戏共享队列和可见性，
接回water及原场景提交时序。证据和明确门槛见 [环境 Clump 顺序](ENVIRONMENT_CLUMP_ORDER.md)。

上述“下一步”已完成原生资源及环境队列的生产接线，旧段保留定位过程。当前原CPK
环境默认使用索引Clump，保留原材质槽并复用已有游戏排序；sky/water在角色后提交，
环境透明队列在effects/UI前排空。固定原版Q01整帧MAE降到0.4278784722222222。
23项图形/章节资源合同、10份环境资源生命周期、CPU队列合同、六原阴影阶段、Linux
实际新游戏及Android同PID EGL重建通过。这是前一检查点；后续8450接线见下文。arena sequence、
生产地面阴影与完整第一章仍未完成，详见 [原生环境渲染](NATIVE_ENVIRONMENT_RENDERING.md)。

## 重复材质槽位支持（2026-11-07 后续）

librw Mesh现在保留原BinMesh materialIndex，读写及几何构建/复制路径维持槽位身份。
NativeActorResource在构建期建立mesh到共享draw快照的映射，移除材质指针别名拒绝和
逐帧指针搜索。受控双槽位别名、22项现有回归、16份原模型及六张原版阴影阶段通过；
Q01输出与接线后的上一版RGB全同。受控夹具不替代原版整帧/全游戏资产验收。

## 环境距离状态接线（2026-11-07 后续）

clip/trans已接回共享 `RwPlugin8450`，先视锥筛选，再执行原距离回调；CPU材质与
插件历史归arena owner所有，EGL重建不重置。3646个原版球/矩阵、305个候选碰撞标志、
284个实际渲染候选材质通过限定对照；4个非绘制Atomic的较早帧历史未复现，保留缺口。
固定Q01整帧MAE进一步降到0.3509784722，23项回归通过。详见
[环境距离状态](ENVIRONMENT_DISTANCE.md)。这不等于完整第一章或Switch真机验收。

## 原8449静态分类（2026-11-07 后续）

环境加载现在通过共享游戏分类检查全部材质槽和PRELIT顶点，包含未参与BinMesh的项。
队列绑定在加载时固定，之后的距离淡出不再临时入队；实际mesh的混合仍独立计算。
未用透明槽/顶点、后来淡出的不透明源和禁用队列的四个真实GPU夹具通过，实际Q01
四层静态绑定数与原版一致；10份原环境资源及23项回归通过。当前Q01画面与上一检查点
逐字节一致。详见 [环境8449分类](GEOMETRY_ALPHA.md)，每帧完整候选顺序仍开放。

## 环境球与Frame类型（2026-11-07 后续）

发现1531个世界球中心的加法分组、4个缩放球半径及54个clip Frame部分类型标志
与原版不同。环境所有者复用获准的纯数值数学边界，librw读取器通过公开optimize
选择原Frame类型策略，继续保留原生对象与绘制。独立SDK4791例/19164分量全同，
SDK3767实际球与原进程全同；原生clip3646球/类型逐位通过，23项回归与六原阴影
阶段通过。当前固定Q01整帧仍与上一检查点全同。见[环境球输入](ENVIRONMENT_BOUNDS.md)。

## 真实队列顺序分叉（2026-11-07 后续）

已用独立原版观察模块取得三组真实队列：+268空、+300有120项、+284有301项。
共享排序器在这些真实输入上全部复现原回调顺序。移植端环境301项的集合和键全同，
但按层入队与原版扇区遍历不同，导致10处同距回调位置不同；严格检查返回1，未验收。
librw当前World::render只有Clump循环，原SDK则枚举相机可见扇区。下一步需补齐库侧
世界分区/Atomic关联与完整队列阶段，不改排序器制造本帧一致。详见
[真实队列观察](ENVIRONMENT_QUEUE_OBSERVATION.md)。既有23项回归/安卓重建通过不覆盖此失败。

独立公开SDK扇区oracle与仍持帧的实际原进程已完成全环境对照：3746个球、84组
分区/紧边界、14293条环境关联及逐扇区成员顺序全部一致。SDK的41个可见扇区
访问顺序组合现有生产native筛选后，301项入队顺序精确复现，详见
[世界扇区接线证据](WORLD_SECTOR_INTEGRATION.md)。这只确立实现所需输入和顺序，
生产端尚未接入，原10处严格失败保持。没有改动UI或新增Switch应用构建。

后续生产接线已完成本静态环境范围：复用原BSP拓扑、librw脏Frame次序与现有
native DFF消费者，原实际301项候选、距离键、入队及回调顺序全部严格通过。
六附加世界中心相机与根分界相邻float的前后方向共12组SDK数值对照通过；原版
固定姿态整帧MAE为0.3428111111，仍非整帧一致。当前边界及证据见
[世界扇区渲染](WORLD_SECTOR_RENDERING.md)，不将本队列通过扩大为角色三队列或第一章验收。

角色接线前置验证：实际名称树与Clump指针已确认title01、item008、主角101三个
所有者，全部134项加载期8449绑定逐项一致；共享适配已由环境与角色共同使用。
原实际输入上的120项角色距离键也逐位一致，但主角世界球缓存为零，不能用它替代
局部球心/当前Frame计算。后端已新增显式角色延迟提交，姿态/外观/标志快照与资源、
设备生命周期通过独立GPU验证；章节主循环仍即时绘制，尚未完成三个阶段的生产组合。
实际native主角117项候选、键和入队顺序一致，单独排序的回调仍有两项互换，已证明
缺少原混合队列的3个GOB条目会改变同距排序，不修改排序器。接线门槛及范围见
[角色队列绑定](ACTOR_GEOMETRY_QUEUE_BINDINGS.md)和[角色延迟提交](ACTOR_DEFERRED_SUBMISSION.md)。

2026-11-08后端物件接线：新增世界进入、动态关联同步和诊断查询，复用原DFF的
Frame对象次序及既有SectorTree。正确区分静态环境绑定、GOB进入与后续动画更新后，
所选14307条关联/球和120、301项两个完整队列全部严格通过，详见
[物件世界关联](ACTOR_WORLD_ASSOCIATION.md)。这解决了上述固定点混合队列缺口，
但尚未在章节主循环启用，仍需覆盖其余GOB、进出世界生命周期和整帧/性能验收。


2026-11-08动态Actor世界生命周期：平台中立句柄、离场、重新入场及资源退休已补齐，
原版固定点队列/关联回归通过；章节主循环尚未启用。详见
[物件世界关联](ACTOR_WORLD_ASSOCIATION.md)。用户已确认暂无Mac/iPhone/iPad，
Apple专用构建与设备验收暂缓；现有设备上的工作继续，不把共享EGL验证计作Apple通过。

2026-11-08后续检查点：正式主角 PlayerActions 已通过平台中立工厂消费原生动画，
创建/恢复时的工厂重入保护及多播放器失败重试通过；实际 ChapterHost 已验证原CSB
新游戏、保留CPU所有者、资源恢复及图像一致。最终Android x86_64 APK运行到小木屋
第4句，实时报告原生主角消费者1个；同PID EGL1→2暂停截图全同，单步通过。
详见[原生主角接线](PLAYER_NATIVE_ANIMATION.md)。上文“章节尚未启用”等表述是当时
检查点，当前接线范围以上述文档为准；NPC/怪物动画消费者、完整第一章、原版整帧
及ARM64/Switch实机性能仍独立待验收，Apple环境继续暂缓。本轮未构建NRO。

2026-11-08后续NPC接线：正式 SceneNpcs 的原始播放器已在初次 Select 前绑定
librw 原生动画消费者，NpcActions/NpcWalks 仍复用同一 CPU 对象和共享游戏规则。
原生 NPC 在 Camera begin 前准备根，绘制不覆盖调色板；原生标志/模型身份、插值器
及Frame缓存纳入章节检查点，恢复末端失败会重新退休候选NPC消费者。

两个实际场景五个NPC的公开SDK事件对照729504矩阵分量/60792时钟值全同；受控
J01等待任务跨Engine恢复、部分工厂失败重试、回调重入拒绝及三组恢复图像零差通过。
Linux全量集成构建及静音离屏菜单/新游戏通过。Android最终x86_64 APK实际菜单到
第4句，native_pose_npcs=1；同PID EGL1→2的完整NPC报告/画面保持，单步与继续运行
通过。48条Switch生产命令语法通过，无应用ELF/NRO。22项图形回归通过，历史
scene-actor的117像素门槛仍失败。Linux与APK中三份实际ELF的动态依赖未含Windows DLL，
此依赖检查不替代完整源码/许可审核或全目标平台验收。

详细接线、证据及限定范围见[NPC原生动画](NPC_NATIVE_ANIMATION.md)。NPC/怪物的
实际世界扇区成员关系和完整混合队列、怪物动画producer、原版整帧、第一章与硬件
性能仍待推进；不把本次NPC姿态接线表述为完整NPC渲染或五平台移植完成。UI未迁移。

2026-11-08后续场景怪物接线：平台中立工厂在播放器构造时提供原生动画消费者，
正式暂存/图形接管与退休恢复复用已有CPU实例和共享行为。绘制不再覆盖原生调色板。
原M01/M02共20实例的873036矩阵分量、72753时钟值与公开SDK逐位一致，含144次
混合；20组同设备恢复图像零差，实际共享渲染分派、失败/重入和CPU owner保持通过。
19项CPU合同、Linux集成和Android N01/EGL回归通过，53条Switch生产命令语法通过，
没有应用ELF/NRO或Switch性能结论。原EXE整帧与历史117像素门槛继续开放。

接线、两侧独立拟合相机的旧路径诊断限制、非空玩法门禁和完整证据见
[场景怪物原生动画](MONSTER_NATIVE_ANIMATION.md)。NPC/怪物实际世界扇区和队列、
完整玩法/第一章、剩余消费者及五平台完成审计仍需继续。UI未迁移，Apple仍暂缓。

2026-11-08怪物队列转发：发现共享怪物分派虽已调用真实librw绘制，却遗漏章节几何
队列参数，延迟Atomic被即时提交。已将实际world+300对应的章节队列贯穿共享服务
和怪物图形适配，不另建排序器或提前flush。原函数205+82字节与原EXE/live原进程
一致；新增测试先复现遗漏，再验证M01每轮38、M02每轮118个延迟项均在共用flush执行。
22组资源恢复/调用者先退休图像全同。此处只关闭队列参数遗漏，完整原版混合队列、
实际世界成员、根变换事件和非空玩法门槛仍开放。详见[怪物几何队列](MONSTER_GEOMETRY_QUEUE.md)。

2026-11-08后续NPC世界资源：正式SceneNpcs复用现有Clump/root/world资源边界，
原初始化/显隐回调执行真实入场离场，移动在原调用点更新根；章节不再逐帧覆盖这些
根或重复显式绘制。NPC原生、世界与全局Frame检查点统一恢复，部分退休/候选失败
保持冻结可重试，意外丢失使用独立已通知丢失路径。原函数2446字节核验及实际资源
测试范围见[NPC世界资源](NPC_WORLD_RESOURCES.md)。该接线不替代完整原EXE同帧
混合队列/图像、阴影附着与第一章验收，怪物世界事件和其余平台工作继续开放。

2026-11-08独立原版小木屋基线：原EXE实际新游戏至第4句，与正式Android的文字、
人物位置和朝向相同，但发现原版跪姿/Android接近站姿；两端都报告J08暂停，
尚未证明姿态输入同帧，也未定位首因。相机另有binary32数值分叉。
保留双图与绝对RGB差异图，不放宽历史门槛，不把恢复自一致当作原版画面等价。
证据、原版观察范围和下一步见[小木屋原版渲染基线](ORIGINAL_N01_RENDER_BASELINE.md)。
用户暂无Apple设备，Apple构建/设备验证延期；继续现有设备验证，本轮未构建NRO。

2026-11-08姿态诊断：正式章节的桌面GL/GLES两路径在与原版相同J08/HOLD时钟下，
133节点/1596矩阵数值词严格相同。Android与同源独立绘制在其实际时钟下的CPU姿态、
126份实际Skin GPU缓冲及首四顶点样本相同，但UI前3D仍显示站姿，首因未定位。
新增按需观测与经设备SHA256验证的二进制捕获，普通帧无同步读回。
此结果不关闭原版整帧、相机、117像素或第一章门槛，详见
[姿态与GPU诊断](ACTOR_POSE_DIAGNOSTICS.md)。

2026-11-08后续生产修复：上段未定位结论为历史。实际SwiftShader非方阵Skin UBO
执行分叉已通过显式vec4表示修复，保留3072字节布局和矩阵乘法顺序；最终Android
APK实际恢复跪姿。64骨骼整数oracle256词全同，旧源码克隆反例128词错误。
CPU姿态/调色板不变；Mesa新旧整帧零差异；EGL恢复通过。23项图形回归22通过，
历史117像素门槛未改。Switch仅语法检查，未构建NRO；UI未迁移。证据及剩余边界见
[Skin UBO向量表示修复](SKIN_UBO_VECTORS.md)。

2026-11-08图像门槛后续：历史117像素差已定位到主角即时/延迟提交边界。
同一夹具仅切回旧即时主角Render，三图便逐字节复现旧基线；合并环境/几何队列
反例不能复现。生产路径保持原延迟提交，原门槛仍失败；工具现记录全部三图、
事件顺序及后续资源/清理检查后才返回图像失败。此结果不关闭原EXE同帧视觉验收。
详见[章节图像门槛诊断](CHAPTER_IMAGE_GATE.md)。

2026-11-08怪物根节点接线：实际资源初始化及MonsterBaseMotion提交点转发共享Frame
操作至原生ActorRenderer，Draw不再回写实例矩阵。图形退休/恢复同时处理根与动画
消费者，不重放根事件。20个M01/M02实例的880次真实事件与匹配SDK公开Frame回放
全部矩阵数值逐位相同，20组恢复画面零差。世界入场/离场、非空玩法及第一章仍开放。
分层、失败保护和最终平台范围见[怪物原生根节点](MONSTER_NATIVE_ROOT.md)。

2026-11-08后续模式修正：核对原版五个实际NPC的mode1及真实World字段0，发现
SceneNpcs漏写资源+18而误走世界成员分支。正式入口已保留原加载模式，在NPC角色
阶段提交同一原生Clump/root，既不加入世界也不绘制时回写矩阵。mode0仅由受控
世界资源测试显式指定；旧“所有正式NPC通过世界遍历”的结论撤回。两模式四组
原CPK恢复合同通过。证据与尚未覆盖的原版副作用见[NPC资源模式](NPC_RESOURCE_MODE.md)。

2026-11-08怪物离场所有权修正：原51CB70/444220对实际CollisionActor清理；移植侧
此前只清理外层状态副本，SurfaceMotion可在后续操作中重新发布旧绑定。现在离场
由MonsterBaseMotion转交真实运动所有者清理、发布，保留相机清理顺序及路径所有权。
见[离场碰撞状态所有权](MONSTER_COLLISION_OWNER.md)。完整入场与第一章仍开放。

2026-11-08怪物属性阶段：场景接管真实MonsterSceneActor时，由运动所有者执行
原BaseObjectPropertyCallbacks初始化，保留原零向量、+DC位参数及四个回调。
独立Win32原EXE指令与Linux共享实现1024组完整记录/参数/返回一致；最终放置虚调用
仅捕获，不宣称导航或全流程等价。world库拥有该共享属性源文件，避免反向依赖arena。
部分候选初始化失败可释放已接管对象。正式ChapterHost非空怪物门槛仍在；相机/
附属效果/Atomic消费者、完整入场与第一章未验收。详见[怪物属性初始化](MONSTER_ENTRY_PROPERTIES.md)。

2026-11-08距离消费者复核：发现Actor仍保留与环境不同的点变换求和顺序。当前
原版实际SSE分派与三函数完整字节已核对；原指令131组对齐/非对齐调用相同，真实
距离消费者旧路径393分量中2项1ULP分叉，统一到已有兼容接口后全同。新增按需原始
位值及采样帧诊断，删除旧来源分支。此结果不证明整帧/帧率或完整入场，见
[角色距离点变换](ACTOR_DISTANCE_POINTS.md)。

2026-11-09正式Android后续：最新距离点修复APK已实际安装并读回核验，正常新游戏
经过第25句及教程进入Q01。真实输入9次更新完成移动，按键已释放；同PID EGL1→2
恢复前后RGBA全同。原版户外诊断图人物位置/朝向相同，但时钟及相机未对齐，
不能视为原版整帧通过。详见[青鸾峰正式基线](ORIGINAL_Q01_RENDER_BASELINE.md)。
另记录480个真实原版NPC Atomic的[8452状态及消费者边界](ATOMIC_8452_OBSERVATIONS.md)，
尚未声称生产接线完成。第一章/非空怪物门槛继续开放；未构建NRO，UI未迁移，Apple延期。

2026-11-09后续8452原指令合同：十个完整IDA/EXE函数体字节核验，6,010组状态/返回/
边界记录在Win32原指令、Linux与Android模拟器全同；原SDK Clump遍历真实执行，
误清保存回调的变异实现被拒。工具不依赖原DLL、不启动原游戏，渲染库数学边界
为受控捕获。该证据确认可复用现有共享插件，尚未接通生产librw8452：须先恢复
逐Atomic实际8452→8450→8449提交顺序，再处理资源生命周期和真实移动查询。
详见[8452观察与原指令合同](ATOMIC_8452_OBSERVATIONS.md)。未构建NRO，UI未迁移。

2026-11-09正式角色外观回调：主角/NPC/GOB/怪物改为逐Atomic同步消费共享8450，
原生生产者按需读取真实源Frame LTM和当前相机；关闭优化不额外同步Frame。
8449入队前按当前Atomic冻结mesh材质，延迟任务不保留游戏回调；统计按实际提交
计算。131个主角回调/1,572个LTM词及材质/退休图像合同通过；Linux/Android的
131组原版点语料全同，实际APK正常新游戏第4句和真实EGL恢复通过。
自然时钟未对齐的烟雾跨运行差异保留为诊断；原版整帧及历史117像素门槛不关闭。
8452真实绑定/Reset/检查点/移动消费者仍待接通，详见[逐Atomic外观消费](ATOMIC_APPEARANCE_CALLBACKS.md)。
未生成NRO，UI未迁移，Apple仍延期。

2026-11-09后续原生8452：实际NPC/GOB资源完成绑定/Reset与逐Atomic8452→8450→8449
消费，实际球/源LTM/当前librw相机产生分类，退出视锥仍继续下层；同一状态用于
查询与无原指针的图形检查点。原生合同、角色GPU材质/退休、N01/Q01资源和正式
ChapterHost通过。移动PalMovementSecondaryChild及怪物入场消费者仍未接通；
不能据此关闭第一章/原版整帧/117像素门槛。见[原生8452接线](NATIVE_ATOMIC_FRUSTUM.md)。

2026-11-09图像门槛复核：当前生产仍117像素差异。独立主角队列立即清空与
完整生产路径图像全同；两个动画时间下131个Atomic逐个即时/延迟图像全同，
差异仅在整角色合成出现，将范围缩小到角色内部提交顺序。未证明生产排序
错误，未回退队列/改基线；原版当前动作与插值器只读复核未变。真实移动次级
helper生产者明确为LocalFloat，不能拿NPC方法替代。工具、边界及证据见
[章节图像门槛](CHAPTER_IMAGE_GATE.md)和[原生8452接线](NATIVE_ATOMIC_FRUSTUM.md)。

2026-11-09实际Q01回归修正：8452绑定/恢复的恰一morph target限制误拒绝原包
31/47/71目标模型。原版19个实际Atomic的起止目标/插值位置均0、sphere-resync
位清、局部球与target0逐字相同；librw现有原生生产者也消费target0。修正为
要求存在base target，不新增动态morph算法。实际18物件/27个局部球和原版
14,381关联、120/301完整队列严格通过；N01通过不再被当成覆盖Q01多目标资源。
详见[base-target回归](BASE_TARGET_FRUSTUM.md)。动态morph、整帧及完整章节仍开放。

2026-11-09冻结姿态工作量：原延迟Atomic每次应用/恢复全Clump调色板；现只触及
所选Atomic及实际共享geometry，继续保留快照、资源lease和较新调用者姿态。
主角实际矩阵赋值从4,223,016降至33,516，131回调/1,572源LTM词、材质/退休和
原版完整队列合同验证独立保留。平台中立统计可由Android DEBUG_POSE读取；
它是数据复制工作量而非Switch帧率，见[冻结姿态开销](FROZEN_ATOMIC_POSE_WORK.md)。

2026-11-09阴影BOX只读基线：独立匹配SDK工具对原Q01/N01/ZJM执行210次查询，
记录113,956次真实三角形回调及候选entry/map/顺序；Q01独立进程重跑逐字节一致。
两段原游戏投影函数与规范EXE完整字节相同。尚未执行原EXE查询对照、实现移动
BOX兼容算法或接通生产投影，不关闭阴影拒绝门，见[BOX观察基线](SHADOW_BOX_ORACLE.md)。

2026-11-09角色UV消费者：librw GL3 Skin通过公开MatFX读取基础UV矩阵，角色
外观和延迟Atomic任务只传递冻结数值。实际原DFF的27,828个UV操作数由匹配SDK
独立变换，五组即时／延迟图像与验证烘焙DFF逐字节相同；Android ES3骨骼UBO
路径也通过。单位回归图保持原输出，不支持双层UV。生产角色UVA装载／原版
时钟／检查点接线仍受保护，不能当作完整动画或整帧通过，见
[角色UV绘制](ACTOR_UV_RENDERING.md)。

2026-11-09原材质UV绑定修正：角色解析器补存唯一材质的8槽、隐藏材质及可见
draw的实际绑定。13份原世界Clump的真实SDK材质身份／原共享列表与Linux、
Android逐字节一致。当前三份角色/物件/武器包无UVA，世界盘点仍有64个短路径
未解析，不能宣称全量覆盖。另取得Q01天空/水面5条动画的增量时钟反例：多周期
更新后与现有绝对时间求值差2～4ULP，保持失败，不关闭完整动画/整帧门槛。
见[材质绑定](ACTOR_UV_BINDINGS.md)与[时钟差异](UV_CLOCK_FIDELITY.md)。


2026-11-09世界UV后续：此前增量时钟反例已由逐材质播放所有者修复，60,035点
SDK时钟/矩阵逐位一致；原CPK/UVA用于实际DFF流加载，Android可见Q01场景EGL恢复
已有独立验收。随后进一步删除移植层自行实现的材质去重/六层更新循环，复用共享
游戏AddUVAnimToList与GameWorldRenderer。源码归属、原函数体证据、实际调用与
当轮验收范围见[世界UV共享分派](WORLD_UV_DISPATCH.md)，动画与上下文结果见
[UV生命周期](UV_CLOCK_FIDELITY.md)。历史117像素、完整原版帧/第一章等门槛仍开放；
不包含UI迁移，Switch仍只做明确范围的交叉检查，Apple验证暂缓。

2026-11-09实时Clump碰撞：实际librw资源通过中立接口提供原Frame矩阵和原DFF
碰撞数据，复用共享GameWorldCollision；SDK/Linux/Android的2,400条查询逐字节一致。
资源重建恢复与显式拒绝分支通过，Switch六条生产编译命令仅作语法检查。
该接口是LocalFloat接线的前置条件，尚不代表移动平台跟随或第一章已通过。
历史117像素差异未变。见[实时查询验收](ORIGINAL_CLUMP_COLLISION.md)。

2026-11-09次级移动消费者：新增有界逻辑身份/存储适配器直接复用共享
PalMovementSecondaryChild，SceneMovement接入真实helper查询、子适配器切换和
离开清理。两份真实DFF在Linux/Android组件验证通过，原2,400查询结果仍与SDK
逐字节一致。实际LocalFloat GOB/Machine任务/人物跟随生产者仍未接通，type2
保持拒绝；没有迁移UI或构建NRO。见[接线范围](MOVEMENT_SECONDARY_HELPERS.md)。

2026-11-09实时碰撞target0：原库按存储目标数量选择不同线段查询；即使当前
start/end都是0，多目标分支也直接遍历三角形而不使用静态树。显式绑定librw
实际target0消费者后，title01/entrance0/item101/tip01可查询，六份原资源的
7,200条SDK/Linux/Android记录逐字节一致。动态morph、通用逆矩阵及LocalFloat
生产者继续开放；见[分支证据和验证范围](BASE_TARGET_CLUMP_COLLISION.md)。

2026-11-09树/逆矩阵门槛：SDK受控副本的四种树/目标条件共4,800查询与Linux、
Android逐字节一致，目标0的多目标路径忽略树已由可失败反例验证。另新增公开
库逆矩阵探针，5,632输入中3,355记录不一致；单位/正交分支1,024记录全同。
运行时通用逆矩阵保护保持，尚未添加近似替代；见
[逆矩阵原始反例](MATRIX_INVERSE_FIDELITY.md)。本轮不改产品渲染、UI或NRO构建策略。

2026-11-09逆矩阵后续：已在librw公开inverse内完成限定PC24运算适配，38,400
矩阵与SDK、34,368标量操作与真实x87在Linux/Android逐字节一致，实际六DFF
7,200条缩放/反射/剪切查询也通过。有限结果的通用分支已接入，非有限结果明确
拒绝。五项图形/资源回归通过，五章图和Q01整世界图与前版逐字节一致，历史
117像素门槛仍失败。场景库补上实际UV字典依赖，独立借用上下文目标可正常链接。
六条Switch和三条Android ARM64语法检查通过；未构建NRO或迁移UI。细节及剩余
范围见[逆矩阵数值适配](MATRIX_INVERSE_FIDELITY.md)。


2026-11-09 Machine资源盘点与奖励接线：原数据库引用的292条场景路径中，
258份GOB可读取；34缺失路径和263缺失任务段明确保留。第一章无LocalFloat，
优先三个宝箱的action3与七条type7/8奖励。奖励组件复用共享GetItemTask及真实
背包/装备所有者，Linux/Android各14案例逐字节一致；六个原函数体与指定EXE
字节核对通过。Switch/ARM64仅语法检查。开箱动作、触发、任务工厂和完整
所有者生命周期仍待接线，不代表第一章或整帧验收通过。Apple验证按用户决定
暂缓；见[MACHINE_REWARDS.md](MACHINE_REWARDS.md)。


2026-11-09 Machine任务所有者后续：共享构建、触发、库存条件与实际动作/奖励
组件已组合，Linux/Android 21案例、1,438条逐帧记录逐字节一致；三个原宝箱
的完整任务链及受控库存条件链均通过组件验收。现有提示可独立链接，不再依赖
arena链接顺序。SceneObjects的规范typed对象、实际交互/帧入口、章节事件/
图形生命周期和原版整段对照仍开放。未迁移UI、未构建NRO；见
[MACHINE_TASK_OWNER.md](MACHINE_TASK_OWNER.md)。


2026-11-09 实际SceneObjects接线：type5使用同一场景地址域中的规范typed Machine
存储，复用原播放器并接通Interact/Advance/可见性和实际奖励。Linux/Android
六案例、2,100条姿态/帧记录逐字节一致，三个原宝箱完成；活动开箱及奖励提示
等待中三次librw Engine恢复与连续运行的图像和CPU/资源状态完全一致，已保存
并排及绝对RGB差异图。该对照是librw自身恢复门槛，不代替原EXE整帧验收。
默认ChapterHost已接实际物品背包、角色装备库存、提示和音频服务，并复用PC适配器
的无符号事件集合操作。Linux/Android实际章节三个宝箱与四项活动任务退出测试
报告逐字节一致，Win32事件适配器回归通过；事件跨启动持久化、第一章和完整
多平台目标仍开放。未迁移UI或构建NRO，详见[SCENE_MACHINE_TASKS.md](SCENE_MACHINE_TASKS.md)。

2026-11-09 阴影投影后续：共享5FE040/5FE270的数值适配与librw默认Im3D提交已接通；
32个受控和210份SDK真实BSP回调重放报告在SDK/Linux/Android逐字节一致，但重放不是
生产BOX查询。GPU受控图像仍有整数边缘、采样和颜色差异，未修改原门槛，见
[GPU边界](SHADOW_GPU_VALIDATION.md)。原角色遮罩所有者进一步通过共享5FCA10实际
消费自己的遮罩、相机和包围盒；四份原CPK角色各六案例在SDL/EGL/Android运行，
同RGB8目标的SDL/EGL24/24 RGBA全同，Android8/24全同，其余保留失败。重入、查询
异常后失效及EGL恢复通过。五段原游戏完整函数字节复核、CPK/HNT身份和Switch/ARM64
语法检查留证。BOX生产者、GameResourceManager/章节启用和原版整帧仍开放，未迁移UI
或构建应用包；见[角色阴影地面消费](SHADOW_GROUND_OWNER.md)。


2026-11-09 BOX 限定扩展获准并实现：原 BSP 的 210 查询/113,956 回调、16,056 三角形
判定、每类 1,533 受控树遍历在 SDK/Linux/Android 严格一致。真实 SceneWorldRenderer
owner 接口的完整回调复测通过，Switch/ARM64 语法通过。此项只关闭查询及 owner 接口门；
实际查询到投影数值/GPU、章节接线和原版整帧仍开放，既有图像失败不改变。
见 [SHADOW_BOX_ORACLE.md](SHADOW_BOX_ORACLE.md)。


2026-11-09 后续真实 BOX 数值闭环通过：SDK 从真实 RpWorld 查询，Linux/Android 从原
CPK 查询，相同 210 输入经未改写共享 5FE040/5FE270 产生 242 批/214,977 顶点，
状态/顶点/UV/颜色报告逐字节相同，不再用记录的 hit 生成回调。32 受控回归通过。
这是数值 sink 验收，实际场景 GPU、章节启用和原版整帧继续开放。
见 [SHADOW_BOX_ORACLE.md](SHADOW_BOX_ORACLE.md)。
2026-11-10 阴影相机组件恢复：288 条×23 字在 SDL/EGL/Android 与当前匹配 SDK
配对观察全同，14 拒绝案例及 8 对同后端 GPU 重建图通过，EGL/Android 包含真实
上下文重建。跨后端过滤颜色差异仍失败，章节全局阴影恢复未启用；没有构建游戏包。
数值/组合状态拆分、历史输入身份及剩余门槛见
[SHADOW_CAMERA_CHECKPOINT.md](SHADOW_CAMERA_CHECKPOINT.md)。
