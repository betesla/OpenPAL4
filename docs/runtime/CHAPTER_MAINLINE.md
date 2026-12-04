# 第一章主线推进

> 历史源码基线见 [2026-11-12 WIP 检查点](CHECKPOINT_20261112.md)；当前双端执行边界见下方 2026-11-13 记录。
> 下方为按日期保留的推进证据，不能将历史片段通过理解为整章验收。

## 进度口径：流程节点与开场回归现场

2026-11-13 开场逐位对照是专项回归，不覆盖或撤销之前已运行的后续流程。
Windows 原生重编译线已有NewGame下山到M02/1/global20200、到达Q02的数值记录，
以及M19终盘至结局的独立专项记录（详见根目录模块.md及原生专题）。共享移植线已有
取弓/入洞、真实遇敌、两场战斗结算与回场的运行证据，Switch最近部署0.3.20；
各自的受控输入、自然路线和平台验证范围仍分别保留，不能合称完整全游戏等价。

下面的“首句对白”“535/555帧”仅指当前Android/原版开场回归现场。
后续流程推进应从核对过剧情值/场景的最近真实存档恢复，不因本节排列在最前而重复开场。

恢复候选为用户保留的 `H:/PAL4/steamOriginal/save/95.dat`（紫云架顶部）。
完整共享存档解析已再次实际运行通过：global20200、arena228、场景M02/1，
角色/装备数据库参与解析；area与diff均为1、宠物显示为0、匹配场景缓存group1为空，
未触发已知恢复限制。原存档SHA-256保持不变。此结果仅证明完整解析与上述前置检查，
尚不证明Android实际装载、ArenaReady后的状态或下山段双端数值一致。
证据为 `H:/PAL4/artifacts/android-pc-newgame-20261113/steam-save-95-preflight/preflight.raw.json`。

## 当前安卓开场回归现场：build14 / 原版04（2026-11-13）

APK14已完整构建、严格校验并实际安装。replay11的自然首hold535先与保存的原版535
数据比较人物/相机/CRT，再只推进安卓20帧到仍持帧的实际原版555；对白全文/calls、
人物位置和完整朝向、相机五组binary32、自然CRT再次一致，末state1657354370。
原版没有重启或增加帧，仍request20261135/completed20；安卓debug completed20，首句未确认。

本版补齐粒子适配层的既有RW归一化调用及游戏PC24曲线初始化/逐帧插值。
独立真实生产链CPU535对原120记录的active/age/lifetime/speed、velocity360、direction360、
current color480、size240及buffer80/84内容1440 words全部逐位一致；指针地址不作数值判据。
父变换为identity的探针未验收世界位置，实际父矩阵位置对照继续；整章、战斗MT、
Switch真机与完整渲染合同仍未验收。额外WSL渲染合同整体exit1，未冒充通过。

APK14 JNI38/38、v2签名、零游戏资源与4341项实际输入核验通过；完整1647个原生任务
执行成功，真实3jobs。两次失败/未完成准备及最终freeze3均保留，最终source changes为0。
APK SHA-256：`e40621864acd4cdf1293021d9e6122bbcf433599a05abea91213849961b6d230`。
实际证据`first-dialogue-verdict-11.json`与`dialogue-0001-fixed-11-particle-current555/`，
粒子证据见[H076诊断](../history/android/H076粒子CPU复现与诊断报告_20261113.md)。

## 上一执行边界：build13 / 原版04（2026-11-13）

APK13/replay10按目标PE的真实顺序执行wait/script→timed scripts→camera→screen→Ready门→world。
首对白实际检查的全文/calls、人物位置和完整朝向、相机五组binary32、自然CRT状态均一致：
双方H076为535次世界更新、seed1700000000后23293次调用、state4146264399。
随后双方连续20次各1个17ms帧，每帧均重新读取和严格比较上述字段，20/20通过；
末帧CRT state1657354370一致。没有改随机返回值，没有确认对白，也没有跳过失败记录。

当前原版04仍PID57464，held request20261135/completed20；安卓为APK13、debug completed20，
双方仍首句对白。范围仅为已列出的实际检查字段及连续20帧；粒子velocity/颜色size曲线
仍有独立数值候选待修，战斗MT、整章、Switch真机未验收。首检查点与连续帧证据分别为
`first-dialogue-verdict-10.json`、`ready-fix-paired-frames/verdict.json`。
APK SHA-256：`b0dcb4edd8c6863fecc3356b3c3a4f2e5d57d56a0028437d56b278a71c43e813`。

## 上一执行边界：build12 / 原版04（2026-11-13）

APK12/replay09已实际验证场景就绪门：原版目标PE58EFD0、519D50全函数字节核验，
确认world/effect受Arena+196==1限制。仅补门后Android粒子555→534次，CRT23562→23290，
相机五组、人物及对白仍一致，但比原版535次/23293少一帧/3次取数，故仍未验收。
两端仍首句暂停，未向原版授予新帧。现按实际Windows宿主执行链补脚本→相机→世界
顺序，等待下一APK。说明见[就绪与更新时间](../history/android/场景就绪与粒子更新时间_20261113.md)。
原版120粒子年龄/寿命/speed与CPU535全部一致；局部velocity与颜色/size斜率另有
库归属/精度候选，尚未通过完整粒子属性比较。完整章节与Switch真机仍未验收。

## 上一执行边界：build11 / 原版04（2026-11-13）

APK11已实装并仅重放Android，原版04仍保留同一个首对白现场。公开Wine算术适配
经Android/Linux各4112组向量、Win32真实MC001路径验证后接入相机Arcsine边界；
实际安卓主相机的eye、target、angles、distance、requested_distance五项现与原版
逐binary32一致，未放宽容差。pinned真实对白报告也已生效，全文、calls1、visible一致，
shown0符合原文属性与逐字绘制分离的预期。Java旧报告不再作为此暂停点的当前状态。

完整检查点仍未通过：CRT原版23293次、Android23562次，仍差269次。已用真实
GobEffectInstance→EffectPlayback→EffectDialog→PreRender链，在独立无UI CPU进程
自然复现Android状态，无手写预热、补帧或补随机数。CPU自然frame535恰好命中原版
23293/state4146264399；frame555匹配当前安卓23562/state1657354370。其间20帧
消费60次周期采样、9次数量扰动、10×20次新粒子属性采样；这仅定位候选时差，
不能据此将游戏硬减20帧。正在读取原版H076任务elapsed和120粒子记录定位首因。

证据为`first-dialogue-verdict-08.json`与`dialogue-0001-fixed-08-wine-math/`；CPU记录见
[H076粒子CPU复现与诊断](../history/android/H076粒子CPU复现与诊断报告_20261113.md)。
APK SHA-256：`672ebc34389f7e8f96d974b8018515feb8ea2333d941397f2aa489e4ec3ac984`。
两端仍为首对白暂停、无post-hold帧、无对白确认；没有整章或Switch真机验收。

## 上一执行边界：build10 / 原版04（2026-11-13）

APK10 已实际安装，仅重放Android；原版04保持同一个首对白暂停现场。
实际差异已定位到DialogueTextWindow把typing前缀当作base文本属性，
使相同的非空文本predicate晚成立6帧。修复后仍保持原逐字速度和原predicate，
真实特效序列从561帧/9.537秒降到555帧/9.435秒，三个LZ对象从1061降到1055次更新。
CRT末seed后取数23703降至23562；原版仍为23293，因此额外410次减少至269次，
不能将本次UI边界修复称为随机消费已对齐。相机仍有前述2ULP残差。
证据为`first-dialogue-verdict-07.json`，控件设计与CPU验证见
[对白原文与逐字绘制边界](../history/android/对白原文与逐字绘制边界_20261113.md)。

此轮还发现`dialog-probe.json`由Java消费入口写出，而该入口暂停时直接返回；
首帧自动hold时，文件仍可能是菜单calls0，不能据此认定当前游戏对白丢失。
源码已补DEBUG_STATUS对真实DialogServices的只读报告，并让检查点工具优先读取
同一份pinned快照中的对白、人物和相机；自动hold缺少当前对白报告时禁止回退到旧文件。
21项Python合同通过。该诊断增量尚未包含在已安装APK10中，需后续合批构建与实际验证。

## 上一执行边界：build9 / 原版04（2026-11-13）

CEGUI/x86_64/no-assets APK9 已实际安装，SHA-256 为
`d27e1e686f7cd6446a124565c4be12720c5c51099d97e9541a6729c3690a5927`。
两端从 NewGame 使用相同的逻辑输入，明确控制粒子时间种子为1700000000，
保持17ms步长且未启用固定随机返回值。首次真实非空对白均已自动在完整帧末停住，
Android同帧捕获有效、boundary1；原版completed/granted均0。没有确认对白。

共享相机已改用既有rw_math归一化和公开librw四元数/矩阵旋转接口。
实际检查点的对白、人物位置/旋转、相机target、distance和requested_distance逐位一致；
yaw已一致，pitch仍为Android15.999078750610352 / 原版15.999080657958984，
相差2个binary32步距，eye的Y/Z各差0.00000762939453125。严格相机gate仍失败。
离线公共数学函数对照定位到asin的1ULP输出差异，生产ToEuler保持原样。
新原版04的两次实际四元数输入与SDK对照逐位相同，输出与公开msvcrt.dll入口
逐位相同；第二次输出的pitch word为1098907652，现代库为1098907651。
因此该数学函数差异已获实际原版输入/输出支持。原版001完成后的10个pose字段
也与当前SDK对照一致。原始CW采样为127/127；不同API的CW编码不作直接数值混同。
不能用结果覆盖或放宽阈值替代修复。

相同粒子种子尚未使实际随机消费一致：首对白原版CRT状态4146264399，
Android1144615417；完整消费时序仍在分析。此轮不构成首个完整检查点、整章或
Switch真机验收。证据根目录为`H:/PAL4/artifacts/android-pc-newgame-20261113/`，
当前检查点为`dialogue-0001-fixed-06-auto-hold.json`，构建来源为
`H:/PAL4/builds/android-master-20261113/provenance/build9/apk-build-provenance.json`。

## Android / PC 原版从新游戏对照（2026-11-13，尚未通过首个完整检查点）

按用户要求恢复以 Android 模拟器验证共享 Switch 路径。参考端是
`I:/Games/original/PAL4.exe` 加独立观察 DLL，使用原始 CSB，关闭现代手柄；不是
Windows 重建程序。观察配置现从注入器的完整钩子清单补齐实际 `observe_only`
模式，避免旧配置缺项继承替换默认值。第二次启动全部 68 个报告项均为观察模式，
五处相机增强指令与菜单品牌字节审计通过；CEGUI 快照记录证实在游戏线程执行。

两端在 1600×900 副屏进行静音测试，画布 800×600。四份核心原包
`script.cpk`、`database.cpk`、`Effect.cpk`、`ui.cpk` 的 SHA-256 相同。
当前 master 的 CEGUI/x86_64 无资产 APK 已实际构建、安装并从菜单执行新游戏；
共享 Java / CEGUI JNI 导出名称不匹配已修复，全部 38 个 JNI 声明/签名/导出核验通过。
构建来源见 [Android 构建恢复](../history/android/当前主线CEGUI构建恢复_20261113.md)。

实际新游戏先因缺少原版松散文件 `Common/rpHookNameTable.hnt` 在 `Q01/N01`
加载时报错。已补齐并核对原版 61 字节文件，随后仅重放 Android 相同的菜单/影片
输入前缀，保留 PC 在开场第一句对白。没有覆盖场景位置、剧情或战斗结果。
模拟器原资源的五个目录误属 shell，已仅修复这些目录归属，保留文件与模式。

首句“小山猪：哦咿～哦咿～”的全文、两端 `giTalk` 次数 1、角色位置
`(7,7,-22)` 及朝向 `(0,180,0)` 的 binary32 值相同。当前两端均已持帧，
自由运行及单步均使用显式 17ms 时钟；新增独立对白检查点要求真实场景、arenaReady
与实际可见非空对白，不改变原自由操作检查点的 control=1 条件。
相机目标与距离 174 相同，但角度和 eye 仍不相同，不能再以帧时钟未对齐解释。
首对白角度 Android `(242.0000153,15.9996948,0)`，原版
`(241.9993591,15.9990807,0)`；SDK 归一化/四元数阶段的差异仍待定位。
自然前缀的 CRT 状态也不同，尚未执行受控同种子实验；战斗 MT 未比较。

旧 loading 残留已修复并在真实 N01 验证：阻塞式场景准备遗留辅助 FBO7，导致后续
主场景与 UI 都画入辅助目标。Android 窗口 owner 现于 CPU 更新/加载后、MSAA Begin
前建立自身默认 FBO0，不改共享借用目标规则。build7 重放相同输入前缀后，16 个真实
arena 帧的 80 条阶段记录均为 FBO0，房间、小山猪和对白已实际显示。
暂停 GPU 捕获的状态恢复检查通过。两端首对白各推进一帧 17ms 后，已保存无缩放
对照 `dialogue-0001-fixed-04-valid-side-by-side.png`；此前动画未锁帧，不是画面等价通过。
该图当时仍显示纹理清晰度差异；后续已由 replay05 证实并纠正资源来源，见下方最新记录。

检查点工具现对角色三个朝向分量、五项活动相机数据和 CRT 状态严格校验，缺失或
不相同会拒绝确认对白。17 项检查点及 2 项 CRT 读取测试通过；战斗 MT 尚未对照，
影片截图也没有锁定同一帧。当前没有向首句对白发送确认，不宣称首章或 Switch 真机通过。
本轮现场、输入日志、两端原图及绝对 RGB 差图在
`H:/PAL4/artifacts/android-pc-newgame-20261113/`。


2026-11-13 H082 共享特效补测：补齐嵌套 EffectObject 的真实 CameraObject 工厂/所属组传递、
子 Dialog 独立身份、CylinderObject 位置任务，以及已实现 WobbleTask 的预检遗漏。
已有任务时钟 reader 可选择沿实际 owner 链共享；默认平台时钟保持原行为。
Android EGL 七例全部通过；相同 seed1 与逐帧 tick 输入下，H082 两次完整201帧、
每帧12个相机 binary32 words完全一致，时钟输入单独偏移1000ms会改变实际相机输出。
证据 `H:/PAL4/artifacts/android-pc-newgame-20261113/android-effect-camera-shared-clock/validation.json`。
这是原 Effect.cpk 的独立共享 owner 合同，尚未进行该效果的PC原版数值对照或Switch真机验证；
首对白相机/CRT检查点继续开放；后续已构建安装包含该修复的build8，见下方replay05。


## 最新同源资源重测 replay05（2026-11-13）

已安装 CEGUI/x86_64 build8，包含本轮共享特效修复。JNI38、v2签名、无资产及
4614项来源哈希检查通过。新游戏仅重放 Android，PC46260 的首对白 held 现场保留。
1A 实际自然播放855帧，再发送一次BUTTON_X跳过Pal4A；首对白确认次数仍为0。

成员审计发现此前 Android Q01 的14张世界贴图基础尺寸是PC两倍，且原DDS有完整mip链；
不是同一资源输入。BSP/配置/辅助DFF及已核对的201/101模型、PNG和玩家动作相同。
已将原Android高分辨率Q01完整移到应用 comparison-backups，使用PC实际Q01原包替换，
两端SHA256均为 `c948b09c16d468ed72685659028be3ab2179caf4bebf331e1ac5729360968caf`。
未将整包差异直接视为成员差异；依据是解包成员尺寸及Pillow RGBA对照。

build8重新到达木屋首对白，80条GPU阶段记录均绑定FBO0，窗口/retained像素完全相同。
有效图 `dialogue-0001-fixed-05-reference-q01.png`：全图平均RGB通道差10.5844→0.5851；
静态上部区域 `(0,0,800,250)` 为12.7754→0.2569。此前动画未锁帧且APK版本不同，
这些是诊断指标，不能认定逐像素等价通过。

首对白文本、giTalk次数、角色位置/朝向、镜头目标/距离仍完全相同，镜头角度/eye与CRT仍不同。
共享镜头任务oracle已精确复现Android终值；改用SDK+既有public legacy CRT后，yaw命中PC，
pitch仍差2ULP；初始化前/后设置PC24不消除残差，原版001入口pose尚未逐字采集。
没有改生产数学算法或放宽容差。相关三路报告和SDK归属见[剧情镜头](CAMERA_TRACKS.md)。

当前两端继续持帧，下一步是库数学适配及001真实入口状态核对；完整首检查点、PC H082
数值等价、首章与Switch真机仍未验收。证据在 `H:/PAL4/artifacts/android-pc-newgame-20261113/`。

