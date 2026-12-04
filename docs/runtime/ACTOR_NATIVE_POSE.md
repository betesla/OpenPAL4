# 原始 GOB 的 librw HAnim 数据流验证

2026-11-08。接续[物件世界关联](ACTOR_WORLD_ASSOCIATION.md)。目标是替换尚有
精度分叉的共享手工采样路径，复用 librw 的真实 ANM/HAnim 插值和层级消费者。
尚未在章节主循环启用新姿态消费者，也未迁移 UI。

最新数学结果见 [HAnim 正弦兼容边界](HANIM_REDUCED_SINE.md)：受控样本的历史
180 分量失败已由独立开源 sine 核心修正，24653 个插值/apply 回调样本严格通过。
下方各阶段的失败计数保留作历史证据，不再代表当前未解决项。

## 2026-11-08：原始 ANM 混合资源接口

平台中立的 `ActorRenderer::SetOriginalBlendPose(from, to, weight)` 已连接真实
librw `AnimInterpolator::blend` 与原始 Clump 的 HAnim 更新。先选择目标动画；目标
动画身份、时间和关键帧头保持不变，权重由游戏逻辑提供。两个源插值器停在各自首姿态，
由资源所有者持有。公开 SDK 观察到的负点积第二源符号修改保留在私有插值器，不写入
调用方共享的原始 CPK 字节。换对前完成读取/校验，失败保持旧姿态。原始 ANM 校验
已抽为单一 LoadAnimation，普通采样和混合复用它。

失败的直接除法实验已删除。XYZ→W 点积、独立开源 newlib/fdlibm acos 与已验证的
table-sqrt 操作数、系统 double sin 返回后缩窄及倒数系数复用，消除了当前实际混合
样本的差异。fdlibm 来源、固定 revision、原文件哈希及修改范围见
`third_party/fdlibm/README.md`；未从匹配 SDK 或 EXE 转录私有实现。纯标量模块不依赖
librw，矩阵模块和 librw 共同依赖它，无循环链接依赖。

C01→C02、C02→C01 各21个权重、133节点，共5586条公开 SDK/开源记录逐位一致，
包括 q/t、层级矩阵、源修改、目标动画、时间和关键帧引用。带 production-gamedata
参数时，C++ 从原 CPK 即时读取，经正式后端工厂和新接口核验全部返回骨骼矩阵。
每方向还检查未选择目标、越界/NaN权重、缺失/截断ANM、错误duration拒绝，并核验
拒绝后姿态未改变。诊断导出只用于 SDK 对照，不被游戏运行时读取。

该阶段1885个已有实际GOB插值样本通过，1800个人工样本仍有180个四元数分量差异
（此前376）。后续 sine 修正见上方链接；任意动画数学等价仍未由有限样本证明。
共享 ActorPlayback 的同步事件接口现已在资源合同中接通（见 ACTOR_ANIMATION_EVENTS.md）；章节所有者接线、EGL 重绑和完整原版 GPU 帧仍未验收，UI 未迁移。

证据：`hanim-blend-bidirectional-strict.json`、`hanim-blend-bidirectional-production.log`、
`fdlibm-gob-quaternion-comparison.json`、`fdlibm-controlled-quaternion-comparison.json`。
`compare_hanim_blend.py` 比较全部字段，不使用容差、名称替换或结果覆盖。

整合回归：23项GL3合同、16份DFF/32次晚期失败、旧路径256次进出场通过；
14381条世界关联、120/301队列及126个主角绘制ID仍严格匹配既有原版持帧记录。
928条GOB及4256条主角生命周期记录继续与SDK逐位一致。三个旧章节资源图与上一轮
基线逐字节相同，原始姿态局部世界图也逐字节相同，均附800×600绝对RGB差异图，
未做配准。Linux/WSL实际菜单、新游戏通过。Android x86_64 APK编译通过，未在手机
或模拟器运行；Switch27项语法检查通过，未生成ELF/NRO。Apple设备验证按用户选择
暂缓。这些结果不能替代完整原版帧或第一章验收。

