# 空闲角色控制器

## 当前：Switch 0.2.28 模式2解锁修复（2026-11-04）

青鸾峰第26句后曾在 `func2006` 指令77、服务75报
`active controller effect/pet reset is not bound`。IDA核对表明此现场进入
423AC0的模式2分支：4240C0恢复移动模式并更新flash，随后426330再次更新flash。
本次未进入宠物分支。共享模式条件算法提取为 `actor_control_mode_conditional.h`，
PC包装和便携重置调用同一份代码。奔跑功能保留。

新增场景所有者 `ControllerFlash`，复用426330共享算法与EffectPlayback完成
释放、创建、启动、挂到玩家根变换、逐帧跟随、停止和切场清理。
原包缺失FLASH文档时的原版行为见[EFFECT_PLAYBACK.md](EFFECT_PLAYBACK.md)。
无敌特效、受限模式的移动UI和宠物等尚未接线分支没有被伪造为成功。

真机0.2.28从新游戏经教程，左摇杆触发func2006；第26句后正常返回到指令79。
服务75完成，调用数186、错误为空。继续正常摇杆输入，有效移动次数17→37，
再次触发边界提示后，第27句完成也正常解锁，调用数195、错误快照inactive。
最初要求“连续行走60帧”的采样等待因下一段边界对白弹出而超时，原始记录保留；
随后结合移动计数与第二次脚本返回完成复核，没有把该次超时当作新的卡死。

证据：`H:/PAL4/artifacts/switch-60fps-20261104/controller-reset-0.2.28/`。
包含精确NRO/ELF、部署哈希、IDA伪代码、按键观察、两次解锁状态与最终检查结果。
入口顺序的最终版本和再次实机复测保存在其 `final/` 子目录，避免覆盖先前构建证据。
最终NRO SHA-256：`31e0c5b0c7af314d4c65ee5ef7de9a669c3b79370c4a92ca9e7b5842879e5c0b`；
精确ELF：`dce99630d404b386d8cc4797141ea4e67453e3ca6cccf06f8408f47ab7b57773`。
final/check-result.json再次确认两次解锁调用数186/195、有效移动17→37、错误inactive，
final/input-receipts.json记录实际发送的正常按键/摇杆命令，结束时释放全部远程输入。
修复前后截图：[并排](H:/PAL4/artifacts/switch-60fps-20261104/controller-reset-0.2.28/before-after.png)、
[绝对RGB相减](H:/PAL4/artifacts/switch-60fps-20261104/controller-reset-0.2.28/difference.png)。
两图用于检查运行边界文字已消失；动画帧和人物姿态不同，不能据差异图判定PC视觉一致性。
宿主控制器、特效生命周期及用户原始CPK检查通过。本轮未做PC同输入画面对照；
用户要求暂时搁置安卓，安卓构建和模拟器验收未完成。完整存读档和青鸾峰流程仍未完成。

以下保留早期模块接线记录；验证范围以上述日期和各段明确列出的平台为准。

`ActorController` 完成NewGame需要的空闲初始化：释放旧资源 → 重置输入/运动/查询状态 → 装载原JDumy → 注册FL/FR地面分类入口。共享C++不保存原虚表、函数地址或32位指针。

## 资源与状态

```powershell
pwsh -File game/ports/android/android-dev.ps1 prepare-controller
```

输入为原 `palobject/JDumy/JDumy.dff` 和同目录贴图，输出 `assets/controllers/JDumy.p4a` 与来源清单。原资源包含3个骨架节点、48个展开顶点、16个三角形；初始化时实际读取并采样绑定姿态，独立持有CPU资源，不加入可见世界。

直接核对IDA：`423660`构造、`4238B0`初始化、`423980`关闭、`4225E0`装载JDumy、`425300`地面分类。初始运动未激活、无待处理目标、到达标记为真；输入模式/事件模式为1。NewGame先执行关闭，因此初始化完成时控制器仍未启用、没有选中的玩家；这些状态应由场景脚本后续设置。

输入速度保留原浮点位模式 `4329e666/42fdcccd`。转向、竖直和水平比例分别为 `270/width`、`40/height`、`120/width`；安卓使用本次NewGame启动时的绘制尺寸。非法尺寸、缺失或损坏的JDumy均失败，不保留半初始化资源。取消NewGame时释放控制器和四槽玩家。

## FL/FR回调

`425300`虽然旧名含FloorSound，实际按WF地面名称选择脚底特效类别。PC与跨平台共用 `floor_effect_kind.h`，保留大小写、首个NUL截断和分类优先级。两个实际分类函数分别注册为FL/FR入口，关闭时注销。

这里只完成分类与注册。AMF脚步事件、原地面材质名称、`foot_0/1/2`特效生成、声效播放及其运行时门控尚未接入；报告明确保留 `floor_effect_rendering_bound=false`。不能把分类成功视为特效或声音已播放。

## 验证与下一步

`controller-probe.json` 记录实际JDumy规模、输入参数位模式、空闲状态和回调注册。主机测试覆盖两套尺寸、分类优先级、全部地面代码、大小写/NUL、装载失败、重复初始化与重复关闭；原PC分类回归覆盖实际特效调用。

完整 `verify-media.ps1` 在两段视频自然结束后核对四玩家、控制器及原CSB调用顺序。65将玩家0绑定到N01，选择C01并设置室内输入模式；74的检查见下节，当前执行边界见[原CSB执行](CSB_RUNTIME.md)。

脚本258/267已接原导航、逐帧运动及地面/小地图回调，见[玩家行走](PLAYER_WALK.md)。后续继续迁移输入控制与事件/相机连接；当前组合预览仍使用原有调试移动路径，真实场景尚未开放触控移动。见[场景装载](ARENA_LOADING.md)。