## 当前主线证据与阻塞（2026-11-12）

最新 `ordinary-sdl-memory-unhold-hand-20261112` 已自然结束回忆并返回
M01/1 story10602，执行后续 func2004 的对白至40118和NPC移动；未出现脚本运行异常。
driver 最终以 exit5/`scene_or_control_wait_budget_reached` 结束，
不是服务119再次失败。当前主机下一步要修正/延长诊断等待与内部函数观察，
再继续真实两场剧情战斗/教学，不能把当前片段或 driver 超时当作整章通过。
服务119完整NPC合同及源码接线已通过；旧274/276/119首错均保留为历史证据。

按用户本轮明确要求另行构建 Switch 0.3.20，包含目前共享修复，
NRO/精确ELF、27项profiler与2项OpenAL context TLS、版本/截图录像元数据检查通过。
已FTP安装并核对正式NRO完整读回SHA-256，说明和校验文件也核对通过；未自动启动。
构建并行总上限10，O2/noLTO；真机安装/启动状态见
`H:/PAL4/artifacts/pal4-switch-0.3.20-20261112/installation.json`，
不将新构建记为第一章或硬件验收。下方较早“仍为0.3.19”按日期保留为历史。

最新导入原档实跑 `ordinary-sdl-cg-late-root-shortcut-20261112` 已结束，exit4。
实际通过 service80 停止追逐及返程、M01→Q01 回忆切场，推进到 story10601；
OldTV 从真实 2d.cpk 加载，随后首错为
`func2003 at instruction 679: unbound game service 274`（giNpcSetPos）。

后续 `ordinary-sdl-memory-npc-placement-turn-20261112` 已以新构建实跑，
通过274/276及MN002的273结束等待；新首错为
`func2003 at instruction 863: unbound game service 119`（giNpcUnHoldAct）。
完整 player CPU 合同已通过（修正旧装备夹具缺少文本字段，生产校验未改）。
服务119现已补接共享释放逻辑，构建/实跑待验证，见 [NPC动作](NPC_ACTION.md)。

源码现将 service274 绑定到共享 `ScriptPlayerPosition::SetNpc`、当前
`SceneNpcs` 和原位置通知队列，保留 C01→Z01 回退；其后原脚本需要的
service276（giNpcSetDir）复用 `ScriptPlayerTurn::StartNpc` 随帧转身和真实完成通知。
阻塞和非阻塞两种调用均有合同，并已由上述实际回忆路线越过旧274运行故障。
不再把 service80/136 或 CG 目录捕获问题列为当前首错。
完整回忆、两场剧情战斗、教学及离峰仍未通过。

独立原 F98/11100 存档后续 `departure-sdl-extended-20261112` 已结束，exit4。
三次真实随机战斗回场后，普通输入进入墓室，完成题诗0及对白40218..40267；
新的首错是 `func2005 at instruction 3220: unbound game service 164`，
实际参数 `MO003 / H_080 / 0 / true`，正在按原版回调确认接线。

Portable SDK-164/166 now route through the shared GOB attachment callbacks,
borrow the scene GOB and its existing renderer, bind it to the player's real
hand Frame, and retain the effect handle until detach. Graphics retirement is
explicitly rejected while the hand is attached. The empty-GOB effect-only
branch remains unsupported. This implementation and the actual departure
route still require build, contract and GPU validation.

The first departure run after SDK-164 terminated at the world dirty-Frame
gate. Hand synchronization now occurs during frame preparation before the
world and camera synchronize, and unchanged hand transforms no longer create
a new spatial revision. Host destruction also retires hand borrowers before
their scene and graphics owners. A real world-membership GPU regression and
another departure run are required to validate this correction.
这是独立离峰片段，既未完成11400/离峰，也不证明新游戏到此的连续验收。

OldTV 已接入共享脚本/dispatcher/CPU owner、librw GPU 捕获和 world 后/UI 前合成。
原 CPK→实际 GPU 合同覆盖 stop/replay、设备 suspend/resume、UI 不染色及数据目录延后绑定，
均通过。原 D3D9 ps1.1 与 GL 控制输入比较最大 RGB 误差1、alpha逐字节相同；
严格 RGBA 字节相等仍为 false，不能把视觉接近记为逐位一致。
详见 [OldTV 验证边界](OLDTV_PASS.md)。
另有已知原版合成差异：原 PC 回忆证据显示头像/文字也会被 OldTV 染色，
当前便携 UI 在滤镜后绘制。UI不染色合同只证明当前接线顺序，不证明原版画面一致。

完整新游戏到离开青鸾峰仍未通过。最新 `newgame-sdl-speed-uv-shortcut-20261112`
从新游戏开始，实际取弓、返回 Q01/10300、进入 M01/1/10600，以初始装备和
固定战斗 seed141731117 经普通按键完成五次真实随机战斗，五次 result1、
scene_return、request=false；继续普通行走触发了回忆剧情 func2003。
本轮最终 exit4，首错是 `func2003 at instruction 6: unbound game service 80`，
对应原脚本首个 giMonsterStopPursuit 调用。现已接入真实怪物追击 owner，
HOST 构建、CPU owner 与原 M01 CSB 首调用合同通过；整段 func2003 尚待自然复测。
尚未到达两场剧情战斗、教学和离峰；不能将随机战斗通过当作完整第一章。

行动速率修复将错误的 `CurrentStat(5)`（经验）替换为共享
`ActorDamageAccessors::GetWord344` 的有效速度读取（模型 property word6）。
原 EXE 窄地址反汇编已核对 actor/property 虚表调度及实际字节偏移，
真实 Player 的经验与速度不等、修改经验不改变速率及不消耗 RNG 的合同通过，
见 [行动速率属性证据](combat_action_rate.md)。
此前导入档同 seed、默认15帧输入也已完成首战并返回场景；此前战败证据
`ordinary-sdl-normal-attack-trace-20261112` 保留为修复前记录。
这些运行未完成原版相同时序/输入的全战斗逐位验收。

导入档后续 `ordinary-sdl-effective-speed-trace-20261112` 在候选 waypoint14
因目标靠墙而原地振荡，最终 navigation_budget_reached、exit5。离线诊断删去
这一锐角质心目标，原地面201个线段采样均在地面内；最新 NewGame 已实际
通过此窄弯并走到 waypoint47/func2003。此修改只是普通输入测试提示，
不改游戏坐标、碰撞或剧情。driver 新增300个连续 ready 帧停滞失败检测，
-O2/-DNDEBUG 的独立合同通过，避免再空跑长预算。

独立原版 F98 存档 M01/1/11100 的加载和小地图探索恢复已通过；该副本来自
`game-m01-poetry455/save/0.dat`，SHA256 为
`F98ACB6FB9B8018858EBD395C074C7AF6F17E179F55077C7890F5CA7947987E4`。
`departure-sdl-random-handoff-route-20261112` 已连续通过三次实际 EndSequence1、
结算确认及 M01 scene_return/request=false，普通步行触发墓室 func1001。
加载 M01/2 时首因是 `librw bridge: non-finite UV`；其后怪物 render owner 错误是
次生异常。Linux 入口现先保存/抛出脚本首错，再绘制，避免次错掩盖首因。
原 BSP 两个材质批次确有13个源顶点（43次引用）的 UV0 为0xffffffff，且绑定真实双纹理；
后续在原 RtkWorldLtMap/D3D9 与 librw/GL 各自内部控制比较中，整三角形 UV0 常量零与原 NaN 输出均逐字节相同，仅坏角归零则失败。现已加入原始双纹理 BSP 的精确 sentinel 上传兼容，不改源 BSP；CPU 合同通过，整场景实跑仍待验证，见 CHAPTER1_CAVES.md。

后续 `departure-sdl-bsp-uv-compatible-20261112` 从同一 F98 原档再次完成三次随机战斗，
普通走到墓室并越过 UV 上传，exit4 首错改为强制查找不存在的 M01_2_init。
原脚本只有 M01_1_init/M01_3_init；func1001 的 giArenaLoad 后直接继续 func2005。
原 EXE 51A820 在51AA93调用PushStackModule，非零返回绕过queued标志写入并继续清理，
不抛加载失败。现已移除移植侧的强制异常，保留Push原有缺少/重复不入栈语义；
挂起父脚本不变合同、HOST 构建已通过。后续 `departure-sdl-optional-init-20261112`
实际进入M01/2并绘制800×600墓室、两名角色和物件，func2005对白/动作/镜头与
诗词窗口0自然完成；600秒到期exit5，无first_runtime_failure。仍为11100，未完成离峰。原反汇编证据在
`H:/PAL4/artifacts/combat-mainline-20261111/scene-initializer-original-proof-20261112/`。

原 CPK PoetryWindow1 的28控件、定时器顺序、GPU逐字/暂停/淡出与脚本等待完成合同通过，
含绝对RGB差异图，证据为 `poetry-original-gpu-20261112/validation.json`。
它不代表自然离峰已通过。两场剧情战斗/教学、墓室后小屋/树屋/Pal4B/M02整链仍待运行。
真实phase1、3 actors主动中断已按既定exit5退出，未重现旧abort134，见
`departure-sdl-interrupt-contract-20261112`；正常三次胜利回场也未重复退役。

## 最新真机故障与修复验证（2026-11-12）

0.3.19 已由用户实际运行。第一只蛤蟆遇敌时退出，Dev Launcher 的实时
`LAST_ERROR` 为 `Combat factory requires live Chapter owners`，kind=1、
handoff_result=0，读取时 launcher ready。此次证据是可恢复的应用异常，
不是下载目录中较早的 Atmosphère 崩溃报告。
Switch 入口漏绑了 HOST 已有的全局游戏、设置和进度对象；源码现通过共享
`ChapterSdlGlobalState::BindHost` 补齐，并由 owner 关闭时解除借用。
原配置/设置加载、保存、绑定与关闭合同通过；Switch 三个相关源文件的目标编译器
语法检查通过。此修复尚未生成或安装新 NRO，设备仍是 0.3.19，不能记为真机修复通过。
证据：`H:/PAL4/artifacts/combat-mainline-20261111/switch-first-toad-crash-20261112/`。

读档窗口缺失原版 `LoadWindowElements::Initialize` 的删两列/建全宽单列步骤，
现已按原算法补齐，保持原 DLL 逐列裁剪。原 CPK 的 GLES 加载页/行裁剪合同通过。
真机实际只有 `PAL4/save/90.dat`，已取回副本；HOST 的第9页十行绑定、翻页、
选中90号、关闭重开及完整存档恢复断言通过。角色/导航、Valid words、71项GameData、
剧情/钱/物品及不重播开场已核对存档解析值。当前文本行仍缺原版存档卡片图标、时间等详情。

新游戏路线 session 59202 已完成，exit 5：实际进过 N01，但首次确认没有完成取弓，
前缀耗尽后错误回退 Q01 室外路线。已补场景/故事门控和室内普通输入对齐候选；
独立逻辑测试通过，随后修正路线已实跑至上述真实首战并战败。
修正后的运行目录为 `newgame-sdl-bow-gated-route-20261112`，session 90794已结束；
该证据证明取弓/入洞/遇敌，不代表战胜或第一章通过。

## 最新 Switch 试玩发布（2026-11-12，0.3.19）

按用户明确要求完成新 NRO 构建并通过 FTP 更新至
`/switch/pal4-test/pal4_test.nro`，最终 SD 读回 SHA-256 一致，原 NRO 已备份。
本次包含共享 Combat Bootstrap/Factory、System 管理器及单设备 OpenAL loopback/SDL_mixer
混音；元数据、27项 profiler TLS、OpenAL TLS 与宿主音频合同通过。
精确 NRO、455940336 字节的同次 ELF 和安装记录保存在
`H:/PAL4/artifacts/pal4-switch-0.3.19-20261112/`。
未自动重启 Switch 应用，也未把构建/FTP 成功记为真机全流程验收。
第一章仍未完成；下面的“Switch 尚未编译/音频尚未接线”属于这次发布前的历史状态。
Player 死亡分支已按真实技能清理/重建接线并纳入构建，实际流程仍需复测；
回忆后的两场剧情战斗、仙术教学及离峰仍待连续验收。

## 最新自然路线状态（2026-11-12）

最新原档自然路线`ordinary-sdl-story-seed141731117-route-20261112`已结束：权威driver
session 71651以exit 4终止。输入记录先出现phase 6、`system_result=1`，随后真正的
`EndSequence`记录为`result=0`；首错为`Combat End owner is not bound`。phase 6状态不是
胜利结果，本轮没有通过自然战斗、End或回场。证据目录为
`H:/PAL4/artifacts/combat-mainline-20261111/ordinary-sdl-story-seed141731117-route-20261112/`。

受控Player death生命周期合同已由root运行通过，使用原始`actual-combat-request.xml`、
seed 141731117和`PAL4_TEST_PLAYER_DEATH_LIFECYCLE=1`。这只证明受控技能清理路径，
不代表自然战斗或自然死亡通过。

新游戏路线`newgame-sdl-story-seed141731117-route-20261112`的session 59202已结束，exit 5；
实际进入N01但未完成取弓，随后错误使用室外路线，未到达M01遭遇。观察文件与driver
位于`H:/PAL4/artifacts/combat-mainline-20261111/newgame-sdl-story-seed141731117-route-20261112/`。

Switch 0.3.19已按上文记录完成FTP读回；旧正文中的“未编译Switch/音频未接线”只对应更早
快照。设备已由用户运行并在遇敌处报告上述应用异常，第一章真机验收仍未通过。完整M01剧情继续及后续章节
仍未通过。

## 路线历史记录（2026-11-12，早于当前重测）

本节记录本日较新的普通SDL路线和局部合同结果。请求退休的focused应用状态回归已通过
（`request-retirement-root-20261112.log`）；该结果只证明目标生命周期合同，不等同于
普通SDL战斗结算、回场或剧情继续。最新完成的集成战后路线已通过真实随机战斗胜利、
结算Enter处理、EndSequence1、request退休及M01 scene回场：frame9033的输入记录为
`scene_return`、`request=false`、`result=1`。随后普通移动369帧后触发第二次真实遇敌，
Combat Start因`Combat SDL input unavailable or installed`失败；清理又报告world borrowers仍在，
进程以exit 134结束。故战斗/结算/M01回场节点通过，但后续路线、剧情继续和完整第一章仍未通过。
完整driver、输入序列及首错见外部记录
`H:/PAL4/artifacts/combat-mainline-20261111/ordinary-sdl-request-retired-post-route-20261112/`。
repeat-input修正后的第二轮通过第一次战斗回场及additional random encounter后的第二次真实战斗
结算（result 1，Ending Enter handled），但当时第二战结束后`Scene Player skill callback is not bound: 5768528`，
并有stage actors未离场的清理次错。更新后的第三轮已通过两场真实random战斗的result 1、EndSequence1和
scene_return/request=false；第二场scene_return记录frame972（重复遭遇重置局部combat frame）。之后继续移动到
waypoint14（343.255,714.965）时首错为`invalid world collision handle`，进程在同一异常终止，未再报告战斗stage清理错。
第三轮定位到monster移动生产曾在`game_session.cpp:1136`把world上下文0传给`SurfaceMotion`；
后续应接入真实owner，不能将0硬改成1。HOST input reinstall回归通过；Scene7605与7400独立原CPK/save0属性恢复合同通过。
第四轮`ordinary-sdl-world-context-post-route-20261112/`在修复前于Q01空怪物集合被错误拒绝，
原因是空集合没有gameplay owner。现已加入`MonsterSceneRuntime.AdvanceEmpty`和
`AdvanceChapterMonsters`：明确验证空集合时保留empty grid frame；非空集合缺live owner仍拒绝。
3个world-context合同及ChapterHost empty/nonempty gate合同均exit 0，最终host_game重建exit 0
（session 28648已完成），详见`world-context-contracts-root-20261112.json`。第五轮
`ordinary-sdl-empty-world-context-post-route-20261112/`曾由session 82688在PID 6751、frame 107
观察到进入M01；该运行之后已终止于未绑定的Wounded continuation，不再是运行中状态。
新增故障路径的cleanup尚无独立故障验证。该历史快照时Switch尚未编译；当前0.3.19发布状态见本文开头。
证据见`ordinary-sdl-world-context-post-route-20261112/`、
`ordinary-sdl-empty-world-context-post-route-20261112/`、`ordinary-sdl-scene-indexed-post-route-20261112/`、
`scene-indexed-skill-standalone-root-20261112.log`和`input-reinstall-build-validation-20261112.json`。
早期路线中的首错是对应运行当时的
历史证据，不应再视为当前唯一阻塞；后续路线已推进到不同边界。较早的普通SDL
input-cycle运行虽进入`EndSequence1`，但Quick界面未隐藏；该轮未验证Combat End和M01回场，
现已由后续完成的战斗/结算/M01回场路线推进替代。另一条不显示Quick界面的路线在
`mixer sound completion lost script owner`停止。随后mixer-owner路线日志停在frame 7512
附近的运行过程中；WSL/工具进程已丢失，这是中断证据，不能判作游戏失败或成功。
各轮细节及证据文件见外部记录
`H:/PAL4/artifacts/combat-mainline-20261111/current-validation-20261112.json`。