## 最新状态：2026-11-08 生产原始姿态资源入口

平台中立`ActorRenderer::SetOriginalPose(clip, seconds)`已连接实际librw原始Clump，
不读取离线姿态缓存，也不引入游戏时钟。`AnimationClip`共享保留从CPK读取的不可变
ANM字节；原解析器仍提供现有CPU轨道，批量装载的256MiB预算计入原始字节。调用方
提供已经处于[0,duration]的采样时间；空clip恢复非根节点bind modelling，根实例
变换保持独立事件。旧/合成后端明确拒绝可选的原始资源入口，不假装使用原始ANM。

NativeActorResource拥有公开`Animation::streamRead`生成的关键帧及原始Clump中的
HAnim层级；选择、插值、modelling/LTM和局部skin palette均消费librw。只有数据和
矩阵穿过公共接口，没有rw/GL指针。原Frame树不再仅是入场顺序标记：新入口下世界球
和距离键读取其真实缓存LTM。传统`SetFrames`仍服务现有CPU消费者，不能声称章节
主循环已改为新入口。完整blending/游戏动画事件/碰撞消费者和EGL重绑仍待接线。

新增`Frame::updateObjectsOnly`从现有公开库脏链逻辑分离对象通知；动画缓存写入和
世界注册使用它，避免再次把LTM标脏而覆盖刚生成的HAnim缓存。普通根变换仍使Frame
树失效；原始姿态模式下即便实例矩阵数字相同，也记录真正变换事件和空间revision。
延迟绘制只恢复自己的skin palette/绘制根，不改调用者当前的原始Frame缓存。

原CPK首组ANM关键帧确有负数历史前驱字段。它们不参与后续遍历；原始字节保持不变，
librw读取时将越界前驱表示为null，避免构造越界C++指针。写出normal/legacy动画时
null前驱明确写-36，避免null指针相减。生产入口严格检查后续关键帧引用和初始节点带。
8份原始ANM的内存往返测试确认动画操作数不变，重新读取后层级矩阵逐位不变；仅库
build标记和无定义首前驱元数据允许规范化。这不是原文件逐字节重写等价的声明。

`pal4_actor_world_queue_contract ... all-gobs CONTROLLER-PAUSE-STATES`现可通过生产
工厂和公共接口完成首姿态、根变换、入场及运行中动画更新。暂停状态仅是原版观察的
顶层输入，未按对象名字/类型选择数值缓存。实际CPK模型/ANM生成姿态，未将诊断器
生成的节点矩阵回灌生产资源。新输出明确标记`production_original_pose_consumer_used`。

该路径全部14381条世界关联的成员、每扇区顺序和sphere位模式严格通过；+300的120
及+284的301个候选、键、入队/回调顺序和126个主角绘制ID通过。原版比较使用已保存
的重复读取和一致held回执，未发新帧/输入。此前相同固定观察点的Machine球和顺序
失败已在此生产资源路径消除，旧输出保留作为失败历史，不扩展为整帧或章节验收。

额外验证非法时间/缺失或截断ANM拒绝；实际动画缓存更新与同值根变换可相互切换；
调用者重建及释放当前clip后，旧世界和已排队命令仍拥有自己的资源。23项GL3、旧路径
256次进出场、16份DFF/32次晚期失败、928条GOB公开SDK生命周期记录通过。

主角C01也已在资源合同中改用生产原始ANM入口：133个实际返回skin矩阵的1596分量
与公开SDK逐位一致；主角独立4256条生命周期记录/204288矩阵分量也全部一致。加上
物件共9份ANM内存往返通过，120/301队列和126个主角绘制ID仍严格通过原版对照。
此时局部世界图的主角区域相对旧手工采样有302个RGB像素变化，最大通道差38；原始
差异图保留，未将它当作原版整帧画面通过。该合同的原CPK姿态数学已符合公开SDK，
原版GPU画面仍需主循环接线后的实际对照。三个章节旧路径回归图和物件新入口/主角
旧采样的对照图仍逐字节相同。所有对照均800x600、绝对RGB相减、无图像配准。
Linux实际菜单和新游戏通过。
Switch26项仅语法通过，未生成ELF/NRO；Android x86_64编译通过，QEMU运行未重试。