## 玩家锁定74

复用 `ScriptPlayerLockHandler`（IDA `0x5D3B10`）：选择当前玩家C01 → 重置控制器 → 发送场景HUD隐藏事件。重置算法从 `PalActorControlLoop::ResetAndSync` 提取到 `pal_actor_control_reset.h`，PC包装函数与安卓共用同一份算法，原Win32测试通过。

安卓适配清控制向量和平台输入、重置输入/数据库/运动组件、恢复动画速度、选默认光标，并隐藏交互提示和进度条状态。模式与向量在首个外部回调前更新，保留原顺序。运动目标/速度和输入模式等不在原重置范围内的字段保持原值。

N01原MST已解析并确认无怪物；停止追击遍历这个空集合。非空怪物装载与追击控制尚未接通，不能据此宣称有怪物的锁定流程已验证。运行时尚未装载宠物；模式2的flash生命周期已在0.2.28接入，其他特效/宠物分支仍需对应所有者和回调。

`scene_ui` 复用原 `UiFrameManagerSingleton::ProcessStateEvent`（`0x4BFED0`），只在Scene状态1派发HUD事件。当前接入CPU可见状态，原HUD资产绘制尚未完成；光标只记录名称，尚未绘制原光标。隐藏操作不生成替代HUD。玩家解锁75已复用原处理器接入：先ResetAndSync(true)，再显示场景HUD，最后对选中角色刷新小地图；无选中角色时不更新地图。HUD目前仍只有CPU状态，原HUD资产绘制未完成，真实剧情的75与自由输入尚未验收。

`player-lock-probe.json` 记录控制器、界面状态和空怪物条件；`status.json` 每秒记录重置计数和界面状态。主机测试覆盖脏输入/运动状态清理、原字段保留、回调顺序、重复锁定和非Scene状态门控；安卓验证要求原CSB经过74后停到下一条250，并在EGL恢复后保持相同状态。

## 解锁接线验证

原`0x5D3B70`已重新核对IDA：控制重置→场景UI事件→读取当前控制对象→小地图位置/朝向刷新，属于游戏回调。便携层复用`ScriptPlayerLockHandler::Unlock`、`ActorController`、`SceneUi`及已有地图更新服务，不另写一套控制器。主机玩家测试覆盖此调用顺序、重新锁定及无选中对象分支。报告`player-unlock-build.log`；接线不等于移动输入或整章已经通过。

Android arm64-v8a/x86_64构建通过并安装模拟器，普通启动为game_calls=0、GL0；没有启动新游戏或发送剧情输入。精确APK与日志：`H:/PAL4/objs/pal4-android/emulator/baselines/tutorial-unlock-7e5a2b00`。此变更晚于准备好的Switch 0.2.9安装包，不能据此认为该包已含75接线。

## 自由控制移动模式

原428190已重新核对：基础速度位模式0x4329e666（约169.9），模式0/1/2倍率0.4/1/1.5；非标准模式保留已有倍率。PC组件和便携ActorController现复用`actor_control_movement_mode.h`，没有把战斗速属性或预览120当作自由控制速度。便携控制器必须初始化后才能切换模式。

主机控制器测试验证速度位模式4287EB85/4329E666/437ED999、未知模式的倍率保留与返回值；独立编译原PC组件同样通过，并检查无关字段不变。尚未连接实际按键的模式切换或真实剧情逐帧移动。

## 原自由输入适配

2026-10-29 新增共享 `UpdateEventInput`，复用原 `HandleInputEvents` 将平台四方向状态分派为前进、后退、右转、左转命令；保留原前进优先于后退、右转优先于左转及前后与转向同时分派的顺序。主机测试覆盖锁定、组合、释放、模式和未绑定鼠标的拒绝，Android x86_64 无资产 APK 构建通过。后续已连接离散移动，模拟器 Q01 摇杆触发入口事件；Switch 和移动数值对照仍待验证。详见 [玩家移动](PLAYER_FREE_MOVEMENT.md)。

`ActorController::UpdateFreeInput`复用原428630和GameVectorMath，将平台方向键、相机right/forward及可选世界点击点映射到原接口。未初始化时报错，锁定或未选中角色时不分发；事件输入模式显式拒绝，避免错误落入自由模式。方向状态保留原组件的跨帧行为，释放全部输入后由原处理器清零。位移仍通过必需的回调交给独立移动服务，本层不写角色位置或绕过碰撞。

主机适配测试及既有原自由输入测试通过；Android原生CLI在模拟器执行通过。检查包括前后键优先级、斜向、相机旋转、鼠标距离门限、锁定和释放输入。原表近似归一化的轴向分量可能为0.99999988，不能用现代单位向量的精确等值替换它。

ARM64/x86_64 APK构建通过，精确产物、6项定向CTest和日志归档在`H:/PAL4/objs/pal4-android/emulator/baselines/controller-free-input-8301cee2`。该基线早于+0x24点击门限修正，不能作为当前门限正确性的证据。ChapterHost的碰撞、位置提交和实际输入路由尚未连接。

## +0x24门限修正

原423660构造写+0x08为150、+0x24为18；428630读取后者作为鼠标距离门限。便携层此前误用了前者，现已修正，并将含糊的height字段更名collision_radius。新增17/19单位测试验证实际字段绑定；主机和安卓原生CLI均通过。当前精确基线为`scene-collision-8224c2f6`，应用未重新部署，游戏调用数仍0。碰撞与尚缺连接见[场景碰撞](SCENE_COLLISION.md)。