局部合同中，PlayerManager存档重编码验证75个槽位逐字节一致；Mixer生命周期合同
通过；Scene Platform失败重试和资产合同通过。Magic UI key-up已在修正Skill字段`TYPE`
读取后重新运行并通过：skill 5000降至0并掌握，提示/音效各一次、无全局点击且窗口关闭一次。
原先`Skill schema mismatch`记录保留为旧运行历史。loading共享界面合同也已通过，覆盖
0/25/50/75/100进度、可见变化及关闭/重开。证据分别见
`magic-ui-skill-root-20261112.log`和`loading-shared-root-20261112.log`；源码修正位于
`tools/portable/cegui041_probe/chapter_magic_ui_magic_view.cpp`。
DevLauncher 1.1已通过FTP安装并读回核验，见
`H:/PAL4/artifacts/pal4-dev-launcher-20261112/device-update/installation.json`；
设备未重启运行该版本，不能记作运行验收。

较早独立集成路线曾证明连续两场真实战斗胜利/结算及各自M01回场；该结果不覆盖其后的
新自然路线。当前自然路线以Combat End owner未绑定退出，新游戏路线仍运行。完整M01剧情继续
和后续第一章主线尚未通过；focused合同、早期路线成功、Switch FTP安装均不能替代这些节点。

## 普通应用组合与最新验收（2026-11-12）

第一章仍未验收；当前推进顺序是普通存档/新游戏进入迷宫、真实遭遇、玩家操作战斗、
奖励/结算、返回迷宫及剧情继续，性能专项后置。以下局部通过不能替代该整条路径。

较早的普通路线 `ordinary-sdl-camera-affine-route-20261112/` 已从原始save0到M01、
global10600及真实遭遇，随后在state3/phase1 Render报告
`effect group visual is not bound`；退出的Combat清理异常为次生故障。
此前 `foreign effect camera frame word` 已修复：raw RenderWare矩阵读取保留真实
flags/padding，渲染 accessor 单独映射 right/up/at/pos 到 affine 4×4。
原始CA11 HOST合同重编并退出码0，检查raw16words、12数值字段逐位对应、父帧、
无效/退役token及Advance/Stop恢复（`camera-affine-root-20261112.log`）。
该轮以视觉队列错误终止，后续定位与替代证据如下；结算/回场仍未通过。

后续 `ordinary-sdl-camera-geometry-route-20261112/` 已越过视觉队列错误，
`combat-stage-1.bmp` 实际显示M01战斗世界、云天河和两只2501；root已查看。
原版CameraObject主虚表 `0x84A268+76` 指向 `0x5A6010`，live IDA仅有
`retn 4`，现有PC `NativeParticleEffectFactory::Draw` 同样直接返回。
移动端渲染器已迁移该无几何规则，仍保留实际相机任务与未知对象错误。
下一帧Update首错为 `Combat resource update requires an idle device and valid elapsed time`，
该轮以此首错终止；应用适配层completed frame收尾的修复与替代证据如下。

`PhaseFrame::Render` 的active分支现于共享frame owner完成后消费
`RenderDevice::present`；Scene分支原有EndFrame已包含present，不重复添加。
借用context的present只完成设备状态交接，SDL窗口swap仍在外层。
历史阶段的 `ordinary-sdl-frame-present-route-20261112/` 连续越过phase1、2至4，
第7471帧真实SDL Return由输入owner处理；未再遇到下一帧idle守卫。
但真实“战斗界面”教程key9仍覆盖屏幕，测试玩家误将它当action后防重不再发键。
root已查看 `combat-stage-3.bmp`，在确认该输入阻塞后主动停止本轮，
`stop-reason.txt` 标明不完整；停止时active Combat清理守卫的abort不是新渲染故障。
这条旧路线停在教程模态；后续教程优先级和真实BtnOk确认已在普通SDL路线推进中继续验证。

CA11新增的原包queued-camera几何合同现也重编实跑退出码0
（`camera-geometry-default-seed-root-20261112.log`）：实际CRT默认seed1首样本41，
原CameraStart=1，Create后通过真实BeginWaiting启动原StartCameraTask，
Camera.Ready及真相机变化通过；CameraObject没有GPU上传/顶点/draw，Stop恢复相机。
早期合同漏BeginWaiting而不推进任务的失败已被此真实生命周期修正替代，
未修改原资源概率、任务或RNG算法。此焦点合同不替代普通战斗/原PC视觉等价验收。

原教程CPK布局/滚动/实际BtnOk点击/一次性waiter退休的当前HOST合同已退出码0
（`tutorial-modal-ui-root-20261112.log`）；旧pilot库失败不作为当前结果。
普通SDL随后实测明确缺失的console callback为 `0x540440`，Stats payload归属为真。
应用适配现验证活动Stunt记录，再调用原 `CombatConsoleHintEvents::ShowEventTextAt12`
和现有ChapterCombatHints。历史记录：`ordinary-sdl-stunt-hint-route-20261112/` 已实际显示“毒雨”，
第7368帧教程id2→真实确认关闭→第7383帧Action Enter处理，但该版driver的phase2确认键
丢失，trace终点`target=false`；它不是Attack未命中的当前结论。后续诊断driver的phase2
确认键修复已有独立回归通过，普通路线仍待使用修复后重跑。

最新普通运行 `ordinary-sdl-identity-end-route-20261112/` 已由实际Combat Action进入
有效Target（frame7520），确认Target后回到Action（frame7535），并在frame7799后命中真实
`BtnAttack`、dispatch actor3；`combat-inputs.jsonl`、`combat-click` root log和
`status.json`记录了这些状态。原始save0已从Q01进入M01/1，story10600，真实Combat state3、
request assigned、lifecycle active。进程退出时仍未观察到result step或Scene回场，
并由`Combat must Leave and release all world owners before shutdown`析构异常终止；
因此不能宣称首战完成、战后剧情触发或离开青鸾峰。最新证据位于
`H:/PAL4/artifacts/combat-mainline-20261111/ordinary-sdl-identity-end-route-20261112/`，
Attack dispatch并不代表战斗结果。原包自然战斗记录校验回归退出码0
（`stunt-record-full-battle-root-20261112.log`）：
1621帧、3命令、1 Stunt、随机索引73及真实End退役；不代替普通应用回场。

剧情教学前置查询service161已接真实在队Player与五组仙术集合，复用原
`ScriptPartyMagicQuery::AnyMastered`。当前原档合同退出码0
（`party-magic-query-original-root-20261112.log`）：原slot0=false、slot3=true，
grant160权限不改变mastered，退队槽不计入；该验证只覆盖存档元数据/查询，
不覆盖Magic页面或整段教学。service158/System Magic界面仍未接入。

- 原始 PlayerManager 存档合同已在当前共享构建运行退出码0：75个槽位重新编码
  post-Inventory/PlayerManager/cache/ARENA/CAM_MGR/controller 数据逐字节一致，
  包含 save0 的 CP936姓名恢复→捕获→序列化→重读→再次恢复。
- 新的真实 Combat GameObject EGL 合同退出码0：进程 registry、同一应用状态identity、
  当前相机、真实 effect geometry queue 及 screen catalog 初始化/注销均执行。
- 手部绑定后的 M01 GPU合同退出码0：800×600、3195个角色差异像素，原图和绝对RGB
  差图位于 `H:/PAL4/artifacts/combat-mainline-20261111/model-hand-native-20261112/`。
- 原包 Stunt 整组GPU队列 Prepare/清空/重建/Draw 合同退出码0，实际ATK第11帧、finish
  第47帧，combined提交116个三角形；图像在 `stunt-group-native-20261112/`。
- 原 UIFrameManager +260 事件树及 Role click 的共享回调合同退出码0。

生产 save0 战斗新夹具已接入真正 EndingSession，最新共享构建退出码0：自然胜利后
真实 Enter 通过 FrameManager 事件对象解码，执行奖励/结算队列和 EndSequence，
最终断言 stage、registry、catalog、input 均退休；3次玩家命令，结算完成随机索引82。
旧失败为事件对象地址误当键码，以及 End 后仍访问已退役 input/Skills 的夹具借用；
均已修复真实输入和退役顺序，没有强制结果或放宽所有者门禁。日志为
`H:/PAL4/artifacts/combat-mainline-20261111/production-ending-native-root-20261112.log`。
仍不是普通迷宫返回或第一章验收。新 Magic5000 原包动作已修 Z07 大小写身份判断，
H_XS001的真实静态冰块Clump已接入：原包GPU合同退出码0，24个三角形、20352个
非背景像素，实际颜色/朝向变化图与绝对RGB差图在 `ice-clump-native-20261112/`，
已人工查看。Magic5000 最新原包受控合同已退出码0：真实 Skill7500、动画和
H_XS001消息链执行199帧，source3的MP由30降至15，target1的HP由30降至16，
随后实际End退役所有者并恢复输入。日志为同目录
`magic5000-slot340-root-20261112.log`。该结果不代替其他仙术、普通战斗UI或
第一章验收；两项均保持真实输入/消息门禁。

普通 SDL 的 staged Battle/UI owner、实际鼠标回调槽及延迟战斗武器source已有实现，
具体应用工厂与 Ending组合已落地，普通SDL主入口已完整链接。主代理新增实际帧 RenderHooks owner及战斗世界
UV更新：定时事件在原timed阶段更新，effect group在原GameObject阶段更新，避免混用。
普通SDL从原save0首次运行在graphics-upload遇到 `PAL4 GL3 material Shader::create GL error 1281`。
GDB确认真实来源为已删除但仍绑定的shader被加载UI保存/恢复：Shader销毁只看缓存，
遗漏实际GL绑定。已修实际绑定解绑与缓存失效，未清除错误绕过；四项真实GL生命周期
合同退出码0（`shader-delete-contract-root-20261112.log`）。修复后的普通SDL save0
十秒运行退出码0，Q01、800×600、librw、GL error 0，收据位于
`ordinary-sdl-save0-shaderfix-20261112/`。新的完整普通SDL路线已运行到M01剧情，
真实遇敌已触发，战斗Scene进入及返回仍未验收；Switch/Android未因HOST局部通过而验收。

帧尾返回Scene的新合同重编实跑退出码0，包含未结束/重复交接拒绝、停止失败后
保留真实owner以重试、配置bootstrap失败不写配置。首次运行暴露的两处夹具缺陷
（未创建ScriptStack、错假设独立配置初值）已修复，并加强为完整owner指针和配置
快照断言。日志为 `application-states-retry-root-20261112.log`。
该合同不代替普通迷宫→战斗→结算→返回的完整运行验收。

普通SDL首次完整路线已从save0经过M01剧情、47点路线至真实遭遇创建，
在 `ChapterCombatEndServices` 懒加载注册时失败：
`chapter Scene result consumer cannot be bound now`。该创建发生在Scene Update
脚本同步bootstrap中；已限定该窗口内配对注册/回滚，保留其他更新期保护，
第二次普通路线越过注册，在缺生产readiness verifier处失败；Platform现由实际owner
注册严格服务/清理验证器，保留初始化失败/关闭时解除。新增bootstrap合同使用受控
raw CSB和真实身份验证后已退出码0（`application-bootstrap-root-20261112.log`）。
第三次普通路线已执行Combat System initialized，但进入失败回滚时被
`Combat must Leave and release all world owners before shutdown`遮蔽首次异常并abort，
GDB定位初始化怪物HP时，0x5404B0控制台浮字消费者尚未创建；现已将同一视觉owner
提前至CreateMonsters前，并绑定真实Player/Monster typed HP事件。RoleState依赖的
Main帧管理器绑定顺序也已修复。`PAL4_TEST_EARLY_CONSOLE=1` 与真实完整战斗组合
退出码0：初始HP活动、受控后续事件及同owner解绑通过，随后自然AI战斗1621帧、
3条玩家命令、随机索引73，End退休通过，日志 `early-console-full-battle-root-20261112.log`。
这不是普通应用或PC等价验证。第五次路线完整throw序列证明：401.eft缺失按原语义
正常处理，真正未捕获者为Scene.Update切到Combat后同帧立即Render新状态，早于
首个Combat.Update。活动EXE 0x5C7F30明确比较Update前后state对象，改变则跳过整个
presentation；现ChapterStateRegistry比较实际IChapterState地址，SDL/Switch循环
采用present_frame决定，资源守卫不变，没有补零秒更新。状态注册器合同和应用状态
合同均退出码0（`state-frame-admission-root-20261112.log`、
`application-state-frame-root-20261112.log`），同对象复入也验证了原指针语义。

第六次普通路线已进入实际Combat（frame7196，state3、request assigned、LiveBattle
available、phase1），越过actor资源更新守卫；随后暴露未绑定shadow settings owner。
工厂已借用与Scene相同的live `host.shadow_ground`，并配对解绑；新SDL已编译，
完整路线复跑中：`ordinary-sdl-shadow-owner-route-20261112/`。该最新运行完成前，
不能声称普通战斗Render、交互、胜利或返回Scene通过。Android GLSurfaceView隐式
swap的呈现边界及Switch真机仍未验证。

章节原始怪物阵容的受控Magic5702/5701已分别越过嵌套EffectObject/Strip变换facet
和Dialog CameraStart概率；焦点sequence、原包H_081 Strip和HW_TH03.1嵌套生命周期
合同均退出码0。Cylinder消息facet接线后，5701在原始第二阵容的受控合同退出码0：
真实Skill7701、MP66→36、目标HP210→171、331帧，End后owner退役并恢复输入，
日志为 `magic5701-cylinder-root-20261112.log`。5702实际八实例Strip残影池及完整
Dialog调度合同也退出码0，随后原始第一阵容受控动作合同退出码0：Skill7702、
MP66→36、目标HP210→158、438帧，实际End退休owner并恢复输入；日志为
`magic5702-shadow-root-20261112.log`。完整原包残影GPU合同也已退出码0：第53帧
八个子Strip均有非零alpha，实际16个三角形、7570个独立层像素；Stop精确移除
8个命令/16个三角形，完整层绝对RGB差异7451像素，正常pending 242帧后退役。
原图/差图与收据位于 `rump-shadow-gpu-eight-20261112/`。该项不是PC画面等价或
Switch真机验收。以上不代替自然AI、
整场强制战斗或第一章完成。新接口后的production save0自然战斗/奖励/Enter/End
回归退出码0（`production-ending-shadow-root-20261112.log`），随机索引仍为82。

共享构建另外实跑了两套原始安装的 config/pal4.set 临时副本，包含真实 Story
全局变量最大值合并和保存/重开，均退出码0。effect_tasks 共享合同新增 Wobble
及Position facet/随机顺序后也退出码0，不代替H_XS001整组原包运行。

## 自然M01胜利与Combat End独立合同（2026-11-12）

`PAL4_TEST_FULL_BATTLE=1`在原始M01两只2501遭遇、种子141731117下退出码0：
1621帧、3次玩家攻击命令、3次普通命中、2次落空、1次真实Stunt、8次行动结束、
2次真实死亡，最终随机索引73、`combat_over=1`。最后死亡由原CombatEventProcessor
处理并与ActionEnd共用终局标志，没有补发结束或改HP/随机流。随后实际Combat End
完成角色/效果/资源退役及输入恢复。统计订阅顺序确保死亡统计先于终局消费者。
日志：`H:/PAL4/artifacts/combat-mainline-20261111/full-battle-death-native-root-20261112.log`。

这是HOST受控玩家命令的自然战斗与End验证，尚未执行真实奖励结果页及返回迷宫；
普通应用、Android和Switch第一章均未因此验收。新的production session/flow分支使用
冻结原版save0时，首次失败为角色来源一致性：存档RA_NAME仍为CP936、数据库已为UTF-8。
已定位并修读取边界编码，生产存档战斗重跑待验，不能放宽角色ID/模型来源门禁。

同次二进制`PAL4_TEST_MUTEX_RESET=1`也退出码0，包含原永久17006保留、B1-B4重置、
同代effects绑定及实际End/输入恢复，日志`permanent-reset-combat-end-native-root-20261112.log`。
EFF17受控升级路径仍在粒子集合的新对象相机传播处失败；持续特效的真实End退役尚未通过。