证据：`native-original-pose-player-sdk-world-comparison.json`、
`native-original-pose-player-sdk-world/verification.json`、
`native-original-pose-player-production-comparison.json`、
`native-original-pose-player-sdk-comparison.json`、`native-original-pose-lifecycle-comparison.json`、
`native-original-pose-player-final-image-comparison.json`、`native-original-pose-image-comparisons.json`。

## HAnim modelling/LTM消费者

以下保留接入生产资源入口之前的调查阶段；当前入口和验收范围以上述最新状态为准。

librw的`HAnimHierarchy::updateMatrices`已补齐`UPDATEMODELLINGMATRICES`和
`UPDATELTMS`的矩阵消费者。modelling-only更新使普通Frame树失效并由后续getter
同步；带LTM更新时直接发布动画缓存，local-space层级使用独立根实例操作数得到世界
LTM，不用普通Frame树覆盖它。其它原有层级遍历和公开插值回调继续复用，没有复制
SDK私有实现；`0x796150`仍为`SKIP_RENDERWARE_PRIVATE_REWRITE`。

新增同源C++生命周期工具，可分别链接公开Win32 SDK和开源librw。输入来自C++直接
读取原CPK并诊断导出的8份DFF/ANM，包含当前顶层实例与时间；不使用原版节点矩阵
生成输出。8种0x0000..0x7000 flag组合、首姿态/根变换/动画/重复更新4阶段，共928
节点记录的44544个矩阵分量逐位一致。补丁前相同输入有5552个分量差异，集中于
未消费的modelling/LTM；第一次补丁后剩下800个modelling-only失效差异，也已修正。

按既有held24原版观察的控制器状态选择实际阶段：暂停且time0使用根变换后的初始
缓存，运行中使用后续动画缓存；29节点的modelling、层级和世界矩阵共1044分量全部
逐位一致，包含Machine先前1个float单位的平移差异。该工具是在重现顶层生命周期
输入，**不是章节生产流程已经执行这些事件**。未给原进程发送新帧额度或输入，使用
的是既有重复读取与持帧回执。完整主循环、真实对象回调和世界成员次序仍未验收。

旧`gob_pose_diagnostic`中重复手动apply/transform的循环已删除，改为消费librw的
modelling-only flag，明确保留普通Frame树的诊断替代结果。它不再宣称这两个flag
分支仍是TODO。`NOMATRICES`、子层级及所有未绑定Frame组合未由本轮验收覆盖。

证据：`hanim-lifecycle-original-final-comparison.json`、
`hanim-lifecycle-before-comparison.json`、`hanim-lifecycle-negative/verification.json`。
比较器8种真实证据破坏用例在Python `-O`下全部拒绝。23项GL3、256次进出场通过；
3张章节图逐字节不变并附绝对RGB相减图。实际Linux菜单和新游戏smoke均通过，后者
到Q01/N01/story10100，GL错误为0。Android仅本轮编译通过，未重启此前已退出
的QEMU宿主，运行/上下文重建未复验；Switch24项仅语法通过，未生成ELF/NRO。

## 原始Frame索引与加载所有权

`Clump::streamRead`新增可选的索引输出重载：只有完整Clump及扩展读取成功才转交
原FrameList指针数组；数组由调用者`rwFree`，实际Frame仍由Clump销毁。原单参数
入口保留。`NativeActorResource`直接持有这份索引，在蒙皮绘制Frame重接前核验每个
原Atomic所指Frame与共享DFF绑定一致，不重新解析一棵树、不按名字或矩阵反查索引。