2026-11-12 后续实测补充：新WSL native构建的M01生产模型生命周期GPU合同退出码0，
包括位置/旋转/非均匀缩放、真实资源更新、异常帧end+discard恢复idle、模型离场/重入和
最终资源清理；角色差图3199像素。实际原始数字/落空与单特效诊断不代替整帧PC原版对比。
`model-lifecycle-canonical-native-root-20261112.log`及同名目录保留原图/绝对RGB差图。

新HOST UI-stage的`PAL4_TEST_COMBAT_ENDING_TASKS=1`及
`PAL4_TEST_COMBAT_ENDING_VISUALS=1`分别退出码0：八类Ending子任务、真实胜利/评级/失败
图像、同地址空间队列回收，以及M01 UI生命周期、AoE和RNG均通过。失败图像旧测试一次
推进2.1秒会按原算法直接退休，已改为真实60Hz步进，生产算法未变。
日志为`ending-tasks-native-root-20261112.log`与`ending-visuals-60hz-native-root-20261112.log`。
帧错误清理合同及设置Save/Load/物品装备全局发现树往返合同也退出码0，后者使用受控定义
和独立临时目录，不是自然战斗奖励或原始DB全量验收。

历史失败（已由本节开头自然胜利结果替代）：GDB记录末次EndAction之后才发生最后一次ae_become_dead，
且36000帧处result为空、真实队列为空；旧待机攻击模板并非未完成队列任务。已定位缺少
原CombatEventProcessor死亡消费者及与ActionEnd同一owner+136 latch，真实退场/替补/
设置进度服务已实现，HOST与生产组合实际绑定仍在进行。不能强发combat_over或删除模板。

## 最新真实战斗复测（2026-11-12）

HOST 使用原始 M01 两只2501遭遇、种子141731117及实际角色帧更新顺序，已越过
Ready 和 Joint typed stats 事件域：两只怪物先自然普通攻击，随后第二只在随机索引38
选择原始Stunt15001。没有改种子、强制HP或替换AI技能。当前仍未自然完成整场战斗。
粒子RotateTask接线后的第一次完整重跑仍在旋转facet失败，独立原包EFF3探针明确指出
下一缺口为嵌套rq的BillBordObject旋转。该接口接入后，完整原包EFF3探针退出码0：
真实音频消费者处理WE221/WD021，第153帧自然finish；完整战斗仍待重跑。
证据为 `H:/PAL4/artifacts/combat-mainline-20261111/full-battle-particle-rotation-root-20261112.log`
及同目录 `eff3-rotation-root-20261112.log`。
通过日志为同目录 `eff3-billboard-rotation-root-20261112.log`。
独立StatsActors原包合同也退出码0，包含Joint事件域绑定与退役，日志
`stats-joint-original-root-20261112.log`；Joint依赖已从攻击库抽取为独立模块供统计和攻击共用。

目标特效H_401_X01_1的xlz/lz5离屏GPU首末帧和绝对RGB差图已人工查看，确有火焰与
资产粒子图像；这是受控相机的单对象图像，不证明PC原版视觉一致或正常应用可玩。
普通应用仍需完整Combat组合，结算Session、Win/LevelUp和死亡条件技能重置正接入
共享构建；仅语法通过的模块不得当作自然胜利、奖励或返回迷宫已验收。

随后实际相机接线重跑 `full-battle-camera-root-20261112.log` 已完成原Stunt15001：
目标特效ATK进入17057，target Player HP为91、随机索引51，父任务完成后继续AI到索引61。
首个未完成边界变为 `Combat turn requires bound nonempty skill or status handling`，尚无
combat_over，自然胜利与返回迷宫未通过。独立Win z14／LevelUp z16分别207／203帧完成且
角色引用回到5，EFF17精确句柄合同下一边界是RevoluteTask，不能把动作完成等同升级特效完成。

Skill17006的“未产生”旧失败已由GDB纠正：原17057→17011→17001实际创建永久17006
（exist_time=0xffffffff），并非限时列表；原Reset不应移除它。新的保留/context合同进入
真实B1状态复位后在 `Combat actor-state word mutation is not bound` 停止。该结果不证明
限时mutex清理通过，也不允许把永久技能挪入限时列表来通过测试。
原包影像诊断已修正idle查询顺序：数字276／落空2718像素，alpha快照15次入队及绘制、
后续淡出519个差异像素；`full-battle-visual-root-20261112.log`最终仍在实际战斗相机缺口失败，
诊断前缀通过不能作为完整战斗通过。图像与绝对RGB差图已查看并保存在同目录的
`full-battle-visual-20261112/`。

永久技能回合分支接入后的 `full-battle-permanent-turn-root-20261112.log` 不再在非空技能
门禁异常退出，但在36000帧内未产生combat_over。最后自然AI记录为第二只怪物索引61的
普通攻击；必须继续定位真实任务／回合状态，不能加大帧限或直接派发胜利。
新的生产BattleSession/BattleFlow已由 `PAL4_TEST_PRODUCTION_BATTLE` 原包入口实际执行到
同一Stunt选择，其首次失败是未传实际相机，记录在 `production-battle-first-root-20261112.log`。
该入口仍与正常ChapterHost遇敌到返回不同，不能称首战可玩。

`permanent-reset-writeback-root-20261112.log` 已打印原17006完整Reset合同通过（永久技能
保留及B1-B4清理），随后共用退出夹具在 `shared UI page prefix already owned` 失败；
整个进程退出码仍是1。不得将局部通过记录写成退出／退役完整通过。

## 当前验收入口与未完成边界（2026-11-11）

第一章目标为新游戏至离开青鸾峰，包含石沉溪洞剧情与真实可操作战斗。用户最新明确
要求先跑通流程，优化后置：当前不以30FPS作为流程接线和正常遇敌验证的前置门槛，
冻结性能候选，不再进行性能专项构建或A/B。当前未完成，不能以独立战斗/渲染合同
代替正常遇敌验收；下文30/60FPS结果保留为历史证据。

当前Switch基线为0.3.17，保留90号原版存档直接进入Q01的测试入口。0.3.18性能候选
仅已构建、未安装，不作为当前测试基线。工作集中于正常Combat生产组合、真实UI输入、
Physical AMF/效果/伤害/受击任务、战斗结束和返回迷宫。

本轮流程接线验证（2026-11-11，Linux 主机 O2，原始 `I:/Games/original/gamedata`）：

- `pal4_combat_skill_execution_contract` 运行退出码0，包含动态角色注册/退休和技能上下文引用约束。
- `pal4_combat_actor_start_contract` 运行退出码0，包含装备容器扩容、真实属性链目标状态、
  普通攻击真实扣血/通知、主状态重置、死亡状态事件与 joint 同步载荷。
  最新重跑还覆盖 Monster 原动作播放，以及条件技能清理尚未接通时在修改前拒绝的负向断言。
  反应服务在扣血 helper 中为受控观察器，不代表完整攻击动画到死亡任务已接通。
- 最新 `pal4_combat_reaction_owner_contract` 读取原始资源运行退出码0，覆盖 Player/Monster
  两种受击对象的 Miss、QuickMiss、observer 异常清理及 FendOff impact；不代表全部 Wounded/Death 域完成。
- 新 `pal4_chapter_combat_host_services_contract` 读取原始数据库后运行退出码0，
  检查实际 console 图像中的动画队列、清理、相机重置及23个事件订阅。
- 新接入 CEGUI 库的 Main 输入与 joint result 源已编译；最新
  `pal4_combat_ui_stage_contract` 在 EGL 无窗口环境运行退出码0，原始 M01 UI/事件生命周期、
  AoE 随机数和 combat_start 检查通过。此合同仍不覆盖正常应用的完整战斗交互。

测试接线过程中发现死亡事件 helper 会错误读取嵌套的非 typed 同名事件，已修正观察器并重测通过。
后续技能路由重编运行仍退出码0：`pal4_combat_skill_execution_contract` 同时绑定真实
Combat执行器和第二测试provider，让原始Skill17057通过同一解释器派发到第二provider，
随后继续原Combat的随机、属性、技能上下文和清理断言。该第二provider只验证隔离路由，
不代表Scene技能执行器已经完成。日志为
`H:/PAL4/artifacts/combat-mainline-20261111/skill-router-original-root.log`。
随后重编的UI-stage合同以`PAL4_TEST_PLAYER_WRITEBACK=1`实跑退出码0，包含真实M01
UI/AoE和当前直接写回/技能集合清理测试，取代`ui-writeback-first.log`的旧失败快照。
新日志为同目录`ui-writeback-latest-root.log`；它不证明胜利奖励、全部Scene技能回调
或完整战斗返回链已完成。
再下一次重编以`PAL4_TEST_SCENE_PLAYER_SKILL=1`和写回开关实跑退出码0，原始7605
经真实Scene script token与属性owner执行，且此时真实Combat执行器仍绑定同一解释器。
同轮新增受控怪物倒地输入的571240报告检查也执行通过：金钱、经验、掉落和RNG消费一致。
日志为`ui-scene-skill-report-root.log`；倒地状态与随机流在检查后恢复，因此该证据是
报告算法合同，不是自然战斗获胜或实际奖励发放的证明。
随后`ui-passive-writeback-root.log`原包运行退出码0，开启scalar、collection、passive
收集及非空永久技能写回四项开关，真实Scene上下文和写回检查通过。`ui-growth-root.log`
也退出码0：在独立受控升级输入下检查原UpgradeData、五灵保留、HP/MP恢复和绝招学习去重。
这两项尚未证明实际胜利后自动发奖或正常应用调用已完成。
上述是局部行为验证，不能替代普通遇敌、自然战斗结算、返回迷宫或整章验收；
未构建或部署新的性能候选，Switch 基线仍为0.3.17。

随后流程批次：原始资源 `pal4_combat_actor_start_contract` 再次退出码0，新增未上场
reserve Player 仍派发离场事件而不访问模型的回归，以及 QuickWounded→QuickDead 的
共享任务工厂、event43、队列执行和退休。QuickDead 的 actor544 仍为受控观察器，
普通 Dead 与生产死亡生命周期尚未接通。Wounded/QuickWounded 和 FendOff/QuickFendOff
受控原始模型合同也已退出码0；motion、effects、death 的测试替身不算生产验收。

新增原始 CPK Action 页生命周期/Enter 点击真实按钮的
`pal4_combat_ui_original_contract` 和 M01 `pal4_combat_ui_stage_contract` 均实跑退出码0。
独立 `pal4_combat_physical_original_contract` 曾实跑退出码1，第一边界为
`Physical fixture startup factory did not establish real ready actors`：现有受控启动
factory 未执行真实 ready/BecomeAlive。此失败已由后续生产启动工厂接线取代：最新
原始M01请求合同运行退出码0，经过真实 StartFactory、源玩家属性准备、Monster/Player
入场和动作服务、Physical AMF、普通命中、Wounded 与 EndAction，首击目标HP从30变为12。
实际反击系数读取属性链slot140及共享GetFloat584，未直接改写HP或重置随机源。
同轮还验证了真实附件特效的typed十二字节事件、动态T1、引用释放和两条动态记录清理。
随后接入真实librw动画／根变换／材质消费者与生产死亡重置、actor544：原包合同再次
退出码0。实际启动种子138864282，首击HP30→11，第二击暴击11→0，收到一次真实
ae_become_dead，断言facet4及任务队列清空，并完成附件重绑定、错误组拒绝和引用清理。
日志：`H:/PAL4/artifacts/combat-mainline-20261111/physical-fatal-native-renderer.log`。
本合同直接提交第二次命令，没有验证自然回合；没有提交实际渲染帧，不能证明透明队列
相位正确。自然回合、结算、普通应用组合及Switch真机仍待验证，不能据此宣称首战可玩。

随后增加实际400字节System+424 owner、原事件槽和原始暴击预览消费者，暴击路径进入
原EFF3。DynamicStripObject已接共享对象、段更新和几何算法；宿主strip合同退出码0。
当前真实EFF3运行的下一边界为 `particle collection path is not bound`，对应原lz3.2
的逐粒子EffectVisualObject/GeoPlane集合路径，不允许改用普通PTank或跳过该对象。
日志为同目录 `physical-manager-strip.log`；原CPK诊断为 `EFF3-original.json`。

同目录 `ui-repeat-latest.log` 的原始M01 UI合同退出码0，新增实际目标选择、任务复制、
repeat_action输入指针、stop_select_target/re_close_ui_control次序及空闲重按检查。
它仍只覆盖共享流程的受控组合，不能把它称为普通应用中全Combat UI已可操作。
`screen-catalog-cold.log` 冷启动／清理合同退出码0，使用真实librw相机与颜色／深度资源，
检查15个原目录项；shader激活和整帧合成仍明确未绑定。

最新组合已将两只2501的真实回合／AI放在玩家攻击之前，读取原AiConfig/AiProperty、
AI_TYPE、真实属性、舞台与同一SkillSystem随机源。首次实际运行停止于
`Combat AI selected action domain not bound: 0`：种子141731117，actor1的AI_TYPE25、
team state5、enemy state3选择原doCureAction，随机索引1。日志为同目录
`monster-ai-first.log`。因此不能声称怪物已经完成实际攻击；后续须按共享Cure选择算法
处理真实技能和原版回退条件，不能固定改成普通攻击或调整种子。
原EFF3粒子collection已补逐粒子EffectVisualObject/GeoPlane并独立运行回归通过，
后续镜像字段修正已随原始CPK的lz3.2离屏GPU合同重编运行通过：50个粒子、100个三角形、
8858个非背景像素，停止发射后自然耗尽及实例释放通过。日志为同目录
`eff3-collection-original-root.log`，图片和绝对RGB差图在同名目录；完整EFF3的暴击事件、
其他子对象及整场战斗仍需组合回归。

M01 材质淡出离屏回归退出码0：已绘制帧保留原材质、后续帧读取新材质。
该路径当时未传SceneRenderQueue，因此不能用此结果证明延迟Atomic队列快照正确。
证据在 `H:/PAL4/artifacts/combat-fade-regression-20261111/`，包含绝对RGB差图；
软件渲染结果不替代Switch验收。错误后自动返回启动器作为自动测试基础设施并行处理，
实现和尚未完成的真机故障注入验收见 [ERROR_RECOVERY.md](../../game/ports/switch/ERROR_RECOVERY.md)。

HOST组合首次实际运行绘制了原始数字与落空图像，非背景像素分别为276和2718，随后
在`Combat alpha reset requires a bound body and queue`处失败，尚未执行该次怪物AI。
记录为`H:/PAL4/artifacts/combat-mainline-20261111/host-first-seed141731117.log`。
原始PPM及PNG、独立绝对RGB差图在同目录`host-visuals-seed141731117`；已查看落空图像
确实可见。这是typed事件到GPU的诊断图，并非完整战斗帧或PC原版一致性证明。
两条真实渲染队列及准备/输入/音频组合正在接入，尚未以源码语法检查代替运行验收。
后续实际Ready组合已编译链接并用同种子运行，首错为
`Combat ready gate requires initialized request phase 7`，记录于
`host-ready-seed141731117.log`。追因发现旧HOST调度把目标怪物ID固定为2501，导致真实
初始化事件将共享Frame写为6；已改为读取实际System+444。同时原版Ready会无条件发布1，
portable额外phase7门禁已按共享原Commit删除。两项修改尚待同种子重编复跑，不能宣称
自然准备已通过。当前生产阴影/光源、非零Scene技能回写及Stunt目标特效对象仍在接线。
真实2501怪物原数据只提供Stunt15001候选；原H_401_X01_1包含自己的ATK消息和
StopEffect任务，不能拿角色X01动画ATK提前替代命中。该目标特效先前被嵌套
`SequnceAnimObject`预检阻止。新增共享序列动画适配已编译，并以原包
H_401_X01_1/xlz运行几何/纹理、UV更新及重置、位置和释放合同退出码0，日志为
`sequence-anim-original-root.log`。这是单对象合同，预检放行、整段真实EffectPlayback、
完整Stunt父任务/GOM和自然胜利仍未验证。
完整H_401_X01_1组合探针已依实际ActorManagerEffectAttachment流程启用任务，补齐lz5
纹理资产粒子，并由真实SDL/OpenAL消费者处理音效。`stunt-effect-plan-dual-audio-root.log`
退出码0：帧0消费WE098.wav，帧11接收ATK，帧47收到完成；音频使用dummy/null输出，
不证明物理可听。实际目标hook、伤害技能、父GOM及自然战斗仍由后续组合验证。
新增资产路径后原EFF3集合和strip回归仍退出码0，EFF3保持8858非背景像素，日志为
`eff3-collection-asset-regression-root.log`和`effect-strip-asset-regression-root.log`。

无GPU诊断开关的HOST原包运行已越过Ready，第一只2501通过原候选回退执行普通攻击：
玩家HP210→180，命中1、行动结束1、随机索引17；第二只实际选Stunt15001/目标3后因
尚未绑定任务域退出。记录在`host-ready-ui-terminate-backtrace.log`（此gdb运行未发生
terminate，正常报告exit1，不能因文件名误判）。开启GPU诊断的异常则已定位为测试在
beginFrame之后查询要求idle的资源bounds，并在清理时进一步失败；应修正诊断顺序，
不能放宽librw空闲期门禁。完整trace见`host-ready-ui-visual-all-throws.log`。

测试默认通过`console.py restart-load --slot 90 --host 192.168.1.4`恢复原版
早期青鸾峰存档。0.3.11/0.3.12真机读档通过，角色/剧情状态恢复且不重放片头；
存档写入、复杂缓存恢复、原版读档列表缩略图尚未验收。下面关于完整读档未接通、
设备仍为0.3.6的描述均是历史状态，由[SAVE_LOAD.md](SAVE_LOAD.md)取代。

同一原始存档的普通输入主机路线已从Q01进入M01并抵达真实遇敌边界；当前正常
应用仍停在`registered Combat state has no bound runtime owner`。已独立验证的
System/冷初始化、MatFX、相机、选择框和帧服务尚需组合；Combat HUD事件/输入、
目标与命令执行及战果返回仍是主要接线工作。原始M01的完整519C50单帧探针已通过，
但尚不能代替正常Combat中选择等待阶段的生产组合验收。

0.3.12相机碰撞接入原BSP树后，同Q01固定点120帧：19.80→25.73FPS，
CPU50.42→38.80ms，仍未通过60FPS门槛。原图、差图、采样与门槛结果在
`H:/PAL4/artifacts/switch-0312-save90-performance-20261111/`。
0.3.13已部署，Q01正常中位26.42FPS；真机普通摇杆从90号档进入M01/1并显示第一句
头像对白，120帧中位32.99FPS，无脚本错误。测试后已释放输入并重新读档停回Q01。
新计时将Q01约4.36ms定位到相机/玩家任务，后续继续区分资源/阴影更新与动画推进。
证据：`H:/PAL4/artifacts/switch-0313-save90-performance-20261111/`。
之后的Attack按钮与共享场景阶段仅在主机验证：原CPK按钮→typed目标请求通过；
刷新旧二进制对照的五张Q01帧及提交日志一致，完整章节探针仍在后续包头解析失败，
不能作为首战或整章通过。详见`COMBAT_COMMAND_SELECTION.md`与渲染验证目录
`H:/PAL4/artifacts/chapter-frame-phases-20261111/refreshed-comparison.json`。

## 2026-11-11 后续验证：固定读档、战斗任务与30FPS

0.3.16 已通过 FTP 临时文件上传、SD 读回 SHA-256 核验后更新并成功启动，直接
读取90号原版存档进入Q01。两轮各120帧采样均无计时事件丢失；正常倍率1、未暂停。
场景选项复用候选保持默认关闭，仅本次设备构建显式开启；主机原始Q01帧和提交
顺序一致的证据见 `H:/PAL4/artifacts/scene-options-ab3-20261111/`。
设备稳态CPU中位由0.3.14的37.85ms降至37.25ms，场景选项准备0.929→0.329ms；
0.3.16帧间隔门槛结果仍失败，中位26.80FPS，不能宣称流畅30FPS。
原0.3.13洞穴首句对白的120帧则通过30FPS门槛，范围不包含行走、切场或战斗。

细分计时显示玩家资源更新3.44ms，其中阴影世界同步0.83ms、遮罩提交1.58ms、
逐帧几何标志处理合计0.48ms；嵌套阶段不能相加。性能及新版/旧版并排和绝对RGB
差图在 `H:/PAL4/artifacts/switch-0316-save90-performance-20261111/`。两次设备截图
动画时间与FPS文字不同，不能当作逐像素一致性验收。

0.3.15因新增阴影计时consumer未继承local-exec TLS参数，首次读档崩溃；该版已
拒收。精确ELF符号化定位到ActorShadowBinding内的profile::Scope。0.3.16修复了
实际编译依赖，27条直接计时consumer命令通过新TLS门禁；门禁现接入Ninja构建脚本。
参见 [TLS门禁](../../tools/portable/SWITCH_PROFILE_TLS_GATE.md)。

主机实际原始数据验证已通过：System +412计时队列、+416战斗统计和17回调、
持久+396调度器、三集合按原顺序重置、原M01 Start/AoE随机数及角色创建；
真实M01 Stage UI的7条订阅注册/清理及3类事件也通过。普通Attack目标确认可创建
两份真实任务，驱动共享GOM的Face/Run并实际移动模型，当前明确停在PhysicalAttack
AMF/技能执行边界。Run的完整装备开关/缺动画重载尚未验收；完整攻击、统一UI输入、
正常Combat状态生产组合及战果返回依然未完成。这些通过项不能替代真实可玩首战。

原始M01/1完整519C50世界帧探针已通过Pet、真实PalObject注册表与玩家动画队列，
failure为空，实际提交4个GOB和1个Monster，未省略缺失阶段。证据：
`H:/PAL4/artifacts/m01-worldframe-complete-20261111/world-frame-probe.json`。
该验收是主机离屏单帧，不包含真机战斗或整段迷宫流程。

以下按历史进展读取，失败证据保留用于避免重复走旧路线。

2026-11-11 后续正常路线：实际SDL媒体、既有UI owner与普通输入从NewGame进入M01/1，
15011步/14985次绘制/4203个主动导航帧后抵达story10600、服务75、M01 func2002
instruction1962/bytecode11756。真实首个边界是`registered Combat state has no bound runtime owner`；
仍在state1，请求未赋予、无Combat XML，不算进入/可玩战斗。没有剧情变量/角色变换/
Combat宿主替换。两段片头通过实际媒体消费者明确跳过；dummy音频不算实机声音验收。
见`normal-route-m01-20261111-recovered/driver.json`。此前受控路线及历史边界保留在下文。

视频/3D的外部GL状态交接已修复并通过正常首场景加载；角色原档恢复新增真实Role文本/
HostServer成对数组/禁用技能/InTeam owner接线，75档通过，但装备及完整存读档UI仍未接通。
战斗相机SDK数值与librw消费测试通过；Start、actor事件执行、UI/帧/结算等生产绑定仍推进中。
0.3.7只交叉链接了先前基础代码的ELF，没有NRO、没有真机验收，不能当作最新源代码已发布。

2026-11-11 当前结论：默认应用的新游戏/普通输入Linux路线已载入M01/1，无脚本错误；
受控M01实际SDL媒体续跑使用精确MPG123后端，已执行服务128并通过普通方向输入
到达真实Combat请求：frame7086/story10600，M01/combatWorld、两只MonsterId2501。
受控测试随后在Combat Entry主动停止，尚无可玩战斗。原路线在墙前受阻的记录
已由修正路线替代，未修改碰撞、角色变换或剧情。证据maze-real-mpg123-036。
此前1889重新入场和1958服务128均是已推进的Linux历史边界；Android最新同轨实跑
证据仍是下述1889，未把Linux推进外推到Android。

Switch最新0.3.6已编译，但设备离线尚未更新/测帧，最后0.3.2的真机60FPS门槛仍为fail。
此前每帧233MB环境复制推断已撤回：真实Q01距离图层UV表为空，旧代码本来不复制；
粒子缓存实测更慢亦已撤回。原档Inventory与其后至EOF的完整载荷均通过75档逐字节验证，
完整运行时恢复/存读档UI未接通。
迷宫完整流程、实际Combat六类服务及第一章终点仍未完成。见
[真机问题与证据](../history/switch/PLAYABILITY_20261110.md)。以下按历史记录读取。

2026-11-10 嵌套特效已越过1456：原HW_TH03.1外层／内层与Play／Stop／Message
任务已组合；Linux／Android完整特效167次更新自然退休，三份报告原始字节一致。
当时同一受控迷宫路线两端均到剧情10600／func2002 instruction1889，失败于怪物
重新入场未绑定；4938次绘制、32条对白／64次确认、2929条移动记录一致，未请求战斗。
怪物入场修复正在复测前整合。最新独立队列门控修正尚待GPU复测，不能扩大为完整
视觉或第一章验收。详见[EFFECT_NESTED.md](EFFECT_NESTED.md)。下方1456及更早
阻塞均为历史；受控入口不代替正常新游戏路线。

2026-11-10 嵌套依赖预验证：递归原HW_TH03.1后确认内层H_TH03需Cylinder RotateTask。
现已接共享效果旋转任务及真实Cylinder旋转facet；Linux／Android内层10对象／35任务
均140次更新自然完成，31种yaw、实际矩阵及三份报告逐字节一致。四项共享测试、
H_078位置／H_080重复实例回归通过。外层EffectObject和Play／Stop／Message及嵌套绘制
仍未接通，主线1456未通过，不算完整HW_TH03.1验收。详见[EFFECT_ROTATE.md](EFFECT_ROTATE.md)。

2026-11-10 服务139接线：复用共享ScriptEffectCallbacks::CreateOnPlayer和原创建流程，
角色位置在任务启动前传入，临时句柄清空不停止实际特效。Linux／Android原H_078独立
服务测试通过且记录相同。原始HW_TH03.1的点号文件名误拒已修复，两端从CPK读取解析
一致；实际该资源调用仍失败于EffectObject未绑定，后续还需PlayEffect／StopEffect／
Message任务及嵌套目标。主线1456节点尚未通过、未请求战斗；详见
[SCRIPT_WORLD_EFFECTS.md](SCRIPT_WORLD_EFFECTS.md)。

2026-11-10 重复特效实例修复：H_080每条ObjectList引用保留独立实例，模板标识与实例
标识分离，原精确引用检查未放宽。Linux／Android四实例、独立任务、两轮重启及释放
测试通过且报告逐字节相同；Linux／Android洞穴续跑一致推进到func2002 instruction1456，当前缺
服务139（giEffectPlayWithPlayer），26条对白／52次确认、4432次绘制，尚未请求战斗。
989错误为历史。详见[EFFECT_INSTANCES.md](EFFECT_INSTANCES.md)。

2026-11-10 PositionTask接线：复用PC共享任务、配置与Gom调度，Billboard实际位置与
librw绘制矩阵贯通；独立EffectRandom保留零宽范围抽样。原包H_078在Linux／Android
均57次更新完成，两个实际对象移动，四份位置／状态／随机报告逐字节一致。
四项共享测试与两平台各七项生产语法检查通过。Linux／Android洞穴续跑一致到func2002 instruction989，
4011次绘制、20条对白／40次确认，Jeffect003/H_080的重复模板实例引用失败；尚未请求
战斗。705的PositionTask失败为历史。详见[EFFECT_POSITION.md](EFFECT_POSITION.md)。

2026-11-10 声音对象／任务接线：共享Sound3DObject与PlaySound3DTask已接实际音效服务。
H_081的flag0走原版二维采样分支，完整10对象／35任务独立组合通过；现有SDL播放端
完成WE050.wav真实PCM解码、播放与结束回执。Linux／Android隔离洞穴续跑均推进到
func2002 instruction705，当前Jeffect002缺PositionTask；3333次绘制、17条对白、
34次确认、1324条移动记录一致，Jeffect001场景截帧通过，仍未请求战斗。
这是新增2条对白／4次确认，不能把确认数当对白数。详见[EFFECT_SOUND.md](EFFECT_SOUND.md)
及其final-audit.json。下方Sound3DObject未绑定记录为历史，完整正常路线／战斗仍未验收。

2026-11-10 Billboard接线更新：复用共享EffectSystemObjectF／EffectVisualObject，
接入原包纹理、GeoPlane网格、真实场景相机和移动绘制消费者。两个原包公告板实绘通过；
删除了粒子适配器错误拒绝H_081寿命0.5／偏差1及寿命1／偏差1的额外限制，原算法未改。
Linux／Android最新续跑仍在func2002 instruction529，当前缺Sound3DObject；完整H_081还需
PlaySound3DTask。未显示完整Jeffect001、未发起战斗请求，不算新剧情节点验收。
最新双端记录与范围见[EFFECT_BILLBOARD.md](EFFECT_BILLBOARD.md)及其final-audit.json；
下方Strip／Billboard未绑定记录为历史。

2026-11-10 StripObject接线更新：共享PC配置／帧／颜色／UV／网格逻辑已接移动端真实
对象和绘制消费者；Linux／Android独立原包实绘、状态和顶点字节对照通过。
实际M01续跑仍停在同一func2002 instruction529，错误已变为BillBordObject未绑定；
H_081整体尚未显示、未发起战斗请求，不能将此记为新剧情节点通过。
下方StripObject失败属于此前记录。最新范围、严格图像回归失败和证据见
[StripObject接线](EFFECT_STRIP.md)；真实Combat、战斗操作／结算／回迷宫仍待完成。

2026-11-10 首战触发续测：从受控原包洞口开场，使用真实方向输入自然触发
M01 func2002；最新3150次绘制前缀到剧情10400。已补服务249到共享PC编号定位，
韩菱纱实际位置(-1622,46,1411)。玩家显隐、怪物离场和编号转向已接共享PC逻辑。
Linux／Android最新均推进到func2002 instruction529：显示Jeffect001时
StripObject特效工厂未绑定。3150次绘制、15条对白与1141条移动记录两端一致；
真实 Combat provider仍需接入；未到战斗请求、未验证可操作战斗。

上述安卓实跑已完成：同样3150次绘制、1141个普通输入/位置记录、同一
func2002/instruction529/StripObject失败。编号定位／转向、player合同、
26项原怪物管理器合同和重复显隐／离场回归通过；路线失败
保持失败记录，真实 Combat 注册、入场、操作、结算和迷宫恢复仍未验收。
玩家实际场景生命周期及图形退休边界见[PLAYER_SCENE_SCRIPTS.md](PLAYER_SCENE_SCRIPTS.md)。
怪物离场、编号转向及最新原包路线见[MONSTER_SCRIPT_VISIBILITY.md](MONSTER_SCRIPT_VISIBILITY.md)，
完整证据H:/PAL4/artifacts/switch-monster-hide-20261110/final-audit.json。

2026-11-10 此前隔离开场验收：Linux／Android模拟器均已通过原包 Q01 func1006
调用者→M01开场12句→10400→教程17关闭→解锁→180帧普通输入，120帧实际
移动。双方2189次绘制、12条对白及180条移动记录一致，退出码均0。
181服务已接真实 ArenaSkillState／共享原版标记恢复算法。该诊断预设入口状态并
使用受控 Combat host；真实应用 Combat provider、实际战斗及战后返回仍未完成。
完整证据：H:/PAL4/artifacts/switch-maze-gameplay-20261110/final-audit.json。

2026-11-10 迷宫接线续测：实际非空怪物 owner 已组合，原包 M01 隔离诊断创建
八只真实怪物并执行到第410次更新的首句对白，411次绘制和活动帧内截屏通过。
原 type2 玩家分支已改用既有共享规则。真实应用 Combat provider 仍未绑定，
不将该受控直接装载夹具计为正常路线或战斗验收。本文下方的“非空服务尚未
组合”是此前失败状态，最新证据见 SWITCH_CHAPTER_PLAYABLE.md。

2026-11-10 当前目标与执行顺序见 [Switch 第一章可玩](SWITCH_CHAPTER_PLAYABLE.md)。
正常新游戏路线最近一次 librw 实跑已通过普通输入完成取弓、绕行到洞口，
由原始 Q01 func1006请求 M01/1；该完整路线尚未因隔离洞穴测试通过而重新验收。
非空怪物组合现已实现，但实际应用的真实 Combat provider仍未绑定。
下方各日期记录保留为历史模块验证，不能据此认定洞穴战斗或第一章已可玩。

更新时间：2026-11-05。用户已明确将当前优先级改为打通主线流程；存读档保留现有成果，暂停继续扩展。最新验证顺序恢复为安卓模拟器快速验证，第一章通过后再编译NRO并上Switch真机验收；此前暂缓模拟器、直接测试Switch的安排已被替代。

## 验收终点与当前现场

从新游戏开始，完成青鸾峰、小木屋、取弓、石沉溪洞剧情及战斗，直到离开青鸾峰。
以PC原版为逻辑真源，以相同输入下的剧情变量、脚本调用、位置、事件、场景和战斗结果辅助验收。
画面对照必须同时提供并排图和绝对RGB差异图；不把资源装载或受控探针当作完整流程通过。