同时修正librw外层Clump扩展读取失败时，已释放的geometryList和Frame指针数组
再次进入清理分支的问题。真实CPK的16份主模型/阴影DFF检查索引、父子关系、Atomic
绑定及实际GPU蒙皮；每份分别使用新旧入口破坏外层扩展，32次晚期失败均返回空、
不发布Frame索引，所有受测资源计数恢复。此结论不覆盖内存分配失败及任意畸形流。

证据：`frame-index-stream/streams.jsonl`、`frame-index-product-build.log`，均位于
本文末尾的证据目录。索引所有权已接入生产加载器，但空间球仍使用旧的扁平矩阵
消费路径；上述公开库生命周期工具已证明两条缓存各自如何匹配，生产消费者接线仍开放。

## HAnim插值修正

`LIBRW_PAL4_HANIM_SLERP`已接入移植工程实际librw构建。公开SDK以相同关键帧对和
时间重现原版全部29个节点；其后在librw现有slerp中修正半球符号约定、近共线加权
线性插值及球面系数的倒数复用。没有复制匹配SDK私有实现，也没有新增游戏动画时钟。

实际原CPK关键帧对的1885个时间采样全部四元数分量逐位通过。此前Machine首姿态
q.z的1个float单位差异已消除，当前29节点的四元数、modelling和角色局部层级矩阵
全部一致。独立1800个受控样本仍有376个非零数值分量差异（上游原实现3277个）；
这项广域精度缺口保留，未计为通过，不能称全范围SDK数学等价。

完整原版比较又定位到独立生命周期缺口：Machine node2的世界平移x仍相差1个float单位。
公开librw的真实Frame树同步结果与原版该节点全部世界矩阵数字相同；把HAnim角色局部
矩阵乘根实例则留下这个平移差异。Machine加载后处于time0/pause1/restart0，而Action
随后真实动画更新走HAnim层级路径。统一把所有物件姿态放到进入世界之后还造成Machine
重新关联次序分叉。不能按名字补值、按类型硬选矩阵或以最终状态覆盖历史来通过。
下一步须让实际创建/初始Frame同步/入场/后续动画更新分别消费自己的真实缓存和事件。
原PC的`NativeGobAnimationBinding::FinishModelLoad`及共享Machine/动画加载流程应继续复用。

本轮真实两条队列120/301仍全部一致；所有14381条关联的成员集合一致，但完整
世界矩阵/球和成员次序门槛尚未通过。下文记载前一轮失败的定位过程，不代表当前
四元数仍失败；当前证据以`hanim-slerp-integration-audit.json`为准。


## 输入与边界

原进程71872，canonical EXE SHA256
`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`。
零额度request23确认原版仍held：clock5385787，completed/granted/callbacks均2。
所有读取重复核验，无新游戏输入、lazy getter、挂钩或正数帧额度。

`original_observation/read_gob_poses.py`从实际manager/Clump读取当前可见性、活动状态、
根模型、GOB动作、实际HAnim时钟、节点ID/flags/Frame、局部/层级/世界矩阵及插值四元数。
原始类型清单来自C++原CPK读取器；名字、目录、模型、变体与原进程owner严格核对。
33个已编目GOB全部观察，18个当前进入世界；另外15个effect占位不猜类型、不强行绑定。
动作状态取共享GobAction/GobMachine都已使用的0x1dc偏移，不偏移伪造object地址。

模型/动作/时间是诊断的相同顶层输入。C++生产者仍直接读取原CPK中的BSP/DFF/TAB/ANM，
不读取原版节点矩阵、扇区成员或排序表作为生成输入。原版矩阵仅在离线比较器使用。

## 第一处分叉与现有PC逻辑

所有18个物件的14381条关联成员及每扇区次序一致，两条可见队列120/+300及301/+284
候选、距离键、入队/回调顺序一致。但旧手工采样的入口entrance1和Machine item101各有
一个球心分量相差1个float单位。仅检查空间成员或画面不足以证明采样正确。