2026-11-04 Switch 0.2.28实际运行已到达剧情值10300。
Q01原CSB的func1006调用65：giArenaLoad("M01","1","",true)，
宿主以`populated monster scene owner is not implemented`拒绝新场景。
这是2026-11-04的历史主线失败；当前接线／隔离验证状态以上文为准。证据位于
`H:/PAL4/artifacts/switch-mainline-20261104/errors-20261104-191413-319875/error.json`。

## 本轮整合与实际验证（2026-11-05）

### wave18 属性重建、场景随机源与调试时间

用户已明确批准限定RenderWare数学兼容模块，替代下文各历史轮次的“待决定”状态。
优先隔离Length／Normalize及其必要依赖，原EXE／匹配SDK逐位合同后再接真实消费者；
不将该许可扩大为碰撞树私有算法重写许可。

CombatPlayerModel属性重建复用共享538BC0与GameDataRaceStats；支持无技能集合及
不附带技能效果的装备数值，未绑定的技能在修改属性前拒绝。原装备数据、重复重建和
拒绝分支的Linux／Android合同均通过，尚未接通完整战斗创建／技能／逐帧流程。
SceneObjects声音延迟接同一个GameplayCrtRandom，包含原调用者的可选播种和必取一次随机数；
不以独立随机源代替，实际GOB可变clump后端仍待绑定。
DebugPlayback的STEP_MS改用原版409280常量乘法，17ms不变，18／20ms修正1ULP差异；
普通实时调度不变，双平台合同通过。

地面SDK对照确认：保持局部顶点并先转换有限线段会影响受控样例的最终Y。
但1200条查询中，公开交点宏线性扫描与SDK碰撞路径有76条不完全一致（74条同fraction的
三角形选择差异，另2条边界命中／fraction差异），因此未将线性扫描替换进生产查询。
原held帧内部fraction尚未直接采集，不宣称已修复该帧第一分叉。
证据见 `H:/PAL4/artifacts/android-mainline-wave18/movement-evidence.md`。

本地master仍为配音提交1e4e68e2，已包含于当前分支，未配置远程；
现有移动配音链的对白／音效／设置双平台六项回归通过。未重启held游戏或重新验收真实MP3。
本批48项模块执行46通过、2项仍因真实INVINCIBLE资源的particle collection未绑定失败；
另4项Player／调试时间合同通过。完整结果见wave18的final-results.json与targeted-results.json。
这些模块合同不等于新游戏至离开青鸾峰验收通过，未构建NRO。

### wave17脚本状态入口、伤害绘制与战斗入场事件

接通脚本服务231（原giEnableSTS）到共享ScriptStatusMode／426B70，再到实际状态窗口、
角色动画速率、怪物追逐控制、效果和音效。原资源合同经过真实测试脚本→窗口打开→Enter关闭→
共享426D10成功分支，验证控制／怪物恢复与原WA32音效。场景为明确空怪物的受控夹具，
不计为自然剧情验收。原WA29..WA32已复制到模拟器并逐文件读回核验SHA256。

伤害使用共享426910，实际修改PlayerRoster属性并同步战斗传输源；反馈记录、动画和队列
复用原算法，原RoleHpDec字体通过CEGUI实际绘制。原资源测试验证缺投影时HP不变、
两次投影、HP／战斗源一致和队列自然到期。真实相机的匹配投影仍待实现，当前只用明确
标注的受控投影验证管线；动态缩放后的资源包围盒刷新等价性仍开放。
截图和范围见[场景伤害说明](DAMAGE_FEEDBACK.md)。

战斗新增SystemManager stage／alive／dead同步消费者、实际行动状态／进度owner和
Monster基础属性链复活处理；入场前登记行动facet，复用共享回调／Update，重复alive会
清进度但不重复登记。调度与Monster状态事件在订阅前强制使用同一个CombatSystem状态owner。
完整行动速率、技能、非基础属性链、逐帧回合执行和完整角色初始化仍未闭合。

新增可选OpenAL原生空间声音后端，依赖版本／源码哈希锁定。有限循环使用回调缓冲连续
输出PCM，同一个source支持暂停／恢复。Android x86_64构建及null后端合同通过；游戏监听器、
GOB场景启用和实际设备听觉尚未接通，也没有证明与Miles衰减一致。默认游戏构建不启用此
可选依赖，不能以此声称环境音已经可听。

模块回归48项：46通过、双平台原始INVINCIBLE collection仍失败；最终Android原资源界面
3项、原生OpenAL1项均通过。Android原生库与Linux SDL完整程序编译通过，O2／符号／j6。
没有安装APK、推进旧游戏或编译NRO。实际同输入验收仍停在历史第411帧的数值分叉。
证据目录`H:/PAL4/artifacts/android-mainline-wave17/`；RenderWare限定数学兼容方案已重新
提请用户决定，尚未收到答复，未私自实现被SDK排除清单禁止的数学算法。

### wave16状态小游戏、战斗状态事件与场景声音生命周期

真实ClickGameWindow／RepeatGameWindow已从原CPK接入Android和SDL共用CEGUI会话。
纠正了事件归属：49F5D0／4A2090调用的是4BFED0 HUD显隐入口，不是4BFD20跳跃提示入口。
426D10读取真实窗口可见性／范围；公共确认输入按原Enter按下／释放分派，并阻止确认泄漏。
状态窗口随实际界面析构解绑；计时在世界帧后、arena ready时推进，不在绘制时推进。
426B70激活生产者和状态结束后的伤害／怪物／动画／音效仍未闭合，未声称实际剧情已触发。

战斗Monster的统计重建现在生产有作用域的类型化me_state_changed记录，由共享57B570
消费并写入借用的同一CombatSystem状态owner。事件来源与嵌套派发隔离，派发期间保留
actor lease；完整alive、属性链、SystemManager和后续初始化仍需真实服务。原数据创建合同
使用受控平台服务，不能视为完整战斗已可玩。

SceneObjects新增原GobSound配置／tick／暂停恢复与独立3D声音命令owner的接线。
同一句柄暂停恢复，析构会停止剩余句柄，后端失联也不跳过所有权清理。资源读取／WAV检查
拆入独立声音库，避免场景库依赖整个脚本VM。真实监听器／空间音频平台后端尚未绑定，
未绑定路径继续保留原先行为，不以此宣称环境音已经播放或与Miles一致。

模块回归48项：46通过、2失败（双平台原始INVINCIBLE collection粒子仍未接通）。
最终Android原CPK／EGL的HUD/教程、帮助和系统菜单3项通过；Android共享库与Linux SDL
完整程序链接通过。战斗创建首轮host结果使用了冻结前的调试测试产物而失败，证据保留；
最终冻结测试重新构建，Linux／Android均通过，未放宽断言。详细命令／哈希和复验日志在
`H:/PAL4/artifacts/android-mainline-wave16/`。旧游戏现场只读确认仍为第411帧；未安装APK、
未推进游戏，也未构建Switch。因此不是新的同输入流程／视觉验收。

### wave15输入门控、控制台所有者及战斗创建入口

本批完成426D10状态模式poll、真实HUD的F6按下／释放门控、取消时方向输入重置、
ChapterHost共享console可见字所有者，以及状态持有XML驱动的战斗演员创建适配器。
创建顺序、stage插入后同步事件、PlayerStage判断、外来owner拒绝和部分失败保留均有合同检查。
完整角色技能／动作／特效初始化仍需真实平台服务，受控提供者测试不代表战斗已经可玩。
状态注册尚未接到实际主循环，完整424750、原版无敌collection资源及数学精度分叉仍开放。

Linux与Android x86_64模块回归42项：40通过、2失败。两失败均为原始effect.cpk的
INVINCIBLE报`particle collection path is not bound`；不跳过或伪造资源。Android原CPK／EGL的
HUD/教程、系统菜单与帮助3项通过。Android共享库和Linux SDL完整可执行文件链接通过。
命令、二进制哈希和失败日志位于`H:/PAL4/artifacts/android-mainline-wave15/`。
没有安装新APK、没有推进held游戏现场，也没有编译ELF／NRO；不是第一章流程验收。

本批之后复核两个本地master仍为1e4e68e2，已经是HEAD祖先；未配置远程，没有新提交可拉取。
配音对白／声音／设置双平台6项通过；真实MP3历史专项及当前未重测的范围见
[移动端剧情配音](DIALOG_VOICE.md)。

### wave14控制器前置计时、实际HUD与状态注册

原424750开头的无敌计时块提取为单一共享步骤。完整帧和ChapterHost当前前置路径调用
同一实现，继续使用实际EffectPlayback句柄，先更新位置／到期清理，再进入状态和UI。
这不代表完整控制器帧门控或真实无敌特效已经通过。

条件模式恢复和重置接入实际CEGUI `portrait.xml/BtnRun` 所有者，复用共享4240C0与
MinimapSceneUiMovementDisplay。HUD在新游戏脚本推进前从原CPK创建并登记；跨场景保留，
析构撤销回调，缺失所有者明确失败。安卓真实CEGUI资源探针通过提前构造、销毁撤销和
模式0／1／2立即更新真实按钮图片的检查，未用逐帧懒刷新掩盖缺失接线。
详见[控制器HUD验证](HUD_CONTROL_VALIDATION.md)，其中保留PC原版参考、安卓探针并排和绝对RGB差异图。

新增状态注册所有者，复用共享PALGameIV注册、查找和切换算法，保存真实状态对象与generation，
同步执行Leave、光标、日志、Entry及时间写入。Combat绑定检查同一readiness对象和generation；
部分入场失败必须由宿主确认实际资源清理后才能退役。
模块合同从注册Scene1切到Combat3，读取原请求／M01世界／翻译CPK，再返回Scene1；
UI、相机及完整战斗回调仍是受控夹具，尚未绑定到实际ChapterHost主循环。

角色清理后的绘制消费修正为读取实际atomic回调；8450重置恢复默认回调后不再强制距离裁剪。
8452、透明队列及完整可见淡出仍待接入。

Linux与安卓合计34项合同：32项通过，2项真实INVINCIBLE原包检查失败，
均明确停在`particle collection path is not bound`。失败已保留在
`H:/PAL4/artifacts/android-mainline-wave14/final-results.json`；另有安卓真实CEGUI资源检查通过。
原无敌脚本含集合billboard与PTank两个发射器，集合路径需要实际quad／相机／匹配数学服务。
未删除检查、伪造发射器或把合成测试替代原包验收。依赖证据在同目录
`INVINCIBLE_COLLECTION_DEPENDENCIES.md`。

本轮已编译安卓共享库及独立探针，未生成或安装新APK，未生成NRO或推进保持中的游戏输入。
第一章、完整战斗与精确移动仍未通过，数学兼容路线仍待用户决定。

### wave13战斗请求所有权、状态特效与淡出材质

`CombatRuntimeOwner`新增直接借用`ChapterCombatRuntime`的组合入口。
Entry深拷贝请求，Start读取状态自有XML；临时派发句柄在返回后失效。
readiness、UI、相机与角色创建仍要求实际平台所有者，没有以空服务补齐。
请求／配置／共享怪物创建算法提取到`pal4_portable_combat_request`，Scene与Combat共用，
避免Combat反向依赖整个arena或重复编译同一实现。

控制器状态效果的UpdateContent调用接入实际`EffectPlayback::Stop`；
到期前的模式／肖像和伤害服务仍有缺口，因此不声明完整状态到期路径通过。
淡出材质更新改为共享662610／6625D0逐atomic遍历，只修改实际引用的geometry与material。
原geometry标志保存在每个实例，未引用材质及其它实例保持独立；缺失旧元数据时在入队前拒绝。
此共享材质操作归属actor模块，Combat模型复用同一实现。可见淡出和完整资源退场仍待接线。

Linux与安卓各13项，共26项合同全部通过，包括原CPK驱动的战斗请求、M01场景所有者、
特效资源、ChapterHost现有门禁以及Player／Monster世界回归。原包测试与无资源测试分开执行，
没有把无参数测试中的原包SKIP记为原包通过。结果及可执行文件SHA256在
`H:/PAL4/artifacts/android-mainline-wave13/final-results.json`。

WTA材质取证确认003环境贴图为64×64，系数位值0x3d4ccccd，五个atomic的材质均为
SDK MatFX环境效果2；已有游戏适配器与SDK逐材质验证通过。
证据在`H:/PAL4/artifacts/android-mainline-wave12/WTA-environment-evidence.md`。
这只是材质调用链取证，移动GPU尚未接入该效果，不等同于最终画面通过。

模拟器只读状态再次确认Q01／Q01、game_frame411、800×600；PC两个原版进程均仍存在。
本轮无游戏输入、无新截图、无APK／NRO，当前游戏现场没有消费上述新源码。
精确移动的RenderWare数学兼容路线仍待用户决定，完整ChapterHost入洞及战斗尚未通过。

### wave12玩家入场与具体子模型所有权

Player自有缓存复用共享stage生命周期，mode2的Player列表与Monster列表独立持有租约。
mode3世界保存实际池子模型的稳定借用；离场遍历真实缓存条目，不借用未来可改变的Current指针。
入场阵型只取真实Roster条目，真实`re_join_scene`订阅缺失或类型不符时先拒绝再避免副作用。
池子模型新增唯一资源组件所有权，归池停用、驱逐关闭；失败保留组件以便显式重试。
渲染期间位置和资源组件修改共用门禁。池、Player缓存和Monster绑定拆分为独立实现文件。

证据目录：`H:/PAL4/artifacts/android-mainline-wave12/`，最终结果见`final-results.json`。
Linux与Android x86_64各22项独立检查全部通过，共44项，包含6项对白／声音／设置检查。
本轮只运行独立Linux／安卓合同，没有推进保持中的原版或安卓游戏，没有新APK／NRO或截图。
实际手部CPK／纹理／材质／变换／效果所有者、GPU场景消费、ChapterHost完整战斗闭环仍未完成。
原版SDK手部矩阵探针仅为后续数学服务证据，不能用常量代替生产计算。

再次核对两个工作树的master均为`1e4e68e2`，当前分支已包含配音提交；没有配置远程。
配音延用现有原资源内存读取和平台播放链，本轮复测对白、声音与设置合同，详见[DIALOG_VOICE.md](DIALOG_VOICE.md)。

### wave11将Player模型切换到实际缓存、接入装备选择

Player不再在构造时加载第二套Actor／Playback。Roster注册后绑定其唯一自有缓存，
Model／Playback只能借用激活成功后的实际资源；缓存构造入口已限定给Player，
旧的独立外部缓存入口及Player／Monster／Roster不再消费的资源source参数均已清理。
资源读取由真正使用原CPK的CombatModelPool负责。
清理时先检查全部外部借用，再关闭自有缓存，最后二次检查所有借用并注销，支持失败后重试。

新增[战斗玩家装备选择](COMBAT_PLAYER_EQUIPMENT.md)，作为实际缓存的激活服务，复用共享539EA0。
原Q01装备3501选择WTA／WTA1，原M01的3526选择先左后右的两个WL01请求；
测试直接从原CPK检查这些成员，未模拟一场战斗或实际挂接手部。
实际手部资源／变换／效果接收者仍待实现，不能把受控接收者接进游戏作为完成路径。

原DFF decoder保留geometry的完整有序user-data数组及atomic frame索引，支持真实8451前缀查询。
不再用frame名字猜挂点；隐藏也读取geometry来源。旧运输缓存缺少元数据时明确拒绝查询，
未证明的多字符串扫描明确拒绝，全actor新元数据累计限制16 MiB。
详见[Actor资源格式](ACTOR_FORMAT.md)。

最终宿主和安卓各18项检查通过，共36项；其中挂点探针在两端直接读取CPK成员到内存。
101／103／WTA共170个atomic的数组顺序、重复名称、类型和值分别对SDK输出零差异，
frame索引分别对原DFF零差异，两端共6项独立比较全部通过。
命令、退出码和可执行文件SHA256位于
`H:/PAL4/artifacts/android-mainline-wave11/final-results.json`和`hook-comparison-results.json`。
本轮没有生成／安装新APK或NRO，未推进PC原版／安卓保持帧，没有新的截图对照。

RenderWare数学兼容路线已再次发起明确选择，尚未将未答复当作许可。
相关长度／归一化数值分叉仍未验收，手部变换也需要匹配的数学服务。
wave11时实际Player stage／世界接入仍未完成；wave12已补充上述模块接线。
第一章、完整战斗循环和结算仍未完成。

### wave10战斗世界、Player本地缓存与生命周期复核

新增`CombatWorldScene`，从原始CPK加载实际M01世界及存在的环境层，按原顺序订阅四项mode3事件。
原32位入口和便携入口共用`WorldManagerStageEvents`的解析／子模型／空值顺序。
真实CombatStageEntry现在可以连接这个场景成员消费者；遍历借用绑定当前的Actor、Playback和位置，
不建立第二份模型。离场仍写`(0, FLT_MAX, 0)`并保留成员；真正归池前必须成功解除成员。
详见[战斗世界资源与场景事件](COMBAT_WORLD_SCENE.md)。

复核及负向测试修复了以下实际所有权问题：

- 拒绝渲染期间Refresh后，旧异常补偿会绕过场景直接归池；已去掉这条回收路径，保留失败部分状态。
- 激活服务可能在挂接资源后抛错；现在执行服务前先建立双向所有权，失败成员保持待完成且阻止渲染，
  直到重试或显式解除。测试包含实际借用Actor指针后抛错，验证后续归池会解除借用。
- 直接SetPosition也通过场景修改门禁，不能绕过事件在渲染遍历中改位置。
- 注册表增加实际借用租约：stage每个条目、已借出怪物子模型及Player缓存都阻止提前注销。
  Roster在任何注销前检查全部借用，并在停用回调后再次检查，拒绝后可释放租约并重试。

新增独立`CombatPlayerModelCache`，复用共享5390F0／539120的FindOrLoad／Activate算法和同一个资源池。
停用当前模型时保留Player本地缓存，Close才归池；初始化失败保留已发布状态并拒绝暴露半初始化视图。
装备激活仍要求真实539EA0对应服务，测试为受控接收者。现有Player构造期资源尚未迁移、Player stage／
世界接入仍明确未完成；不能将这一独立owner视为当前真实队员已经入场。

原始DFF解析现在区分纹理坐标集数量与运行时geometry flags；资源加载层复用共享游戏准备步骤`|0x45`。
SDK实际流读取与准备探针覆盖101／402共141个atomic，准备后均为0x77；原始及准备后逐项比较零差异。
探针没有执行后续clump优化，不外推到native-format模型。路径、SHA256、命令和比较负向测试见
`H:/PAL4/artifacts/android-mainline-wave10/geometry-sdk-evidence.md`。
模型初始化还将原RGBA写入实际材质及渲染draw颜色，空相机复用共享Cleanup；
原transform重置、非空手部、阴影与特效所有者仍未完成。

最终宿主Linux／Android模拟器各16项检查，命令、可执行文件SHA256及退出码见
`H:/PAL4/artifacts/android-mainline-wave10/final-results.json`；最初render-refresh失败与修复前结果单独保留。
以上是独立原包合同与共享回归，不是整段原版同输入游戏验收。
没有构建／安装新APK或NRO，没有推进保持中的PC／安卓游戏，也没有新的截图比较。
第一章仍未通过，下一步是将Player缓存、真实装备及世界接入实际战斗协调器，继续控制器和非空M01组合。

### wave9控制器回归、战斗资源池及配音复核

本轮宿主Linux与Android x86_64各17项独立检查通过，共34项；命令、退出码与可执行文件SHA256见
`H:/PAL4/artifacts/android-mainline-wave9/parent-results.json`和`model-results.json`。
前者保留安卓首次缺包失败，补传原始资源后以`android-combat-world-retry`记录成功；
模型解绑失败／重试新增覆盖使用`host-model-binding-final`和`android-model-binding-final`。

- 控制器状态生命周期的`GetMode`链接依赖已修复，实际场景交互、初始化／重置、缺少所有者拒绝、
  Q01地面及非空M01场景门禁合同通过。伤害、无敌帧、特效更新和完整424750仍有未绑定分支。
- Scene持有Player十二个集合，Combat按共享538660顺序复制独立内容；仅支持原版当前现场已证实的
  空集合，十二处非空输入均拒绝，不能称完整技能传递完成。
- 修正CombatWorld包映射：`CombatWorld/M01`直接读取`PALWorld/CombatWorld/m01.cpk`，
  不再错误映射到`PALWorld/combatworld.cpk`。两端均解析出9123顶点、136批次、33纹理，
  同时验证普通Q01/N01读取未被破坏；全程无离线缓存。模拟器补传文件SHA256为
  `7ca3800e6c8d5646f14029259502c6bb73745b7d666bffc56bc6f7970925b18b`。
- CombatMonsterModel去掉构造期第二套Actor／Playback，改由共享CombatModelPool独占资源；
  Roster注册后绑定，Stage入场直接Refresh。复用原容量12池策略和共享模型挂接／刷新算法。
  帧初始化选择z01并采样层级，原材质／slot、相机与场景停用仍必须由真实生命周期服务提供。
  测试覆盖实际原包、池复用、未刷新拒绝、原NaN／FLT_MAX位置和解绑失败保留资源再重试。

再次检查两工作树的master，均为`1e4e68e2`，已合并且无新增待合入提交；仓库没有配置远程。
移动端配音已接入，Linux／Android的对白、声音、设置三类回归全部通过，见[DIALOG_VOICE.md](DIALOG_VOICE.md)。
真实MP3播放仍以既有配音专项APK证据为准，本轮没有重启游戏或重复宣称听音验收。

当前安装版仍是0.2.40，暂停现场只读快照见同目录`held-live.json`；以上新增源码未装入新APK。
PC原版及安卓保持帧未推进，没有新的截图比较。本轮没有编译Switch ELF／NRO。
非空M01、战斗世界实际订阅／绘制、完整战斗循环与结算、当前行走Y差2 ULP仍未通过，第一章目标保持未完成。

### wave8共享交互状态、真实事件路由及0.2.40复验

宿主Linux与Android各18项检查全部通过（36/36），完整命令／二进制SHA256见
`H:/PAL4/artifacts/android-mainline-wave8/parent-results.json`。本轮新增／推进：

- `SceneInteraction`直接借用`ActorController`持久状态，原425430读写实际words19～22，
  不再保存第二份控制器镜像；选人写入索引并清旧目标。stock移动现在走单一严格输入组件入口，
  实际输入、相机和PlayerFreeMovement所有者保持一致；完整424750仍未接入。
- 复用现有无宿主指针的`NativeScriptEventRouter`，Monster stage通过mode2处理加入／离开。
  `CombatActorRegistry`将同域逻辑payload绑定到实际Player／Monster模型，退休后不复用ID；
  Roster发布和销毁同步注册／注销。入场前检查真实`me_join_scene`订阅的事件名和mode3，
  错类型、错事件、错mode、外来或过期身份拒绝。实际模型刷新／战斗世界消费者仍未绑定。
- Scene Role拥有4条RA文本、8个数值和5条声音，Combat通过共享538660的Role复制步骤消费独立副本。
  在原版40968的保持现场只读取得上述字段；宿主／安卓的Scene、共享传递和Combat三个阶段均通过对照。
  8数值逐字相同，9文本解码后相同；中文姓名原版为CP936、移植端为既有UTF-8，不能称原字节全部一致。
  差异完整保留在`player-role-verdict.json`；这是一个玩家／检查点，不是完整Player传输或战斗验收。

0.2.40主线APK已安装，直接读取用户原始CPK；APK内assets为空，安装读回哈希与产物相同，
精确符号与APK库的ELF build ID一致，见同目录`build-0.2.40/manifest.json`。
从真实菜单点击新游戏，两原视频各在请求可见后按一次X跳过，再按相同坐标／80ms确认重放前25句。
正文、调用数、玩家位置和朝向均与保存的原版检查点相符，教程正常关闭。
这次原版进程没有同步重放，不计作全段逐帧等价。

17ms采样再次得到DOWN帧完全一致；HOLD帧安卓位置位值
`[3289427118,1113817664,3285446573]`，原版保存值
`[3289427118,1113817666,3285446573]`。XZ一致、Y差2 ULP仍未通过。
保持暂停且释放调试按键，当前安卓PID27258；原版40968保持不动。
RELEASE_ALL已收到，但释放帧没有采样，下一轮不能把旧raw方向状态当作新的按键输入。
兼容库路线仍待用户决定，非空M01门禁未移除，本轮没有编译NRO。

![原版保存的保持帧与安卓0.2.40](H:/PAL4/artifacts/android-mainline-wave8/q01-held40-pair.png)

![绝对RGB差异](H:/PAL4/artifacts/android-mainline-wave8/q01-held40-pair-diff.png)

原版图来自此前同一保持边界的副屏客户区截图；安卓为本轮设备截图。尺寸均800×600，未缩放。
动画时刻未同步，仍可见局部材质、HUD弧线及姿态差异；没有作视觉全等或逐像素验收。

### wave7资源读取、身份与离场接线

宿主Linux／Android x86_64各16项合同全部通过，命令、二进制SHA256与退出码见
`H:/PAL4/artifacts/android-mainline-wave7/parent-results.json`。其中32项包含wave6覆盖范围及
Combat入场顺序、控制器攀爬动作、场景解析、资源加载和原始GOB目录扫描；不是第一章整段验收。

- 玩家行走、自由移动、动作、转向、锁定、放置、旋转和入场准备共用`PlayerRoster`逻辑身份入口。
  怪物视图消费同一实际队伍，校验控制器局部`index+1`并拒绝玩家／怪物身份冲突。
  队伍重建仍复用槽位身份，必须先释放旧怪物目标；不声称已有跨代指针模型。
- 怪物owner必须借用实际渲染世界，内部绑定`WorldSegmentBlocked`，不再允许以恒假回调或wall.dff替代。
  原M01及重排记录的120帧组件合同、碰撞回调和生命周期合同已重跑通过。
- GOB文本读取遵循原版`662B30`的零长度规则；实际Q03/Q03S的ZP001空variant已验证。
  两端各解析原包中可用的258份目录／3847条记录，解析失败为0；另34个数据库场景缺少GOB成员，
  只报告缺失，没有创建空文件、修改正式场景装载策略或把缺失算作成功加载。
- 类型4攀爬对象补齐加载器及宿主距离owner漏项；受控加载／交互／动作测试通过。
  上述原包扫描没有找到类型4记录，因此不宣称原包攀爬流程验收通过。
- 怪物淡出离场复用共享相机清理，清除真实内嵌相机的借用字段；非空拥有型相机／武器／特效先明确拒绝。
  世界可见扇区淡出、非空资源释放和几何插件清理仍缺；正常场景帧遇到这类异常仍标记失败。
- 战斗stage owner消费现有怪物HP／MP恢复和入场事件顺序，并检查stage事件确实同步送达。
  受控事件接收器合同通过；实际场景事件路由、技能、完整玩家入场及战斗循环仍未接通。

只读重查安卓应用仍为PID23843、Q01/Q01暂停现场，原版40968／10732均响应。
本轮没有推进剧情／移动、安装新APK或编译NRO，未产生新画面对照。
RenderWare数学兼容路线仍待用户决定；当前Y差2 ULP保持未通过，非空M01门禁不变。

### wave6模块复验与master／配音复核

宿主Linux及Android x86_64模拟器各11项合同全部通过，完整命令、可执行文件SHA256及退出码见
`H:/PAL4/artifacts/android-mainline-wave6/parent-results.json`。覆盖怪物owner、碰撞、玩家属性来源与模型、
战斗名册、既有玩家／控制器、攀爬、物件交互、Q01主次地面、空场景与非空场景门禁。
物件交互测试首次失败是合成夹具未声明完整空EVF缓存；已补齐夹具，未放宽生产校验，失败证据保留。

- 新增共享怪物逻辑身份域，真实管理器、逐实例clump/frame及路径分配在同一后端解析，覆盖失败回滚和关闭失效。
  原版MST资源调用链确认mode=1、extra=0；尚未绑定ChapterHost非空场景。
- 场景玩家拥有两份84字属性，复用共享初始化、装备更新和传输。修正队伍优先级必须同时写入两份记录；
  当前原版Q01检查点实际装备调用重放后168字全部相等。这不是全部玩家、技能或完整战斗等价。
- 次级地面遵循原版429260，仅回写Y，保留输入XZ；原Q01及受控多层合同通过。
  当前实际游戏暂停帧的Y差2 ULP仍未消除，不能用这些合同替代实帧结论。
- 攀爬物件接入实际配置与共享运动入口；生产RW归一化服务、完整控制器帧和逃跑返回仍待接线。
- CombatRoster持有实际资源模型和真实队伍／装备来源；尚无完整技能、stage、战斗循环和结果回写。

本地master仍为`1e4e68e2`，已通过`0d3a30d8`合并；`HEAD..master`为0个提交，仓库未配置远程，
本轮未重复合并。配音已接移动端，历史真实MP3实测和当前边界见[移动端剧情配音](DIALOG_VOICE.md)。
本轮只执行独立合同，未构建／安装新APK，未推进暂停的PC／安卓游戏，也未构建NRO。
第一章仍未通过；下一步继续真实ChapterHost组合及控制器／战斗服务，不移除非空M01门禁。

### 后续源码推进及0.2.38采样（wave5）

- 怪物owner改为借用持续存在的`ChapterGridIdentifiers`，真实动作创建直接消费同一计数器。
  原版PE的`65F0D4..65F0E3`为读取全局`93CF78`、写入对象`+58`并32位后增；
  静态地址位于零填充数据尾部。原始及重排M01连续加载测试验证计数器没有按场景重置。
  其他GridManager生产者与管理器／clump的共享逻辑地址映射仍未接齐，不称完整全局身份通过。
- 淡出严格超过2秒时，先对真实管理器`+564`调用共享`CollisionActor::ClearBinding`，
  再注销碰撞及绘制成员。原M01测试验证两秒整保留绑定，超过后清除，其他字段不变。
  世界渲染仍缺原版可见扇区遍历和atomic去重，未经证明的直接绘制方案已移除。
- 增加玩家战斗模型资源所有者，复制实际场景数值及装备实例，加载独立原始角色和动画。
  原始1001／1002模型及受控装备／健康事件合同通过；完整两份84字属性、技能上下文、
  场景健康状态来源、玩家专用重建、舞台名册与结果回写仍未接通，因此不是可玩战斗。
- 逐次离散移动采样增加实际耗时、初始／最终位置及各阶段位模式，标注模式、命令和有效性。
  未到达的阶段不输出，异常为无效；转向和现代移动不复用旧离散位移。独立探针使用候选17ms
  与当前矩阵的无碰撞计算恰好得到原版终点，却未得到安卓实际终点；这是待实帧验证的缩小范围，
  不能据此判定碰撞或步长已经是根因。下一次APK采样应获取原帧实际输入与处理阶段。
- 调试回执增加请求号，电脑不再将任意较新的回执当成本次STEP成功；旧协议应用在发送前拒绝。
  实现和验证边界见[安卓帧调试](../history/android/安卓帧调试与对照_20261105.md)。

本轮5项宿主、5项安卓独立合同和10项Python测试由主线程复验通过，日志存于
`H:/PAL4/artifacts/android-mainline-wave5/parent-results.json`。
随后0.2.38 APK安装并读回校验，精确符号见同目录`build-0.2.38/manifest.json`。
旧0.2.37暂停快照已归档；PC原版40968边界保持不动。安卓从正常新游戏重放前25句、关闭教程，
正文、调用数、位置／朝向与保存的原版检查点一致；首段影片自然结束，第二段实际按X跳过，
因此本次不是双端同时且完全相同开场时序。17ms DOWN帧仍与原版保存的同帧状态完全相等，
第二HOLD帧复现旧差异。真实`actual-hold38-stage.json`显示请求／墙体处理后位移完全相同，
地面输入XZ已等于原版终点，地面输出才各变化1 ULP。当前正在沿原版主地面查询的Y回写语义修正，
尚不宣称整个移动链已等价。没有构建NRO；完整第一章仍未通过，非空M01生产门禁继续保留。

![原版与安卓0.2.38保持帧对照](H:/PAL4/artifacts/android-mainline-wave5/q01-held38-pair.png)

![同帧画面的绝对RGB差异](H:/PAL4/artifacts/android-mainline-wave5/q01-held38-pair-diff.png)

原版为副屏客户区截取，安卓为设备截图；两端动画时刻未同步，不能按差异图判定视觉等价。

#### 0.2.39主地面回写修复

原版`428E50 → 429040 → 600020`主地面路径成功时复制输入XYZ，只回写Y。
便携`SceneMovement::ProbeActive`此前却将重心插值产生的XYZ全部复制，造成水平坐标额外舍入。
现主地面复用共享`ConfigCompositeCollision::CheckFloorClumpIntersection`回写规则；
次级`429260`分支已发现类似语义但本次未修改，留作独立验证。
原始Q01/Q01的第1399号三角形Linux／安卓合同均验证主地面XZ不变。