进一步核对真实矩阵证明：HAnim采用角色局部层级矩阵，再乘实例根。把每个Frame的
世界矩阵逐层拼接，或使用共享手工归一化四元数路径，会产生不同舍入。原版实际局部
Frame与子Frame已缓存世界矩阵也不一定满足当前local*parent-world逐位相等，因为它们
由HAnim层级矩阵更新。这不是SDK乘法实现本身的失败。

独立公开SDK矩阵oracle保留PC24/PC53/PC64对照，不能把缓存关系的失败归因于需要
重写乘法。0x7649B0和0x8402A0归属均为`SKIP_RENDERWARE_PRIVATE_REWRITE`；没有复制
或重写这些SDK私有算法。所有新生成路径调用公开librw接口。

item101是type5 Machine，原PC `scene_gob_assets_native.cpp`为5/6/2/10加载
`NativeGobAnimationBinding`；共享`GobMachine::kStateOffset`也是0x1dc。移植侧
SceneObjects目前只为type6创建ActorPlayback。不能把Machine当静态DFF，也不能
另写一套简化Machine任务或动画时钟来填空。

## 公开librw路径与结果

诊断模块`gob_pose_diagnostic.{h,cpp}`用原DFF的公开FrameList/HAnim拓扑、原ANM的
`Animation::streamRead`、`AnimInterpolator`及`HAnimHierarchy::updateMatrices`生成姿态。
早期工具显式调用真实节点apply回调观察modelling矩阵；当时librw的modelling/LTM
更新flag仍有TODO。上述新补丁及生命周期工具已替代这段诊断循环，旧失败记录保留。

7个当前入场的type6物件，全部25节点的modelling、角色局部层级、世界矩阵及插值四元数
逐位一致。实际世界队列通过消费C++即时生成的native姿态消除了entrance1球心分叉。
这比仅有11个Atomic所指节点的检查范围更大，仍限当前固定观察点。

加入type5 Machine后共8物件、29节点。item101的node2插值q.z在原版为0x3f7fffff，
librw及原ANM首key均为0x3f800000；原版时间为0、pause为1。它造成同一节点modelling/
层级/世界矩阵及一个球心分量差异。整体严格验收仍为失败，不能用epsilon或跳过该节点
把它计为通过。下一步须通过原版/公开SDK的首姿态插值调用链定位此差异，再接生产消费者。

## 工具与后续接线

`pal4_actor_world_queue_contract ... NEW_OUTPUT all-gobs`接收进入世界物件的顶层输入，
生成实际native姿态后走生产世界关联/绘制后端。无`all-gobs`时仍运行原两物件完整
生命周期合同；报告明确记录哪些用例实际执行，不把跳过计为通过。
`compare_gob_hanim.py`同时检查持帧来源、节点完整性、ID/flags和12个矩阵数字分量；
如观察包含插值四元数则也逐位检查4个分量，并分别报告type5/type6，整体不放宽。

后续生产接线须做到：

- 以平台中立的姿态消费者连接实际ActorPlayback与原CPK动画资源；游戏继续拥有动作、
  时间、切换、暂停、blend与任务状态，渲染后端不另建游戏规则。
- 复用已存在的GobMachine及动画加载/任务逻辑，补齐type5等消费者，而非扩大手工类型筛选。
- CPU姿态资源能跨Android EGL重建存活，不持有已销毁的Frame/引擎注册表回调或旧设备租约。
- 接真实AddClump/RemoveClump事件，在Camera begin之前同步空间关系；保留同tick离场再入场。
- 保留当前失败证据，完成原版数值与图像比较后再扩大到主循环、全部场景和第一章。

证据目录为`H:/PAL4/artifacts/librw-original-targets-20261107/`。
`original-all-gob-frames-held23.json`最初诊断版误读parent偏移，该文件及从它得到的零对
矩阵输入、`all-gob-local-frames-comparison.json`的parent列已作废。公开RwObject.parent
偏移是4，修正版及最终interp观察已修正并验证；原先的根、动作和矩阵读取不受影响。
当前证据以本轮`all-gob-native-pose-audit.json`列出的最终文件及哈希为准。