0.2.39已安装并读回核验；前25句及教程正常输入重放通过保存原版检查点，DOWN首帧一致。
HOLD实帧的最终位置位模式为`[3289427118,1113817664,3285446573]`，
原版保存值为`[3289427118,1113817666,3285446573]`：XZ逐位相同，Y仍差2 ULP，未放行整个移动链。
证据为同目录`hold39-verdict.json`、`actual-hold39-stage.json`和`build-0.2.39/manifest.json`。
新版只读调试快照另提供实际`arena_world/arena_scene`，避免将启动请求标签`scene=menu`误认为当前场景。

公共Win32 SDK独立加载同一CPK地面成员（158862字节，已逐字节比对），
在同一候选位置命中atomic0／triangle1399。安卓实际探测范围得到Y位值1113817664；
原版已测角色`+DC`推导的范围得到1113817666。受控结果表明上游包围球差异足以造成当前高度差；
尚未观测原版这一帧的实际命中fraction，不声称所有帧因果链已经通过。
详见内部工具`tools/portable/floor_stage_oracle/README.md`；没有私有重写RenderWare算法。

![主地面修复后的原版与安卓对照](H:/PAL4/artifacts/android-mainline-wave5/q01-held39-pair.png)

![修复后同组截图的绝对RGB差异](H:/PAL4/artifacts/android-mainline-wave5/q01-held39-pair-diff.png)

本日后续源码补充（独立合同，不等同于已安装APK）：

- `MonsterSceneGameplay`将玩家查询、脚本交互、组动作、战斗名单收集及技能访问组合在同一组真实管理器上。
  安卓原始M01的八个怪物已连续更新120帧，并完成真实遭遇名单收集；原记录和受控反向顺序均通过。
  这段测试未触发剧情接触或战斗，不能算完整入洞通过。
- 修复尚未选择动画时的更新异常：原版`669010`正常返回0，移植层此前误当成插值器失败；
  现在保留原绑定姿态，不强制猜选待机动画。已选动画失败仍报错。
- 实现怪物碰撞事件进入共享`5A9530`的便携适配器；Linux／安卓用受控球体查询真实DFF几何，
  经SceneCollision触发一次进入、真实遭遇收集和一次离开，遍历中断与注销均通过。
  真实角色移动接敌、ChapterHost生产绑定及完整战斗仍未验收。
- 怪物模型增加真实属性状态所有者，按原记录校验生命值并发出同步事件；M01怪物最大生命70／30已验证。
  已确认原记录当前HP为0，原版531720入场步骤将HP恢复到70／30，再刷新模型并发送加入事件。
  M01已验证初始永久被动列表为空；模型现拥有定时／永久上下文集合与可替换伤害属性对象，
  清理集合和共享531450属性步骤先于入场执行。当前属性覆盖61／84字，非空技能效果、玩家角色、
  生产事件与完整战斗状态路由仍未接通。
- 宿主重置和场景清理已接上无敌特效所有者；合成特效的Linux／安卓清理合同通过。
  真实逃跑返回事件和完整原版控制器帧仍未接通。
- 活动角色淡出队列已具备实际材质写入与离场回调合同；完整离场及距离优化开启时的生产帧顺序仍待接线。

后续源码还修正了两个实际生产参数／传播问题：怪物碰撞放置参数直接取各自已加载管理器的+DC，
不再由场景传统一高度；生命周期在角色更新后同步仍注册的碰撞几何。原M01测试验证了各自参数位值、
移动后旧位置不再接触／新位置接触、严格淡出边界和注销。完整51CB70的摄像机、手部／效果、8452与
几何插件清理，以及世界clump淡出绘制仍待完成。通过门禁的空场景已在ChapterHost实际绑定并推进空actor组，
非空M01生产场景继续拒绝。

上述进展保留非空怪物场景门禁。PC原版逐帧夹具已能在独立进程从正常新游戏到达教程后的held检查点。
0.2.37已安装，重新核对前25句正文、调用数及位置／朝向，正常关闭教程后执行了真实配对UP输入。
首DOWN帧两端位置完全相等；第二HOLD帧真实输入均已消费，但位置首次出现1～2 ULP差异，已停止推进、
释放按键。原版角色半径39.24864578与安卓39.2483101不同；原版还使用RW查表归一化。
逐atomic对照现已定位包围球的首个分叉：同源131个局部球和矩阵有效元素一致，但第0个点变换X差1位；
对相同向量，SDK长度与标准平方根也独立不同。真实SDK流加载进一步复现同样131项结果。
这尚未证明包围球差异独自解释全部位移差异，不按容差放行。相关兼容库路线需要决定，见
[RenderWare数学接口方案](../history/android/RenderWare跨平台数学接口方案_20261105.md)。
证据：`H:/PAL4/artifacts/android-mainline-wave3/paired-up-037/`；安装包与精确符号见
`build-0.2.37/manifest.json`。上述后续源码和移动各阶段位模式诊断均尚未装入0.2.37；
独立合同证据保存在`H:/PAL4/artifacts/android-mainline-wave4/host-results.json`与`android-results.json`。

此前`0.2.33-mainline`及`0.2.34-mainline`各从主菜单按普通输入重放前25句，
正文、调用次数和角色binary32位置／朝向与已保存PC原版检查点对应；均实际关闭教程。
这是保存检查点的重放验证，本轮未重新同步驱动PC逐句输入，不能扩大为逐帧移动等价。
PC参考仍停在教程后相同位置；当前第一章完整入洞／战斗／离开流程尚未通过。

0.2.34增加安卓GL线程调试广播、暂停边界显示、固定毫秒步进、直接Session快照。
模拟器验收已确认暂停中角色／脚本／场景计数不变，17ms的10帧恰增加10次场景更新，
相同请求ID重复发送不多推进，未实现命令明确拒绝。暂停两次截帧及绝对RGB差异为完全一致。
PC原版／安卓同节点的并排图和差异图也已保留，动画未同步，不计逐像素通过。
详见[安卓帧调试与对照](../history/android/安卓帧调试与对照_20261105.md)。

新增源码的独立合同已经在Linux和安卓执行：

| 项目 | 已证明范围 | 尚未证明范围 |
| --- | --- | --- |
| 怪物组动作／追逐入口 | 真实调度器、实际任务取消和指定owner历史释放；记录地址可重叠，清理显式传manager | ChapterHost完整帧服务 |
| 生产owner与接战收集 | 原M01八怪物；原顺序及受控逆序输入均按真实handle收集ID与名称 | 实际接敌进入战斗 |
| 碰撞资源 | 原M01八只DFF注册、姿态同步和注销；单morph Skin的静态库路径证据；共享绘制距离实例 | 原版实时skin命中对照、真实5A9530触发／路由 |
| 碰撞姿态采样 | 共享动作／blend帧计算；碰撞只取层级帧，渲染按需蒙皮；原播放合同通过 | 60FPS实测 |
| 战斗数据库／模型 | 原Monster 91字段127行、Skill 21字段700行；M01实际ID2500/2501；真实402/401模型与源属性 | 活体HP／状态、技能、事件、roster、入场与结算 |
| 控制器与效果 | 共享原分派／无敌／帧入口；真实EffectPlayback合成资源生命周期、剩余时间刷新及停止 | 完整宿主帧、原INVINCIBLE资源和逃跑返回生产者 |
| 战斗请求 | TinyXML深拷贝、逻辑句柄、临时请求释放、原站位延迟分配 | 真实Combat状态3路由与平台服务 |

另根据原始433EA0→51D1A0调用修正native适配器误用的活动记录数组：角色应使用+28C，
而不是场景物件+26C。当前源码MSVC x86定向回归通过；完整native测试受旧预编译接口版本
不一致限制未执行。便携活动角色淡出、真实材质更新和ScriptOnRemove5离场消费仍需接入，
没有用无人消费的镜像列表替代。

新碰撞／模型／frame-only源码在0.2.34打包之后继续完成，已由独立Linux／安卓可执行程序验证，
不能声称当前安装APK已经使用这些尚未接到ChapterHost的路径。证据统一位于
`H:/PAL4/artifacts/android-mainline-wave2/`，包括`android-results.json`、
`android-combat-data-results.json`、`android-collision-model-results.json`和对应宿主记录。
原M01碰撞资源测试的callback数为0，只证明资源与生命周期；不把它当成真实接战验证。

当前实际下一步是将已经通过独立合同的5A9530碰撞／怪物交互与收集服务接到ChapterHost，
接齐活动角色消费、控制器帧和Combat actor／skill／事件／状态所有者，再启用非空怪物场景。
原有门禁继续保留。PC已建立独立帧门夹具并完成上述0.2.37配对输入；旧的普通观察进程仍未
启用该帧门，不能混用两者身份，也不能用普通墙钟按键冒充同输入单帧验收。
当前源码门禁文字已改为列出未绑定的collision events、activity lifecycle、controller frame与Combat state；
不再把已经存在的资源owner误报为尚未实现。判断条件没有放宽。

## 推进顺序

2026-11-04已恢复800×600安卓模拟器并合并master配音提交1e4e68e2。
0.2.30-mainline APK已安装、读回校验并从新游戏验证真实配音自然结束／对白关闭停止；
该版配音专项验收未进行PC同输入画面对照，不将配音验收当作主线节点推进。详见[移动端剧情配音](DIALOG_VOICE.md)。

### 0.2.32开场与教程对照

后续`0.2.32-mainline`已在800×600安卓模拟器与独立PC原版进程进行成对推进：
菜单新游戏、观察到的两段视频各跳过一次、前25句对白逐句比较并关闭教程。
25个检查点的正文、giTalk累计调用次数、受控角色位置和朝向均通过；位置和朝向将JSON
数值还原为binary32后比较，未使用容差。输入发送有独立日志，未直接设置剧情变量或位置。

教程关闭后双方角色均为`(-579,56,-421)`、朝向`(0,174,0)`，位置／朝向差为0。
相机不是完全一致：该观察点eye最大分量差约0.00928，target最大分量差约0.000603，
角度最大分量差约0.001114度。此处是已稳定节点的观察，不是同步帧／相同帧耗时验收，
尚未发送教程后的移动输入，不代表行走、入洞或战斗通过。

对白25与教程均保存并排图和绝对RGB差异图。对白25的平均RGB差为4.412162；
动态背景与动画未同步，不能据此声称逐像素通过。
证据根目录：`H:/PAL4/artifacts/android-mainline-wave1/startup-fixed/paired/`，
主报告为`opening-25-checkpoints.json`和`post-tutorial-state-comparison.json`。

中间版0.2.31因ChapterHost在ScriptStack创建前构造借用它的怪物脚本桥，进入户外Q01时
出现移植端空引用崩溃；已纠正创建顺序，并以真实BeginNewGame、子脚本完成／回收合同覆盖。
失败APK、精确符号及符号化堆栈保留于上一层目录，不归因于PC原版。
修复合同在Linux和安卓通过，随后从新游戏重新完成上述25句及教程对照。

通过版APK及未剥离库已保存至`startup-fixed/build-0.2.32/`，哈希见`manifest.json`。
其APK SHA256为`4d1944514e5240eddf374a053edb97fe10a725f57805a5edc23a0d0bf917f63c`。
此包不包含随后对取消对白时左右布局状态的源码修正；该修正已另在Linux及安卓独立合同
验证下一句沿用右侧布局、显式左头像恢复、停止语音一次、旧等待令牌失效和父脚本恢复，
安卓证据为`startup-fixed/dialog-cancel-android-contracts.json`。合同运行没有重启当前游戏。

1. 补齐M01怪物场景生产绑定：真实members、共享随机源、helper/manager身份、地面与碰撞、玩家查询、交互和逐帧生命周期。
2. 接入接敌、战斗参数、战斗进入／结算／返回，验证必经战斗及剧情继续。
3. 按同一输入继续后续场景、队伍变化和出口条件，验证离开青鸾峰。
4. 主线闭环后继续完整存读档、60FPS及视觉细节。阻碍操作的长停顿／崩溃仍优先处理。

## L01移植接线

主线82a666b已经交付GridManagerMembers::SecondaryElements；不能继续等待额外静态候选生产器。
`ReadMonsterSecondaryObstacles`复用此接口并解析源场景拥有的五DWORD记录，保留word0、浮点位值、
遍历顺序和重复项；失败读取明确抛错。`MonsterMovementWorld::SecondaryObstacles`要求当前网格帧、
同代且仍注册的helper，不允许离场或旧代读取。

M01/1和M02/1原CPK组合探针已改用此真实members读取接口，取消该位置的常量空列表：

| 场景 | 帧数 | 次级读取次数 | 候选数 | 追逐目标／返程 |
| --- | --- | --- | --- | --- |
| M01/1 | 600 | 1546 | 0 | 通过 |
| M02/1 | 600 | 1438 | 0 | 通过 |

探针仍使用受控随机流、显式玩家位置和场景／战斗服务，未执行完整ChapterHost入洞。
M01空范围有原版动态证据；上述M02结果只是便携原包探针，不外推为PC原版M02已验证。
非空、重复、清空及解析失败由合成测试覆盖，不作为原版非空样本。

## 怪物停止／恢复追击接线

便携`MonsterPursuitFrame::SetPursuitStopped`复用原版433830／433800对应的共享函数：
停止时设置+704；仅在+730不为1且+6E0为1时立即进入已有真实返回路径，
恢复时仅清除标志。返回路径继续使用实际碰撞地面、基础运动和追击事件恢复，
不强制瞬移、改为空闲或丢弃追击任务。

`MonsterSceneActors`按已验证的原MST名称遍历顺序操作完整实际管理器集合，
`MonsterSceneRuntime`拒绝未绑定／已关闭集合；部分操作失败后禁止继续推进，仍允许释放。
生成模型测试覆盖空闲、追击中立即返程、重复停止、+730计时门禁、恢复、非法时间和重入；
原始M01资源组合测试覆盖八个实际管理器的标志设置／清除及空场景／未绑定／关闭边界。
这两类测试通过不代表完整ChapterHost已解除非空怪物场景阻塞；生产场景服务与玩家锁定入口仍待接入。

证据：`H:/PAL4/artifacts/switch-mainline-20261104/monster-control-tests.log`，
对应构建日志为同目录`monster-control-build.log`。本轮仅构建宿主测试，未编译Switch ELF／NRO或更新真机。
同一测试源已在Android x86_64交叉构建，并在800×600模拟器执行通过；原包组合直接读取
模拟器已有原始CPK，追加覆盖按原遍历顺序在第二个管理器失败后的部分状态与隔离。
Android证据为`H:/PAL4/artifacts/android-whpx-20261104/android-contract-results.json`。

## 网络状态诊断

0.2.29增加有界player_navigation和controller状态到Switch网络STATUS，包含四玩家的位置、
float32原始位值、朝向、活动标记与控制器状态；完整诊断另含相机报告。
用于按实际位置驱动普通输入、检查事件触发，不修改玩家位置或剧情变量。
版本的编译／安装／真机状态以外部证据为准，编译成功不表示上述入洞阻塞已解除。

## 证据与后续边界

当前代码仍保留非空怪物场景检查，不能以删除检查代替生产绑定。
用户已选择同种子严格复现原版。共享CRT随机源已用标准引擎配置原版参数，并接入粒子和暂存怪物世界；七种子各10000次原EXE机器码对照通过。战斗自定义MT保持独立。完整消费时序和怪物生产服务仍需继续接通，见[游戏随机源契约](GAME_RANDOM.md)。
原版来源与L01交付见`docs/research/investigations/monster_secondary_obstacle_vector_mainline_20261030.md`。
本次受控测试及设备证据集中于`H:/PAL4/artifacts/switch-mainline-20261104/`。

2026-11-12 后续实测补记：ordinary-sdl-empty-world-context-post-route-20261112已通过空Q01 gate并进入M01；第一场在phase6/result1但未出现Ending时首错Combat Wounded continuation is not bound，随后fault cleanup仍有Combat owner，driver已退出134。不能将此轮记为胜利或回场通过；此前第三轮两次真实结算/回场证据仍保留。当前修复受伤后继任务接线与故障资源退役，未构建Switch NRO。

2026-11-12 Wounded后继已接入真实任务domain并由queue接管，原资源reaction owner合同与HOST rebuild通过。较早`ordinary-sdl-wounded-post-route-20261112`记录的session96391/PID6753/frame107是一次M01观察，当前liveness未确认，不作为当前运行状态；当前明确追踪的新游戏路线为session59202。整条路线未验收。fault cleanup补充真实game-object反初始化及effect清理，仍待独立故障注入验证。
