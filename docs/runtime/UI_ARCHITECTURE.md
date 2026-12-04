# UI 与游戏逻辑的边界

## Vulkan 播放器的跨平台边界

Windows、Switch 和 Android 的 VK 播放器通过 `game/app/sdl/vulkan_player.cmake`
登记同一套游戏循环、标题菜单和 RmlUI 依赖。共用页面的实现与输入分发一起接入。
平台构建提供窗口库、音视频库、图形设备和打包规则。

| 层 | 职责 |
| --- | --- |
| 游戏规则与服务 | 剧情、战斗、队伍、存档格式、页面开放条件。 |
| 菜单与 RmlUI | 接收确认、返回、方向、主分页、子分页等语义动作，决定焦点、弹窗优先级和页面生命周期。 |
| 平台适配 | 把实体按键、手柄、触屏及系统返回映射为语义动作，提供显示能力、应用目录、音频设备与应用前后台事件。 |
| Vulkan 后端 | 创建设备和呈现目标、同步帧、管理缓冲与纹理预算，处理设备内存不足。 |

`PlayerHost` 提供数据、存档、日志、着色器路径与会话生命周期。Switch 的 libnx
挂载和 P4Dev 交接留在 Switch 宿主。Android 从 SDL Activity 建立 Vulkan Surface，
从应用目录读取着色器，并使用 Bink 解码适配器提供电影帧。共享页面按各端提供的
显示能力呈现控件。跨平台存档验证使用同一槽位的 DAT 和 PNG。

Android 切到后台时退役 Surface 和交换链，保留 Vulkan 设备以及游戏和 RmlUI 状态。
SDL 收到前台事件后绑定新 Surface。帧接口在 Surface 缺失时暂停呈现。

共用修复通过编译目标和同入口、同存档的回归验收。控制器输入、设备旋转、
资源预算与呈现故障另在各自实机验证。合并的源文件或 PC 回放本身不构成 Switch
或 Android 的实机通过记录。

最终任务页生产JNI回归 android-mission-jni-20261110-c：真实Task/教学6/空章节阈值/取消切页/帮助/分层返回/重开及缺资源恢复通过；34份完整状态、24帧和6+2次宿主清理归档。首次标签层级与教学模态输入修正已复验；详见[生产证据与限制](../history/android/RMLUI_MISSION.md)。

2026-11-10 任务/剧情记录页增量：普通MissionPage已接入Android System Task，复用原任务选择、列表、详情和导航算法。组件读取原195条Mission/128条StoryDesc，585个阈值边界、原指针取消/切页、精确15像素滚动、分层返回和重建通过；任务组件不链接CEGUI。公开接口与双ABI构建通过，后期剧情值是明确夹具，完整视觉/其它平台仍开放。见[任务页边界与验收](../history/android/RMLUI_MISSION.md)。下列System尚未接入任务页的描述保留历史范围。

最终生产JNI回归 android-role-swap-jni-20261110-b：正常/缺资源恢复均exit0，22状态摘要、23完整状态、21帧和6+2次宿主清理通过；不包含自然生产双角色换位，详见[分层验收](../history/android/RMLUI_SYSTEM.md)。

## Android 角色交换与提示框边界（2026-11-10）

ChapterRoleUi通过原Constructor/ButtonUp/PlayerSwap和真实Scene TYPE处理交换，PlayerRoster是唯一队列owner。禁止交换通过普通warning回调交给ChapterCommonDialog；后者复用原MessageBoxDialog/UiNavigationList，借用PromptView与声音服务，只支持确认框flags4/callback0。普通公开头不引用引擎类型，控制器保持当前分派内的原动作顺序，RmlUi不解释场景许可或队伍规则。新旧14阶段四卡、文本及五矩形合同通过；此双角色夹具不替代生产自然入队验证。见[详细边界](../history/android/RMLUI_SYSTEM.md)。

目标是完成 CEGUI → RmlUi 的全部玩家 UI 迁移，同时保留再次更换 UI 后端的可能。此文描述现有边界和后续约束；不代表所有页面、平台或旧控制器已完成解耦。逐项运行证据见 [迁移记录](../history/UI_MIGRATION.md)。

## 依赖方向

```text
原游戏规则与服务（库存／属性／技能／剧情／存档）
            ↑ 调用业务服务，发布界面状态
页面控制器／呈现适配器（导航、选择、确认与动作时序）
            ↓ 依赖普通值与视图接口
portable/*_view.h（状态、资源描述、动作、生命周期）
            ↑ 实现接口
RmlUi 视图／Session／布局与字体实现
            ↓ 借用平台输入、资源读取与渲染设备
平台宿主（Win32/D3D9、SDL/GLES 等）
```

业务服务负责许可、计算、扣减和最终提交；UI 不复制公式。控制器处理用户意图并调用业务服务，再把真实状态交给视图。视图负责布局、字体、绘制、命中、焦点和文档资源；不能因为某行显示禁用就代替业务服务的晚期许可检查。

现有 `menu_view.h`、`dialogue_view.h`、`inventory_view.h`、`control_page_view.h` 等接口不引用 RmlUi/CEGUI 类型。`INativeUiPresentation` 是原生平台会话的组合入口；其窗口消息入口属于平台接线，不属于库存、制作或剧情服务。

## 新增与修改代码的约束

- 游戏规则和公共视图接口不得依赖 `Rml::Context/Element`、CEGUI 窗口、DOM/CSS、GPU 对象或原生窗口句柄。相关对象留在后端和平台适配器中。
- 跨边界传递类型化状态、稳定的记录/实例 ID、资源描述和具名动作。原控件名可用于兼容呈现适配器，不让业务公式解释控件名、坐标或旧事件地址。
- 数据只有真实 owner：库存、属性、剧情和存档由游戏服务持有；页面控制器持有选择/导航；视图持有展示和输入手势。不能用第二份库存或隐藏业务镜像“同步”出正确结果。
- 保留原动作时序。现代指针回调在当前输入分派内同步到原语义，不能任意延迟到下一帧。取消、重建、失效回调、分层返回与重开必须保持原规则，并在关闭时释放输入捕获与视图资源。
- 业务状态变更后的完整展示值由呈现适配器在操作边界发布。不能依赖诊断快照读取顺便发布，否则正常渲染可能读取旧值。Smith 潜力耗尽后的可用性回归就是此边界的例子。
- 新后端的文件/字体/纹理工作通过资源服务完成，不把原游戏资源复制进开源仓库。原 XML/imageset/font/sequence 是布局来源；截图是验证证据。

原NO006机关现有一条实际事件证据：原GOB交互/func7004进入state8，普通页面和私有绘制端口只处理展示与输入，原规则判断19步成功，原四秒关闭后原事件继续修改maze_var6、撤墙、驱动机器并恢复人物/HUD。测试的SDK上下文身份、48项全局只读观测和有界定位留在测试/原生宿主，没有进入portable视图。该证据限Windows800×600、原槽10及明示定位，不等同自然步行/全部机关；详见[原机关链](../../game/ports/windows_rw/ui/puzzle_story_view_native.md)。

图片欣赏的原目录/全图共享算法现由NativePicturePresentation适配到两个普通视图，不创建旧窗口。逻辑控件ID、原活动与状态偏移只在原生适配层；GameDB记录、选择/导航和显示规则没有进入RmlUi。`SetImageFormatting`只发布源对齐枚举，后端处理自然尺寸与DOM几何。实际10图、原键盘导航、取消/返回/重开以及独立几何检查已有证据；其它平台和全局旧引擎退休另验。见[图片页](../../game/ports/windows_rw/ui/picture_presentation_native.md)。

## 普通会话生命周期与可选旧版适配

玩家入口的后端选择属于应用组合层。支持 RmlUi 的 Win32 --play 默认使用现代呈现，资源从游戏配置目录下的 ui/rmlui 定位；PAL4_RMLUI_DATA 只覆盖开发资源根，PAL4_UI_BACKEND=cegui 是显式旧版诊断。普通控件与业务服务不读取这些变量。缺少部署文件或配置冲突在构造 UI 引擎前报错，不因资源缺失切换旧引擎。非玩家原生诊断及显式禁用 RmlUi 的构建保留旧宿主；其它平台默认入口另验。见[选择、部署与验证边界](../../game/ports/windows_rw/ui/player_ui_bootstrap_native.md)。

StartPresentation 启动普通平台会话，不构造或加载 CEGUI 的 System、renderer、provider 和模块。Started 表示实际会话生命周期，system_ready_/renderer_ready_ 只表示真实 DLL 构造；不能把它们强行置真。坐标使用原值变换，普通队列开关与旧 renderer 状态分离。读档、确认和存档控制器只要求其实际视图与游戏服务；旧模块和旧列表渲染适配器仅服务于显式旧分支。更换 INativeUiPresentation 实现不再要求启动另一套旧 UI 引擎。

会话退休阶段的 27 组同版现代流程已在安装目录没有两个旧 UI DLL 的条件下运行，包含实际读写、施法、物品/锻造消耗和战斗。原生 Win32 堆后端单独按上游能力配置为不支持负向 MORECORE 收缩，保留 malloc/free 语义和 mmap 释放；此平台选择不由 UI 控制器承担。当时依靠 PAL4_RMLUI_DATA 的入口已由上节的默认玩家启动替代，原包按需部署的完整方案、剩余调用方/平台和完整退出仍未完成。见[会话阶段与验证边界](../../game/ports/windows_rw/ui/system_retirement_native.md)。

## 玩家正常退出的所有权顺序

玩家退出已去掉成功路径的 _Exit：先在 HUD/场景仍存活时取消脚本等待、关闭模态消费者并释放场景，再由共用应用 owner 清理退场页面、队列、计时器、玩家/Actor/库存等服务。普通会话关闭自己的视图/宿主后才关闭源读取器；RmlUi Shutdown 后释放字体缓冲，D3D9 容器在兜底析构之前要求实际为空。后端不承担游戏服务或 SDK 的关闭。原 ApplicationEntry 随后销毁窗口、关闭 SDK/输入、释放全局内存，正常返回执行析构。

28 组普通流程、两次冷读档及真实菜单 Exit 的 31 份普通证据已通过；另有旧版和两个真实原版 oracle，共 34 份同版正常退出回执。进程返回后检查的 normal_shutdown_verified 与退出前行为记录分开，保留全范围 false 标记，不能推论其它平台/持键/拖动/设备失效或初始化错误的完整清理。原诊断长流程断言保留，本轮未广泛重跑。该正常退出阶段之后，玩家 pal4.set 已改为配置所在安装目录持有，退出保留；诊断副本由独立存储策略拥有和清理，原读写器不变。设置与部分解锁的实际保存/冷启动证据见[玩家设置持久化](../../game/ports/windows_rw/ui/player_settings_storage_native.md)，其余分支仍另验。见[顺序、首次失败与实际计数](../../game/ports/windows_rw/ui/player_shutdown_native.md)。

## 帧循环与呈现后端

共享帧管理器通过 AdvancePresentation、RenderPresentation 和 PresentationReceiver 接入呈现，不要求现代后端把对象写入旧 System 槽位。NativeUiFrameUpdate::BindPresentation 在现代呈现下保持 manager+0x198 为零；显式旧版才发布真实 System 地址。默认适配仍保留旧版的读取、回调及异常顺序，原有回归断言继续有效。

输入接收者是原生适配层验证的活动呈现 owner 身份，不传入 DLL API 或 portable 业务接口。右键先处理原输入，再重新查询接收者；合成 Escape 的按下与松开也分别查询，保留原同步返回和最终结果读取。时间更新仍在对象/页面/效果/动画之前，渲染仍在动画及页面自有绘制之前。游戏规则不承担后端选择。

帧边界阶段先拆除了旧地址作为帧传输条件的依赖；随后普通会话生命周期、坐标、队列与诊断也已独立，现代路径不再创建真实旧对象。显式旧版/对照仍保持真实对象及原顺序，不能用假 System 或伪造就绪标志替代。实现与分层验证见[帧呈现边界](../../game/ports/windows_rw/ui/frame_presentation_boundary_native.md)。

## GLES设备失效的后端边界

GlesHost::AbandonGraphics是平台组合层的终态设备通知，不传入业务或portable视图。
旧上下文已经消失时，先标记旧host，再按各owner约定放弃图形并销毁页面/host，避免
GLuint复用误删新上下文资源；正常退出保持真实GPU释放。游戏状态由原owner持有，
新视图从控制器重新接收状态，不由renderer恢复剧情或重建库存。

桌面与Android独立EGL合同各三轮通过，两个负对照复现新缓冲被旧UI删除；Android
游戏Session标题页随后已接线，生产JNI真实上下文重建与无EGL销毁已验证；
该阶段不证明真实Activity暂停/恢复或全页面状态恢复，见
[Android接入与边界](../history/android/RMLUI_MIGRATION.md)。
详见[GLES生命周期与证据](../history/android/GLES_LIFECYCLE.md)。

Android标题页面也由Session组合层注入普通菜单/Loading/Introduction视图，原游戏服务
继续持有NewGame/CSB/Loading与数据库。JNI输入先存普通记录，在当前Draw动作消费
之前分派；页面代际清空跨重建的失效手势，不把EGL/DOM放进业务接口。GlesHost先于
视图构造、晚于视图销毁，失效通知只在平台owner执行。后续Android实际对白与教学也已注入普通DialogueView和
TextWindowView，DialogServices和ChapterTextWindow服务保持唯一状态owner；文字输入
只保存普通记录和源代际，当前Draw分派且与旧HUD捕获独立。现代提示的Java输入层
使用普通modal值区分触摸穿透。对白/教学可见时的真实设备重建及原教学等待恢复已有
JNI证据，HUD/帮助/System等仍保留旧后端；详见
[Android对白与教学](../history/android/RMLUI_DIALOGUE.md)。

Android HUD随后也改为普通ControlPageView构造，原MinimapSceneUi显隐/图标/属性和
行动算法保持单一实现；私有HudPage仅转换后端操作。JNI读取正常更新期缓存的普通
矩形来决定触摸归属，再在Draw中分派视图输入，公共头不含任何UI引擎对象。该矩形
归属不等于透明像素穿透已验收。旧帮助/System在实际打开时创建真实旧owner，现代
HUD初始和设备重建后无需旧owner；控件新工厂不代表其它页面已迁移。
实际状态/原合同和模块剩余依赖见[Android HUD](../history/android/RMLUI_HUD.md)。

Android帮助随后注入同一普通ControlPageView，场景state10与旧System state2子页
共用原HelpWindow分类、解锁、已读提交与返回算法。ChapterHelpFlow持有场景暂停/
恢复，System持有自己的父级状态；视图不决定退出到哪个游戏状态。现代帮助不创建
旧窗口/列表项，旧构造仅服务尚未替换的消费者。公共头独立编译通过，但过渡模块
私有旧适配和System尚未退休；活动帮助的设备重建/滚动恢复另验。新旧85条合同与
生产共享入口证据见[Android帮助页](../history/android/RMLUI_HELP.md)。

System装饰现新增接受三个ControlPageView的构造，FrameToolbar/GameInfoWindow继续
负责原事件和格式化，真实Inventory/GameClock由ChapterHost持有。私有适配器读取
原控件类型，StaticImage的存储文字不额外叠画到源标签图片；普通值与源几何不包含
游戏状态权限。新旧组件及旧System回归通过，但生产System组合仍未注入新视图，
角色/工具栏/父级布局及活动设备重建另验。见[System阶段](../history/android/RMLUI_SYSTEM.md)。

System角色也已新增普通ControlPageView构造，原角色初始化/属性发布、等级阈值、
队列排序与选择事件继续共享。相对条宽和源位图字体名称仅在私有呈现适配器转换，
不修改游戏算法；角色/装饰共用源文字语义模块，图片控件存储文本不叠加绘制。
九阶段四卡快照与旧版一致，但生产工具栏/SystemFlow尚未注入新构造，原交换服务
未接线，不能将普通视图构造或组件回归记作完整游戏接入。见[System记录](../history/android/RMLUI_SYSTEM.md)。

Android生产System随后已向SystemFlow注入ChapterSystemViews：普通工具栏、角色与
三个装饰页共用平台host，实际入口不创建旧gameplay owner。SystemMenuState仍拥有
状态2、BJ背景、场景快照与返回；原Toolbar规则仍拥有权限、选择和页面事件。平台
只排入普通输入及代际，在当前Draw的动作消费前分派；原同步按钮回调保持在该分派
内。状态流先更新页面，宿主最后只渲染一次共享context，模态页不重复叠画底页。
旧构造仍服务于明确旧消费者，未伪造旧对象或就绪。第一轮生产JNI通过，其他子页/
交换/活动设备重建及完整平台验收另验；上方组件段落的“尚未注入”是历史范围。
见[System生产接入](../history/android/RMLUI_SYSTEM.md)。

## 普通层级根与旧 Desktop

现代应用显式选择不创建 CEGUI Desktop，真实 GUI sheet 为空。UiRootIdentity 在普通呈现附加后返回会话 owner 身份，在附加前和 Stop 后为零；它只存在于原生层级适配器的比较/所有权边界，不是窗口内存，不传给 DLL Window 操作，也不进入 portable 视图或业务规则。HasDesktop 仍只表示真实旧窗口，原版及明确的对照 host 保留原窗口身份。普通 Prompt/Save 工厂缺失直接失败，旧实现仍要求真实 Desktop。

工具栏/System/HUD/提示/角色/道具/弹窗/独立存档等现代调用方使用普通根就绪与父级检查。24 组同版实际流程、七组组件和69项选定CTest通过；包含保存冷读档和战斗，原版NewGame另验。首次攻击的有限防御输入未产生角色数值变化这一覆盖门槛失败尚未定因，仅诊断回放通过；保留首次证据。该 Desktop 阶段保留的 System、renderer/provider allocation 和模块，随后已由普通会话退休；显式旧版/对照仍使用真实对象，不能以根身份代替虚构的旧 System/Window。详见[层级根、失败及证据](../../game/ports/windows_rw/ui/desktop_retirement_native.md)。

## 普通反馈与旧默认声音 owner

现代启动在创建声音 owner 之前选择呈现，不再创建旧 SoundPlayer image/CEGUI String 事件表或安装 WindowManager default sink，manager 的旧声音槽为零。视图通过普通 SoundEvent 发布请求，宿主调用原游戏音频服务；声音文件、共享句柄门控、设置及 Miles 由服务负责。旧版和原版对照保留真实默认 owner 及原安装/恢复顺序。七组组件、69 项选定 CTest、20 组同版现代实际流程和额外旧版 NewGame 已通过；现代回执分别核对 owner、槽和真实 WindowManager getter 均为空。可听输出及全部专用控件反馈覆盖仍未证明。见[声音边界及 oracle 范围](../../game/ports/windows_rw/ui/sound_sink_retirement_native.md)。

## 源资源与缩略图缓存边界

动态字体也已通过普通资源边界加载：DialogAssets::DynamicFont 只解析原 .font 并返回名字与包成员，RmlUi family 映射和借用字节生命周期由后端负责。提供 UiReader 的 D3D9/GLES 宿主严格读取源字体，不依赖生成 fonts.txt 或导出 TTF/TTC，也不在源字体失败时回退旧引擎。字体阶段的两个 Windows 组件和五份实际游戏回执在移除全部导出动态字体后通过；GLES 运行另验。Windows 默认启动与本地安装已由上节接通，生成资源的完整跨平台按需部署仍需处理，见[字体边界与验证](../../game/ports/windows_rw/ui/source_dynamic_fonts_native.md)。

`portable::UiResources` 只依赖现有包读取实现和标准文件流，可在任何 UI DLL/平台窗口之前构造。现代视图继续借用 UiReader 普通字节回调；生产组合仍暂由 NativeCeguiUiSession 拥有读取器，但不再绑定旧 provider/纹理适配器。停止时先销毁视图，再释放读取器，停止后不允许读取缩略图或源资源。

保存服务复用原截图取样、SDK PNG 和文件访问作用域，将输出后的资源失效交给显式回调。旧版适配器删除真实 CRC 缓存项；现代组合通知已有 Load/Save/System 列表的 InvalidateThumbnail，不创建旧缓存、不打开页面。保存资格、文件写入、确认及提交顺序仍在原服务。三个组件和七组同版实际流程（含保存冷读档与战斗魔法）已验证此边界；69 项选定 CTest 与额外原生缩略图检查通过。System/renderer/provider allocation 及其它平台仍需迁移；现代 Desktop 已由上节退休；现代默认 sink 已由上节退休，原版对照保留。详见[资源边界与首次失败](../../game/ports/windows_rw/ui/source_resources_native.md)。

## 当前仍然存在的耦合

独立存档和 System 主按钮/选项/嵌入存档也已接普通反馈端口，RmlUi 工厂只注入 `SoundEvent` 回调；原存档读取、确认、写入及设置规则仍在游戏服务中。列表的鼠标选择与悬停分开，由视图拥有；替换处理器取消旧手势，输入回调期间保留视图，完成反馈后允许最后 owner 退场。七组组件与 20 组限定实际流程通过；首次选定 CTest 68/69，原装备预览准备失败增强诊断后未复现，原因仍未证明。其它专用控件/可听输出及全局 CEGUI 退休仍开放。见[存档/系统边界与首次失败](../../game/ports/windows_rw/ui/storage_feedback_native.md)。

普通控件反馈现在通过 `ui_sound_event.h` 的无 UI 库类型交给宿主，声音路径、共享句柄门控和 Miles 由原音频服务负责。Main 在命令后、共享源按钮在激活回调后、列表在点击回调后仍有选中项时发布请求；程序写入选择不等于声音事件。原 Magic 设置的空 sink 与拒绝转点击通过视图显式策略传递，后端不解释游戏对象地址。六组组件、68+1 项选定 CTest 与 20 组限定游戏流程通过；这不覆盖专用视图/箭头/滚动条的所有反馈，也不证明可听输出。旧默认 sink 仍为原版 oracle 和尚未迁移消费者保留。见[反馈端口与原始证据](../../game/ports/windows_rw/ui/control_feedback_native.md)。

现代启动已先选择普通呈现并准备原资源读取，不再创建旧 Main/Save、加载旧字体/菜单 imageset 或注册 OIRAMLOOK。原版布局 oracle 必须显式准备自身字体/基础皮肤，不能要求生产 UI 恢复旧 Main。20 组同版限定游戏流程的最终资源记录均为零或 false，组件及 68 项选定 CTest 通过。该历史阶段解除了生产启动的旧资产副作用；后续独立源资源工作已解除 provider/texture adapter 绑定，见上节。System/renderer/provider allocation 仍存在；现代 Desktop 已由后续普通根工作退休；现代默认 sound sink 已由后续普通反馈工作退休，旧版对照保留。原控件 Clicked/Denied/SelectionChanged 的普通反馈端口已接到 Main 与共享源按钮/列表，专用控件仍需逐类迁移；更换后端不能据此视为完全独立。见[启动边界与失败证据](../../game/ports/windows_rw/ui/source_startup_native.md)。以下段落中的阶段计数和待迁移启动描述保留为历史验证范围。

现代会话的GUI帧/时钟现直接调用普通呈现入口，鼠标只路由一次、未消费输入交回场景；不再用旧renderGUI/injectTimePulse或隐藏Desktop注入作为现代布局/输入引擎。切换时退休缓存旧GUI四边形，旧队列为空的普通叠加直接由后端绘制。实际战斗每帧检查GUI恰一次且旧renderer计数不增长；15组限定游戏流程通过。非空旧叠加、启动、资源/字体与元数据仍保留；完整CTest有1项重复出现的旧Equipment oracle故障（67/68，定点重跑通过，根因未明）。独立组件/GPU状态及证据边界见[帧/时钟/鼠标](../../game/ports/windows_rw/ui/frame_transport_native.md)。

现代会话的通用键盘已改为普通同步传输：`ui_keyboard_events.h`共享原WASD/空格/Escape时序规则，游戏回调由原服务执行；附加现代呈现时断开旧Desktop两条键盘连接，现代绑定不创建DLL订阅、不注入键盘/字符。兼容event前缀仅在native适配器内部；模态优先级与关闭释放抑制仍由宿主拥有。原DLL独立监听器对照已通过16组键/32回调、返回值、同步解绑和异常；当前同版11组限定流程（HUD/队伍/场景技能、对白/教程、SDK地图、保存冷读档及战斗命令/胜败）与68项CTest通过；104目标重建及163现有对象新鲜度核对通过。键盘阶段的历史证据不等于全局引擎退休；当前鼠标/渲染边界见上段，文本/IME、初始化及其它残留另验。见[键盘边界](../../game/ports/windows_rw/ui/keyboard_view_native.md)。

结算主布局已由生产组合显式注入普通`ControlPageView`；原报告、奖励、经验、升级、队列与Scene返回继续由原服务负责，呈现适配器发布文字、图片、可见性和尺寸。普通视图新增独立的同步按下输入，保留原结算`MouseButtonDown`时机，不给既有释放激活消费者添加事件。原槽1自然胜利、实际奖励、升级及持久槽写回通过。`NativeCombatHints`现可显式注入普通值视图，六个独立提示不创建DLL布局/订阅，复用原文本、计时与层级清理；实际炎咒和升级提示已有有限游戏证据，见[提示边界](../../game/ports/windows_rw/ui/combat_hint_views_native.md)。`NativeUiTextImageOverlay`现可显式注入普通`DrawOverlayView`，现代提交通过RmlUi纹理/几何接口，在原演员/UI/Console批次位置绘制及清空，不重绘整棵页面；动画、投影与业务仍由原服务负责。24对局部GPU对照及实际胜利/施法已有证据，见[共享叠加](../../game/ports/windows_rw/ui/draw_overlay_view_native.md)。共享叠加显式现代路径现以空DLL模块构造，字体/图像改为owner本地ID，行距/尺寸/宽度从源转换资源经普通端口取得；原ABI命名与未迁移消费者仍保留。该局部资源边界已通过同程序组件/真实胜利和施法回归，仍不能只替换后端便覆盖全游戏。证据及边界见[结算主布局](../../game/ports/windows_rw/renderware/combat_ending_view_native.md)。

道具和特技也已有有限真实执行证据：现代Property选择实际蜂王蜜后，原任务/技能服务唯一执行库存1→0和HP335→465；现代Stunt选择已学搜囊探宝后，原域执行一次、按源费用扣5SP，自然失败通知与不变库存/金钱一致。取消与重开保持原状态，Flee后释放文档。测试共享普通输入辅助模块，只读原owner和原拾取消费者，不增加规则或事件订阅。这证明所列命令的服务边界；该阶段没有覆盖成功偷取；后续 Main 源对象退休回归已覆盖原特技 5507 自然成功取得一件 3006，其它分支仍需各自证据。

现代Magic选择的真实服务链已有原槽5证据：视图只产生记录ID和普通输入，原控制器/目标服务创建原施法域，记录5006按源DB扣15MP并实际命中，取消与重开保留业务状态，Flee返回后释放文档。规则、扣费与效果没有迁入RmlUi；测试适配器只读真实owner。此证据支持这一页的边界，不代表所有页面或另一套UI已经可用。对应回执与未验范围见[选择器](../../game/ports/windows_rw/ui/combat_selector_views_native.md)。

战斗Magic/Property/Stunt选择器现由Action组合显式注入普通ControlPageView；NativeCombatListSelector把原算法的列、行、记录ID、文字、禁用与图标发布到共享NativeControlListBinding。现代页不创建DLL列表项或输入连接，原学习/库存/资源条件及选择回调继续由游戏服务执行。布局、控件ID和资源句柄仍在兼容适配层，未注入视图的调用方继续旧路径；这不是CEGUI退休。组件、真实游戏导航和所列魔法/道具/特技的费用/效果证据，以及其它未验边界见 [选择器](../../game/ports/windows_rw/ui/combat_selector_views_native.md)。

战斗Role显示适配器复用原属性/状态/计时服务，将数值、图片、颜色、可见性与位图字体资源发布到通用视图；位图排版复用portable模型，不在后端重算血量比例或换人资格。源图片的非拉伸对齐按XML与imageset尺寸执行。几何在初始化阶段缓存，隐藏回调只更新值，避免查询视图导致文档重开。换人点击现由独立NativeCombatRoleInput在native适配层解释兼容控件身份，再调用只接收actor的同步命令；真实stage迭代器定位来源并借用WithSubstitutionInputCursor，原re_substitute消费者唯一执行资格检查、模型和队伍修改。输入owner以弱回调绑定，退场先解绑，再关闭Role frame和退役角色。血条现同步切换独立NativeCombatEventOutput服务，原过滤/容量/字节扩展与清空逻辑继续由CombatEventOutputWindow执行，RmlUi只接收标签与最终文本。服务只在可见期拥有两条原报告事件订阅；关闭时释放文档/订阅，战斗owner退场后释放全部消息与记录。自然报告产生方尚未定位，不能把窗口开关或受控报告组件当作完整战报业务完成。兼容身份/元数据及资源句柄仍须逐步消除。

战斗Main的事件/生命周期层已移除无用途的CEGUI会话参数和导出头，通过窗口适配器发布显示/隐藏与父级变化。其公共Frame/Session头分别以无UI库编译检查验证；实际怪物鼠标悬停、动作与返回后的Main文档关闭已有有限游戏链证据。ActionReady的坐标变换、窗口身份及Role兼容元数据等仍在适配器内，不能把这一局部边界当成全战斗已解耦。

Windows 原生重建控制器仍有旧窗口身份、事件编号、固定偏移和活动成员 ABI。`Native*ViewBinding` 正在把这些兼容细节隔离到页面适配器；部分现代路径仍创建隐藏 DLL 控件以保留身份/元数据。未迁移页面和其它平台仍有实际 CEGUI 消费者，应用当前仍依赖 CEGUI 启动与兼容设施。

这些残留不是最终设计。后续应让呈现适配器使用自己拥有的逻辑控件身份和类型化状态/动作，替换仍依赖旧窗口对象的读取与生命周期；对应调用方完成迁移并验收后，再删除旧 DLL 对象及兼容分支。不得仅隐藏旧 UI 就宣称已经完全移除 CEGUI。

`ControlPageView` 目前是固定源控件页的通用端口；部分调试快照仍包含图像资源 URI。它不承载业务规则，但还不是所有页面的最终语义模型。新增复杂页面优先使用已有具名视图端口或明确的页面状态/动作，不继续向通用控件 API 塞入游戏公式。

影片传输现由独立 `NativeMovieStream` 负责CPK/Bink读取、帧上传和末帧保留，既不需要UI也不需要脚本上下文。剧情播放器继续拥有实际SDK等待、状态切换与音量恢复；菜单消费者应单独拥有原音乐淡出/恢复及页面返回策略，不以虚构SDK上下文复用剧情状态12。影片目录/播放已由普通页面及原选择/播放/可见性算法接入，应用通过NativeMenuMovieServices组合真实Bink和音乐服务；保持Logo原视频绘制分支，不制造SDK等待。10段原解锁影片的打开/停止、暂停/重播、影片8自然结束及返回/重开已有Windows800×600证据，完整视觉/音频等价及其它平台另验。见[播放边界](../../game/ports/windows_rw/ui/movie_presentation_native.md)。

Cast页面现由NativeCastPresentation复用原UiObject文字/可见性/导航算法，读取原Introduction17/18；RmlUi只处理原FormatEditbox显示与输入手势。原尾部活动的Esc和上下十像素规则由无UI依赖的UiObjectPanelInput负责，视图负责滚动边界。普通TextWindowSnapshot已拆到独立值头，ControlPageView的快照和滚动接口不依赖脚本/教程服务，关闭观察不会重开文档。Cast及Picture补齐原MouseButtonUp导航跟踪，分别用捕获释放后的同步手势和取消后的原始释放连接，保留Clicked顺序。实际两段文字、分层返回和图片鼠标/键盘衔接通过；详见[Cast边界](../../game/ports/windows_rw/ui/cast_presentation_native.md)。

主菜单问答现由NativeQuizPresentation复用原PalTestWindow题目/判题/显示/导航规则；普通ControlPageView只接收原文本、选择和可用性并回传同步输入。三类全对的完成标志及保存、成功音效、教程11和结果提示通过NativeQuizServices借用真实owner，不进入RmlUi。答案上下/Esc/Enter规则独立于UI，旧ABI身份只存在于适配器私有状态，无旧问答布局/控件。实际30题/40次作答、失败不写设置、三类完成写入、教程、模态提示及返回/重开通过Windows225帧；详见[问答边界](../../game/ports/windows_rw/ui/quiz_presentation_native.md)。

## 更换另一套 UI 时的工作

`SourceFontMetrics` 保存从原字体转换的推进宽度与字形右边界，解析、测量和字符命中不依赖CEGUI、RmlUi或FreeType。历史字体引擎仅用于独立的开发资源转换工具，不进入游戏链接。RmlUi富文本视图读取这些普通值后按字符推进定位，业务控制器继续消费相同的文本尺寸接口。后续UI后端可复用源度量；字符栅格绘制、平台质量及完整字体等价仍需另验。构建与来源见 [字体度量转换工具](../../tools/ui/rmlui/font_metrics/README.md)。

已迁移页面的游戏规则、数据库、库存、技能、制作、剧情和存档服务可以复用。新后端实现视图端口、布局资源转换/读取、字体与富文本、输入与平台渲染，并替换组合入口中的工厂。若同时重新设计页面交互，还需要调整呈现适配器；不应因此重写业务公式。

替换不能只靠编译成功：需继续核对实际资源布局、同步动作、禁用与晚期检查、取消、焦点/活动、读写服务、资源释放及目标平台。当前 RmlUi 的 Windows 局部游戏流程不能追认为新后端已经通过。

## 接口独立编译检查

[UiViewBoundary.cmake](../../game/tests/rmlui/UiViewBoundary.cmake) 提供 `pal4-ui-port-headers`：portable 视图头（含独立绘制批次端口）、独立数量控制器、共用列表值适配器、原生数量访问/计时接口、交易确认边界、呈现组合接口、共享导航接口、帮助页、帮助入口、HUD技能服务接口、源字体度量值与战斗Main/Role/Ending呈现、事件、生命周期及输入接口（共59个，含共享键盘策略、工具栏 operations/visibility/click 规则头、装饰/信息栏服务公共头、锻造布局公共头、主交易布局公共头、商店入口布局/输入公共头、共享叠加、跳跃进度、拼图网格、Jigsaw初始化核心运行时、图片呈现、影片服务、Cast呈现/面板输入、独立文字快照头、问答呈现/按键接口、源控件树资源值、SelectDialog规则端口及地图地点/确认/序列端口）分别在独立翻译单元编译，只提供 `game/` 头文件根目录，不链接 UI 或渲染库。多个头放在同一文件会掩盖缺失依赖，因此这里逐头编译。

```text
cmake --build BUILD_DIRECTORY --config Release --target pal4-ui-port-headers --parallel 4
```

它是依赖边界的编译检查，不是另一个可用 UI 后端，也不证明所有旧控制器已独立于 CEGUI。页面真实行为和各平台运行仍需各自证据。

## Trade 数量控制器

`portable/quantity_spinner.h` 提供普通值状态和同步 `changed/select` 回调。原 `NumericSpinner::UpdateValue` 与新 `QuantitySpinner` 共用 `numeric_spinner_value.h` 的唯一更新实现；旧控件身份、对象偏移、文本控件和 DLL 调用只存在于原适配器中。新控制器不依赖 UI 引擎、窗口、库存或价格，也不持有重复计时器。Trade 页面仍应拥有行身份与原重复计时器，并在操作返回后发布完整展示状态。

保留原行为：方向按钮禁用时可提前返回；不变值使用减号方向检查；32 位差值按原位模式回绕；范围变更不先复位禁用按钮；文字与普通按钮状态先更新，同步数量回调随后执行，最后应用行禁用外观。不能在新 UI 中把这些规则替换成另一套夹取或异步通知逻辑。点击后的选行发生在数量回调之后，即使值更新被方向门控拒绝也会选行；真实鼠标命中是否允许禁用按钮属于视图输入层。

当前新控制器已通过 Windows x86/x64 与 Linux 独立验证；原适配器和实际 DLL Trade/数量回归通过。**生产 TradeWindow 现已通过显式视图工厂消费新控制器并接入 RmlUi 页面**；数量组件已验证 RmlUi 控件、原重复计时和原合计的组合链；物品页现已接入原数据生成并通过新旧对照，装备/配方记录、分类/键盘和悬停详情已接入显式值视图；模型/角色比较已有显式值视图组件验证；交易确认已有实际买卖组件验证；原 UI 相机和正式生产组合已在独立宿主验证；真实 Q02 NPC 出售、Trade4 返回和脚本等待恢复已通过有界角色定位的游戏循环验收；自然步行到达与其它分支仍待验收。各组件证据不等同于整页生产或原版视觉等价验收。


`ControlListCell` 可携带数量状态，`ControlPageView::BindQuantityInput` 返回具名控件、行/列、方向及 press/activate/release/cancel，独立于普通行移动/点击。视图按原 `NumericSpinner::CreateControls` 的 imageset 与尺寸绘制按钮/数值，不计算数量、价格或重复时间。相同单元格身份的值更新保留按住手势；替换行/单元格、隐藏或禁用祖先、关闭与显式取消都会结束捕获（平台失焦由宿主调用取消）。先发布的隐藏状态优先于尚未刷新的 RmlUi 计算样式，确保取消在下次计时更新前发生。

`NativeTradeQuantityAccess` 让原 `NativeTradeWindowRepeat` 通过页面拥有的值 token 访问数量和 hover。旧构造入口封装为 DLL/数量池适配器，未启用现代呈现的调用方继续使用它；现代入口不把值 token 交给 DLL。原0.2秒延迟、0.1秒周期、严格阈值和事件/计时顺序不变。数量值回调同步完成后才发布最终按钮状态；同位置短点击遵循旧 DLL 实测的 press → changed → release。释放立即撤销队列回调，队列节点仍按原规则在后续非零更新中移除。

回调可能关闭或重建页面，列表输入分派和会发回调的列表操作因此在调用期间持有局部共享 owner，结束后再释放。异常的数量激活仍发 release，异常的 press 走 cancel，并清理 RmlUi 鼠标状态；不把一次失效手势留给下一帧。该约定不允许业务 owner 在自己的回调中违规销毁仍在运行的控制器。


## Trade 物品页的值适配器

`NativeControlListBinding` 统一拥有 Smith/Trade 的列、行、文本和数量值。`NativeSmithViewBinding` 仅保留 Smith 源控件命名空间，原图片解析实现迁至 `control_list_binding_native.cpp`，继续单独使用 UTF-8 编译。两页共用值单元格及发布逻辑，不再各自维护一套列表容器。

`NativeTradeWindowLayout` 接受显式的值视图绑定，登记源控件/图片身份，转接普通行/按钮及独立数量输入。现代根页面由 RmlUi 呈现；旧 DLL 根保持隐藏、脱离桌面，只保留目前控制器仍借用的身份/元数据。没有绑定的生产调用方继续原路径。NativeTradeWindow 在 HasUiPresentation 时通过 CreateTrade 工厂自动绑定值视图；无现代呈现时保留旧路径。

`NativeTradeWindowPropertyPages` 的无数量池构造入口要求布局已经绑定值视图。它复用 `TradeWindowCharacterPages`、真实库存读取和 `UpdateTotalPrice`，将原创建/填充操作翻译成值单元格；这个入口不创建 DLL 文本项或数量控件池。`QuantityAccess` 给原重复计时器提供页内值访问。页面构造过程中只更新业务回调与合计，完整行构造后发布；外部数量操作和点击返回时发布最终状态，不依赖诊断快照读取触发更新。

值 token 是页内身份，不是宿主指针；Trade token 之间留出原兼容字段所需的间隔（Smith 包装类保持原紧凑序列），避免把同一 token 的不同字段误识别为相邻项。合计适配器只在原 GridItem → item key 读取边界翻译值身份；原数据库和库存读取始终使用真实 owner，不把任意业务地址当作 token 猜测。原行的灰色外观元数据与数量模型的禁用状态分别保留，不新增购买许可规则。最终确认仍需原交易服务执行晚期检查。

以上为新适配器的实现边界；完整 TradeWindow 的现代生产消费者与组件内实际买卖已接线；真实 Q02 NPC 出售的状态/脚本返回已在实际循环验收；该测试有界定位角色，自然步行、其它分支与其他平台运行仍须逐项验收。具体测试状态见迁移记录。

当前物品页对照为 `trade-property-component-20261107-c/acceptance.json`：39商店×5分类×4组状态及卖出页，合计1334状态、29532单元格，含原数值窗口实际数字文本。共用类调整后的Smith组件43张帧缓冲及真实游戏182帧回归通过。该证据不包括完整Trade生产选择、实际买卖或Linux Trade运行。


## Trade 记录与悬停的明确身份边界

装备列保留源ID 0/1/3，在呈现适配层映射为视图物理列；业务数据不解释列坐标。
装备/配方使用共用值行，分类和键盘复用原导航，详情复用五条原查找和原描述算法。
`HoverItemKey` 明确把列表项身份转为业务记录ID；现代适配器读取页内值，默认旧适配器
保留原字段读取。不能把任意数据库/库存地址猜作值token。模型和角色比较继续通过
原服务接口接线，没有在RmlUi视图中添加属性或价格公式。

显式原行赋值和鼠标移动并非同一事件契约：原DLL重复设置同一有效行也同步通知，
无效行号忽略。Trade布局适配器的 `HoverListRow` 保留该语义；通用视图的鼠标hover
仍只在变化时通知。组件测试逐阶段比较键盘、详情文字及模型/比较请求顺序。
最新证据为 trade-record-component-20261107-i：7973状态、2289显式hover状态；
actual_transactions、production_trade_view 和 actual_model_comparison_rendering 均为false。


## 图片颜色与真实比较服务

`ControlPageView::SetImageColour` 只传递普通RGBA值，由后端应用到图像并在重开时恢复。
Trade比较适配器沿用原角色/库存/快照服务，直接发布32个控件的文字、可见性、原头像
和资格变色，不在视图中存放属性或资格规则。原FormatEditbox的两种systemBold标签
拼写由共用富文本排版处理，DOM检查确保标签不作为普通文字显示。

trade-comparison-component-20261107-o核对760个状态/24320个控件及188次独立换装刷新，
并将实际装备详情、比较和原模型服务组成同帧RmlUi覆盖验证。GPU模型统计以空帧为基准，
排除SDK水印；原模型/纹理/SDK管线继续属于游戏呈现服务，UI后端不另建模型加载器。
该夹具使用诊断相机/灯光，original_camera_equivalence、production_trade_view和
actual_transactions为false，不能推论正式Trade相机、买卖或全平台已完成。


## 确认、数量键与滚动位置

确认控制器通过 QuantityItemKey / HoverItemKey 将UI项身份转为业务记录ID，现代路径
不把值token交给原始内存读取。CaptureListPosition / RestoreListPosition传递行号和
滚动值；默认旧适配保留原读写顺序和不透明滚动条身份，现代适配直接读取/恢复视图，
不生成假滚动条地址。购买后的恢复和出售后的仅重建仍由同一原交易分支决定。

NativeCommonDialogLayout可注入普通PromptView；未注入时继续原自动工厂选择。
确认框仍运行原MessageBoxDialog规则，选项通过原NativeInventoryTrade提交，保留确认
后再次检查资金/库存、回调只执行一次、结果弹窗重入、取消和共享弹窗代际所有权。
实际交易组件已检查钱/背包/装备实例/已学配方变更；正式 Trade 工厂、页内场景生命周期与模态平台输入已接线并通过生产组件；
真实 Q02 NPC 出售、状态返回与脚本恢复已通过有界定位验收；同一原NPC的委托No/Yes子栈也已通过实际现代路径；自然到达和其它任务变体仍待验收。这里的实际交易在测试内存库存中执行，不写来源存档。

原生会话的外层可见性路由也必须把新页面交给现代呈现：Trade后端工厂/输入实现存在不代表NativeCeguiUiSession已转发消息。trade-npc-game-20261107-e从实际游戏窗口发现并验证修复此漏项，独立组件直接调用后端不能替代这一层。原NPC脚本与库存仍由真实owner持有，测试定位只存在opt-in冒烟代码中。


## 原NPC问答与子脚本等待

Quest问答继续复用YesNoDialog的Yes1/No0，不能套用交易MessageBox的No2。PromptView只回传同步输入及可见性，关闭提示不直接调用SDK恢复：原ModalFrame10先观察关闭并返回Scene，原子栈处理结果/变量后，NPC父事件才继续解锁和恢复HUD。trade-task-npc-game-20261107-b从原NPC委托按钮验证两条结果及取消手势，没有在测试中手动Tick/Execute。测试定位存在于opt-in宿主，公共视图不持有剧情变量或SDK上下文。

br标签由共享rich_text_layout处理，与原XmlBreakLabelProcessor的BreakLineGlyph语义对应，RmlUi/CEGUI工具适配器共用文本布局；它只影响展示，不改变脚本字符串、剧情状态或结果规则。单标签证据不代表87个特殊文本控件或完整富文本均已等价。

## 客栈模态选择边界

Inn通过普通ControlPageView接收同步指针和原扫描码；原TimerFrame/导航控制器解释输入，视图不决定住宿价格、剧情条件或脚本恢复。INativeUiPresentation只负责工厂与平台路由。原模态状态10观察窗口关闭后继续脚本，SDK等待和最终收费仍由原服务执行，不能由视图直接解除等待。现代分支不设置旧DLL模态目标，也不插入原本不存在的活动成员。

客栈现代路径现已移除旧DLL布局及控件：页面本地身份连接原TimerFrame规则与普通视图，源转换资源决定布局；RootAddress对旧调用者返回0，内部逻辑身份不得交给DLL。共享NativeShopSelectorInput在普通视图路径不再获取CEGUI模块，只通过视图读取选择/禁用并提交动作。保留的未迁移消费者仍使用原旧路径，构造入口暂借用现有会话组合工厂/reader，因此全应用CEGUI退休仍开放。

关闭时原布局可能再次发布几何，必须最后SetPresented(false)释放文档，并在owner退场时解绑输入/原始释放/手势回调。MouseButtonUp独立于Clicked处理，取消后原始释放仍跟踪源导航索引。最新组件与真实游戏证据见[客栈边界](../../game/ports/windows_rw/ui/inn_selector_window_native.md)；旧inn-view-component-20261107-a/inn-npc-game-20261107-f仅对应当时仍隐藏DLL根的阶段。自然步行、客栈委托、其它平台及完整退出另验。


## 动态源控件的复制与父子关系

ControlPageView的CopyControl/ReparentControl表达源控件的运行时复制和父子关系，不传递旧窗口地址、业务记录或公式。复制只保留单个控件的皮肤/内容，子级命名控件由控制器分别拥有，避免源身份重复。RmlUi Session登记独立控件名，拒绝重复名称与循环父子关系；复制清除临时选择/焦点/按压状态。ControlPage记录复制定义、最终父子关系和展示值，在关闭文档后重开时恢复，改变结构前取消正在进行的指针手势。复杂富文本/列表容器不能用此标量复制接口克隆。

该端口用于SelectDialog的动态答案行：原控制器仍决定生成/复用、导航、默认取消结果与关闭顺序，后端只创建控件与处理几何。现代路径现已不创建旧根/模板/动态窗口，普通父子关系从DialogAssets::ControlTree读取原XML；逻辑身份、父子结构和答案编号由呈现适配器持有。原共享规则经明确的结构/编号/外观端口访问，默认旧适配仍保留旧字段与逐态复制顺序，现代外观由源控件复制提供，不读DLL元数据。

取消后的原始MouseButtonUp仍执行源导航跟踪，独立于Clicked；回调通过弱生命周期门绑定，退场解绑输入/释放/手势并关闭文档。六组原几何组件及真实游戏循环中64次SDK探针观察通过，含默认Esc、结果[1,0,2,1]、取消续行、冻结、临时XML/文档释放及30帧Scene返回。SDK打开脚本为合成测试入口，原NPC/CSB仍待验。构造入口仍借用现有会话组合工厂/reader，全应用旧引擎退休另验。见[动态选项边界](../../game/ports/windows_rw/ui/select_dialog_layout_native.md)。


SelectDialog的SDK跨帧验证模块位于rmlui/tests/native_select_script_probe：它借用宿主的正式等待工厂/缓存窗口，在独立测试上下文编译合成脚本；公共视图、业务服务和布局实现不依赖这个测试。正常游戏帧更新ModalFrame，探针不手动推进游戏状态。select-sdk-game-20261108-a验证同上下文挂起/结果/取消与原游戏状态不变；原NPC/CSB分支另验。


## 世界地图与序列图像

WorldMap使用普通ControlPageView发布21地点可见/禁用、选择和角色标记位置。原WorldMapButtons/点击/确认/飞行/计时器与脚本服务继续负责可达性、方向、速度、到达和模块交接；RmlUi不复制这些规则。现代地图现已不创建旧布局/控件，不取得CEGUI/OIRAM模块或旧序列对象；源XML控件树提供普通身份，地点编号由明确端口保存到本地表。方向规则经SetSequenceImage直接发布原序列名，默认旧适配保留原对象获取/写字段顺序；后端复用共享序列播放策略。

页面关闭重开恢复已发布序列名，取消后的原始鼠标释放仍按源导航顺序跟踪；输入/按键/释放/手势回调均有弱生命周期门，退场解绑并关闭文档。现代位置端口保持原设计像素对齐，飞行数值仍由原控制器和RenderWare库计算。构造入口仍借用现有会话组合服务，全应用旧引擎退休另验；最新组件及真实目的地往返证据见[地图边界](../../game/ports/windows_rw/ui/world_map_window_native.md)。

worldmap-view-component-20261108-b验证原布局/确认/逐计时飞行与显示位置；初始化/目的地服务在该组件是显式夹具，真实SDK及状态11加载另验。该历史组件阶段仍保留兼容DLL控件/图像/序列对象，不能计为当时的CEGUI退休；上文现代对象退休由worldmap-no-legacy组件及SDK复验另行补证。新视图可替换边界与实际游戏业务验收保持分层。


世界地图的实际服务接线由worldmap-sdk-game-20261108-b补证：独立合成SDK只打开地图，正式主脚本服务执行原初始化/目的地，正常状态11/计时器/Loading/Scene完成M11↔Q06往返；缓存控制器跨真实场景加载复用，探针不写地点/剧情/坐标。公共视图没有新增业务公式。自然NPC/EVF打开入口仍单列未验；此证据不改变生产组件的夹具边界。


## HUD 显示适配阶段

原MinimapSceneUiStats/MovementDisplay/PlayerDisplay仍是规则的唯一实现。可选NativeControlPageBinding把imageset/image身份变成原UiImage描述，并记录纯展示的当前图片/按钮状态；ControlPageView只接收普通图片、单态皮肤和RGBA。未注入调用方继续原路径。原数值、角色状态、模式和闪烁标志由控制器/服务拥有，不能搬进后端。单态修改不能覆盖其它状态，读取现代展示不能依赖旧DLL的过期字段。

RootSizing::source_maximum属于RmlUi布局资源解释，HUD工厂显式选择；按原XML比例/偏移限制根尺寸，不询问旧DLL作为生产布局引擎。800×600组件已验证portrait根从804×604受限为800×600及后续SetSize/重开。其它布局/分辨率/子控件约束仍需证据。

hud-display-component-20261108-d只验证属性/移动显示和局部根约束，game_hud_enabled=false。真实HUD还需原鼠标动作/按压释放、可见性、嵌套小地图父子/纹理、倒计时、跳跃和角色服务组合；其旧根同时拥有小地图子树，隐藏时必须一起处理。当前Native HUD原鼠标构造/订阅并未完整接线，不能用键盘替代来宣称原按钮语义已迁移。

## 标量按钮的同步手势边界

ControlPageView::BindGestureInput是独立、显式选择的标量按钮端口，仅回传press/release/cancel及普通控件名；原BindInput的move/activate契约不变。原DLL BtnRun实测为press→activate→release，新视图保持同一调用栈顺序，不用事件队列延后一帧。列表数量继续使用自己的BindQuantityInput，普通容器不产生标量手势。

离开按钮再释放不激活，但仍结束capture；隐藏/禁用按钮或祖先、结构变化、关闭、显式PointerCancel及更换监听者取消capture。激活期间关闭文档仍完成release；若监听者已更换/解绑，不把旧release交给新owner。输入分派持有局部共享视图owner，允许回调释放最后一个外部视图引用；按下回调异常先cancel，激活回调异常仍release，之后重抛。平台失焦/capture丢失仍须宿主调用PointerCancel，该接口本身不接收窗口消息。

hud-gesture-component-20261108-b验证17项手势/生命周期情形及363组原显示状态。此端口不持有ActorControl、SDK、菜单服务或游戏公式；原HUD真实动作分派与生产生命周期尚未组成，game_hud_enabled/hud_pointer_actions/minimap_migrated仍为false。
## HUD 默认组合（2026-11-08）

Windows有普通呈现接口时默认选择HUD与小地图视图，运行时不再读取开发启用开关；组合入口只依赖接口，不把RmlUi类型带入游戏规则。--hud仅选择输入验收流程，普通Load/NewGame/战斗也使用相同默认路径。默认路径的技能、悬停、四人Tab、Help/System/重载、NewGame、自然胜利与失败/重载及未配置现代后端的旧NewGame回归已通过同程序验证。旧窗口身份/资源元数据、部分提示和其它平台尚未退休，下节保留显式选择阶段的历史结构与证据。

## HUD 的显式生产组合（2026-11-08）

NativeCeguiUiSession::SelectSceneHudView显式组合普通ControlPageView和NativeControlPageBinding，源控件名只在此呈现适配层映射为NativeSceneHudPointerAction。NativeMinimapSceneUiUpdate::DispatchPointerAction复用原MinimapSceneUiActions，真实ActorControl条件模式设置、System状态/事件服务及InputManager::InitializeState均在游戏适配器中。视图不持有这些owner，不用键盘捷径替代原鼠标动作。Help动作要求真实IMinimapSceneUiHelpRuntime，未提供时明确报错，不能当作成功空操作。

选择后原portrait根保持隐藏/脱离桌面；尚未迁移的minimap子树临时按原绝对坐标挂到desktop，随HUD原可见性流程附加/脱离。原LayoutWindows仍唯一计算位置，现代portrait尺寸/位置由视图提供，小地图继续用原适配器；DialogIsVisible在现代路径读取Presented。Stats/Movement/Player、计时文字及跳跃提示发布到选中视图；小地图控件仍走未绑定分支。此组合允许逐项迁移，不代表小地图已更换引擎。

Win32宿主仅捕获HUD三个动作按钮，透明区域交给原场景/小地图；模态页优先。持有期间取消、隐藏与待释放消息不得泄漏到新对白或场景。普通游戏owner在退场前ClearSceneHudView，取消输入、解绑回调和关闭文档先于owner/平台host释放。

hud-actions-game-20261108-e通过显式选择的实际游戏Run/cancel/System关闭返回、System设置/原Load及HUD恢复，共233帧。此证据更新了前两节显示/手势组件的组合进展，不改变那些组件回执的false范围。默认HUD选择仍旧路径；本节记录Run/System阶段；后续帮助入口补证见下一节。小地图本体、完整倒计时/跳跃/换人、其它平台与分辨率、完整退出还须验收。
## 帮助目录与入口服务

NativeHelpWindow复用原HelpWindow规则和真实数据库/设置服务，通过普通ControlPageView发布主题、内容、富文本和未读图片。内部控制器/回调记录不交给DLL，行ID与其分配地址分离，重建行使旧手势失效。ControlRowImage是普通展示描述；RmlUi只负责图片位置和对齐，不判断解锁或阅读位。此页不创建隐藏CEGUI控件/列表项。

NativeSceneHudHelpRuntime单独实现原HelpClick所需的事件、临时XML和状态服务，借用NativeArenaLoadRuntime真实句柄并进入原ModalFrame10；页面不决定何时回Scene。创建使用实际时钟给同一游戏MersenneTwister播种，缓存owner的重开/实际读档不会重复播种。帮助owner生命周期与System呈现服务分开，退出前取消/解绑；共享ModalFrame组合允许Help、Quest、Inn和Select复用正式冻结/呈现/返回路径。

hud-help-game-20261108-d在实际游戏验证普通输入、两条记录/两次原设置保存、重复阅读、分层返回、取消/关闭重开、ActorControl冻结、真实读档后同owner/不重播种/阅读位保留及文档释放。它补充前节Run/System阶段的Help缺口；默认HUD、小地图及其它未验部分保持单列。实现/证据详见native/ui/help_window_native.md。

## 小地图显示与游戏绘制边界

小地图底图、图标、旋转与地图区域仍由原MinimapManager/RenderWare服务绘制；这是游戏已有的独立绘制通路，不把它搬进RmlUi或另做动态纹理镜像。UI后端负责原minimap.xml的外框、场景名、按钮和命中，输入仍需转交原Toggle/Skill/Marker/Interaction控制器。

INativeUiPresentation新增CreateMinimap/Minimap普通ControlPageView工厂，与portrait各自拥有文档。NativeCeguiWidgetImages可显式借用两个页面绑定，按登记的控件身份选择唯一owner；资源身份同时登记，现代写入/getter不借旧控件字段同步。两个不同绑定争用同一控件会报错，同一绑定重复传入允许；无选中绑定的控件保留原路径。这是呈现适配层的资源兼容，不让游戏规则知道DOM或RmlUi类型。

minimap-display-component-20261108-f在800×600验证10个实际DLL控件矩形、双页皮肤/颜色独立、旧分支保留、重开像素与释放；同时用原DLL帧缓冲核对顶边176列和左边133行的覆盖。此阶段还未把小地图选入生产HUD，不提供假成功的Skill/hover服务。原小地图子树仍按上一阶段保留，按钮/悬停、真实服务和生命周期须继续迁移后才删除。其它分辨率的控件几何、全像素等价和平台运行另验。

后续生产组合minimap-game-20261108-c已让SelectSceneHudView同时选择两个文档。旧小地图根隐藏/脱离，文本、显隐、几何、角色图片和按钮输入转交选中绑定；原LayoutWindows仍计算位置，适配器仅把portrait相对坐标换成独立文档的绝对设计坐标。SceneHudActionButtonVisible读取现代祖先可见性与Presented，不询问隐藏DLL字段。

Win32按实际文档记录按下owner，两个文档同时清理hover，up只交给按下owner；隐藏/取消后的待释放消息不得落入模态页或场景。ControlPage文档背景不截获输入，源控件与显式blocker仍决定命中。此次真实接线最先在Run命中处暴露跨文档遮挡，独立组件新增两页并存/定位前后命中回归。

最终302帧验证新地图按钮与原Toggle/MinimapManager绘制开关联动、取消/恢复、marker真实actor创建和同步手势；Help/System/实际Load期间同owner、文档释放/重开和恢复通过。技能依然缺原ArenaSkill资源服务，点击会明确报缺服务；地图hover尚未接原Interaction服务。默认HUD仍保留旧路径，不能把本次范围描述为完整小地图或全部UI已解耦。


## 小地图悬停边界（2026-11-08）

NativeMinimapSceneUiUpdate复用原Interaction坐标/命中和真实GOB→MapInfo→GameString规则；IMinimapManagerHitRuntime不要求GPU绘制。旧字段和解析行身份仅在native适配层解释。RmlUi接收最终文字/位置和源布局，不拥有数据库、命中算法或提示时长规则。独立TextWindowView呈现minimaphintWindow，游戏会话管理原四秒时钟与独立owner。minimap-hover-game-20261108-h通过普通鼠标/真实文本/时钟/重开/模态及Load清理；有界私有角色定位不证明自然步行。默认HUD与旧兼容身份未退休，全部提示叠放尚待验证。


## HUD技能的游戏控制器边界（组件阶段）

NativeSceneHudSkillAction复用原MinimapSceneUiSkillAction的扣费/不足分支；实际PlayerManager属性仍由原getter/setter持有。NativeSceneHudSkillServices只借用场景管理器身份及动作/marker/UTF-8提示回调，不暴露UI引擎对象。所选槽与+A48动作不混用；构造拒绝缺服务，分派拒绝重入，原扣费先于动作，异常不制造回滚镜像。显示回调不决定许可或费用。新头加入不链接UI库的独立编译。

此阶段仅原生组件使用实际属性/数据库验证，动作回调明确为夹具；正式宿主还未注入新控制器，陷阱/寻宝/矿石/enthrall及场景计时清理须继续接线。不能将组件通过写成生产技能验收。


OM05资源层继续使用共享原生动画服务，直接绑定真实嵌入状态；没有把场景模型或动画放入RmlUi，也没有借隐藏GOB作为代理。ArenaActor更新端口必须传递实际actor及其嵌入动画receiver，不能靠全局“当前actor”隐式选择对象。双实例独立时间与释放测试保证此边界；技能生产组合仍未完成。


## 场景技能生产组合（2026-11-08）

NativeSceneHudSkillAction现由Win32宿主持有并显式注入，不再只是组件。原属性8扣气/不足分支仍唯一来自MinimapSceneUiSkillAction；具体场景动作由NativeArenaSkillManagerOwner处理，RmlUi只提供同步输入和UTF-8提示。原GOB许可/次数判断通过最小只读接口复用；寻宝/矿石图标在原MinimapManager集合创建/移除，未在视图复制。enthrall/OM05及十秒/淡出时钟仍属游戏服务。

借用的GOB/地图/音效服务在场景解绑时清空，HUD技能控制器在玩家退场前清理；原marker与陷阱资源身份分别计数。arena-skill-game-20261108-b证明原slot0气60→0、普通鼠标/C键、实际不足提示/时钟、记录退休与真实读档恢复；其它三类只由原资源组件证明服务，不称完整UI/命中验收。两最小共享规则在Linux直接编译执行通过，不代表Linux场景技能游戏接入。

## HUD Tab 与队伍业务边界

Tab 输入由原 MinimapSceneUiInput 负责许可与有效成员优先级轮换；NativeSceneHudInputServices 只借用 IScriptPlayerActionsRuntime，复用正式 PlayerManagerLeaderTransition / NativeScriptPlayerActionsRuntime 完成角色移除/加入、模型动画和 ActorControl 重新绑定。视图不解释成员偏移或决定轮换顺序，只显示适配器发布的最终头像/技能皮肤。2/3/4人原存档的普通Tab整圈及Load恢复已验收；原capacity误读已撤回，详细证据及独立战斗相机失败见 [队伍接线](../../game/ports/windows_rw/renderware/scene_hud_team_native.md)。此进展更新此前换人待接的历史记录，不证明全部HUD或CEGUI退休。

## Scene 遭遇战的外帧边界

Scene 游戏更新可能在怪物回调中切到 Combat。呈现宿主必须在完整更新返回后重查实际状态指针，按原普通帧规则跳过该转换帧绘制；不能因为旧HUD曾加载就把战斗相机借给Scene。该规则属于游戏状态/平台组合，不进入RmlUi视图，也不由帮助页判断是否允许遭遇战。Scene专用探针被自然遭遇战打断应明确失败并报告实际状态，不修改业务许可或禁用怪物制造通过。具体指令、局部回归和未验范围见迁移记录末尾。

## 战斗行动盘的窗口适配边界

CreateCombatAction返回普通ControlPageView。原许可/魔法检查、导航和Attack/Defend/Flee仍由战斗控制器执行；适配器把源控件身份映射成同步原语义，RmlUi只负责值状态、命中和生命周期。NativeCombatActionController已移除CEGUI导入和按钮字段读取，统一由窗口适配器选择现代值或旧DLL实现。18条现代视图事件与DLL连接分别统计，不伪造旧连接；其它嵌入选择器仍待迁移。原DLL实测点击→导航release，异常保留但release完成。平台必须处理取消和关闭源页的待释放消息。原槽1自然遭遇战/取消/真实防御任务创建已有局部证据；完整战斗/全部UI和兼容身份退休另验。详见 [行动盘](../../game/ports/windows_rw/ui/combat_action_window_native.md)。

行动盘的实际业务证据已扩展到目标取消/确认、该Player的正式Attack域replay任务、原Monster属性下降与普通逃跑/Scene返回。测试只读取NativeCombatPlayerActionMemory/实际任务域/原属性，不让RmlUi决定目标、命中或伤害，也不使用诊断读取驱动正常UI更新。其它战斗页面仍为独立迁移范围，详见行动盘记录末尾。

## 失败与 GameOver 的独立游戏绘制

失败结果与延迟横幅仍由原战斗服务决定，横幅经普通DrawOverlayView交给RmlUi。GameOver全屏图原本通过独立RenderWare服务绘制，没有CEGUI控件；原CombatTransitionOverlay唯一持有五秒计时、透明度计算和Logo返回规则，不在UI后端复制。这条原游戏绘制服务继续复用，不能将其保留误记成旧UI引擎仍承担布局。

独立NativeCombatDefeatSmoke只发普通Defend与菜单/读档输入，应用显式测试开关下只读真实owner和三个GPU采样，不进入公共视图/业务服务。实际自然失败/角色清理、现代失败横幅、GameOver淡出/纹理视图释放、RmlUi菜单90帧和同进程读档取消/确认/场景恢复已通过一个源存档验证。测试等待实际绘制，不以Entry可见状态代替截图证据；菜单保留原Load选择。其它失败原因、重复失败/NewGame和平台仍另验。详见[失败流程](../../game/ports/windows_rw/renderware/combat_defeat_flow_native.md)。

## 跳跃进度条与业务时钟

普通ControlPageView只呈现源JumpHintWindow、遮罩几何和可见性，NativeJumpHintProgress的现代适配器不再持有DLL根或图像地址；共享JumpHintProgressBar仍唯一负责累加/回绕/显示复位。14-word原生兼容记录保留，ActorControl只读取进度值，许可/距离/速度/飞行仍由原游戏服务决定；这个记录的保留不等于全局ABI退休。

实际UiFrameManager沿原入口更新，隐藏视图关闭文档且不更新/不重开，重新显示用缓存基线复位；普通视图和GPU资源在平台host之前释放。18项原DLL几何、实际帧单次更新及GPU组件通过，同程序游戏回归通过；真实玩家按住/释放Space及飞行流程仍未验，不以组件构造或直接进度更新冒充它。详见[进度条边界](../../game/ports/windows_rw/ui/jump_hint_progress_view_native.md)。

真实跳跃后续补证：独立NativeSceneJumpSmoke仅通过普通移动/转身/Space输入触发原许可、预览、飞行和落地，观察器复用原GetDisplayState并只读真实clump/状态。原槽18的一条实际链已通过，记录真实最高点/起终位置及现代进度/dummy释放；组件回执仍不证明玩家跳跃。不会把测试导航、角色状态或物理公式放进RmlUi。取消/模态、其它跳跃分支和平台仍单列，详见[真实跳跃链](../../game/ports/windows_rw/renderware/scene_jump_ui_native.md)。


## 拼图棋盘的资源边界

后续第一关普通成功输入已补证：StaticBoard在适配器显式启用指针命中，原规则负责17次移动与成功门控；只读Elements/CellSize/HasActiveSelection供观察和定位，视图与驱动不写棋盘或结果。17个实际操作帧保持世界/ActorControl冻结，原延迟关闭后SDK读取结果1。见[成功链及未验范围](../../game/ports/windows_rw/ui/puzzle_window_success_native.md)。

`NativePuzzleBoard` 新增普通叠加运行时入口，原 UiPropertyGrid 唯一负责规则；本地资源 ID 和 UTF32 字符串归适配器 owner，不传给 DLL。18 套组件布局及规则/GPU 对照通过。后续生产 NativePuzzleWindow 已显式注入普通页面和私有棋盘批次：现代路径不创建 DLL 布局根或事件连接，原窗口规则、计时和 SDK 等待继续消费原服务；鼠标释放同步传输。帧owner在DOM之后、全局结果批次之前提交棋盘，解绑随frame退役。受控SDK脚本进入真实状态8的取消/超时/重开/脚本恢复已通过，不能推为自然剧情入口或所有关卡成功验收。详见[生产窗口边界](../../game/ports/windows_rw/ui/puzzle_window_view_native.md)和[组件证据](../../game/ports/windows_rw/ui/puzzle_board_view_native.md)。


## 两种小游戏共用呈现、独立规则

NativePuzzleWindowKind只选择适配器使用的源页面与原规则模块。普通Puzzle与Jigsaw共享ControlPageView/私有DrawOverlayView端口，分别调用PuzzleWindowInput/Counter/Result或JigsawWindowInput/Counter/Result；Jigsaw移动预算不由DOM或视图计算。JigsawWindowStep::InitializeBoard是原流程抽出的最小普通接口，旧SetWithTimer继续复用它，未复制公式。

延迟关闭事件记录创建owner，闲置窗口退休不取消其它窗口的事件；活动窗口指针只借用其owner。窗口消息验证使用逐帧PostMessage和主消息循环，逐项检查实际棋盘、结果、SDK等待、输入栈及销毁后重建，避免低层UI调用掩盖平台分发缺口。12套Jigsaw已验证导航，第一套已验证成功/耗尽，不能推为其它关卡、自然剧情或全平台完成。详见[Jigsaw边界](../../game/ports/windows_rw/ui/jigsaw_window_view_native.md)。


## 商店入口的逻辑身份与旧窗口地址

共享 INativeSelectorNavigationLayout 新增 InputRootIdentity()，默认返回 RootAddress() 以保留旧消费者。商店入口现代实现的 RootAddress() 为 0，输入身份是适配器拥有的源 XML 逻辑 ID；Availability/Input 只用后者检查 owner 是否存活，不读取旧根。现代路径不创建 TradeSelectWindow 的旧根/十个控件，也不获取 CEGUI 模块；原八个动作、可用性和导航继续走原规则。取消释放与成功激活后的释放分别同步衔接，关闭解绑全部回调并使身份失效。

组件的 160 组源状态及实际 NPC 出售/委托流程已验证该边界，证据见 [入口选择页](../../game/ports/windows_rw/ui/shop_selector_layout_native.md)。此处只退休入口旧对象；主 Trade 页面仍保留隐藏兼容对象，应用启动组合和其它未迁移消费者也仍依赖旧设施。


## 主交易页的控件与资源退休

NativeTradeWindowLayout 的现代路径现从原 XML ControlTree 持有 75 个本地控件身份，图像和头像由源名称解析到普通资源描述，不再加载隐藏 DLL 根/控件、页属旧 imageset 或位图字体。RootAddress 为 DLL 专用，现代为 0；IsLive 是独立生命周期端口，数据、列表、导航、详情、比较、输入、确认、重复、预览及生命周期组件不再借旧根判断存活。逻辑 ID 不得传入 DLL 或解引用。

原构造的 Level_font 与格式值由呈现适配器解释为源位图字体/普通对齐，数量、价格、库存、图谱、角色统计、实际交易和模型/效果仍由已有服务唯一负责。输入与数量回调采用弱生命周期门；原同步时序、失焦取消、模态和关闭/回调退休检查保留。测试侧已去掉对现代旧根、列表或控件名称的 DLL 读取，分别验证源值、独立 XML 几何、旧对象不存在以及真实 NPC 流程。公共视图没有新增业务公式。

生产组合和原 NPC 证明入口/主 Trade 控件退休；应用启动、Trade 组合的兼容模态查询、其它页面与平台仍依赖旧设施，全应用 CEGUI 退休尚未成立。最新证据及失败纠正见 [交易边界](../../game/ports/windows_rw/ui/trade_window_layout_native.md)。前节商店入口阶段的“主 Trade 仍隐藏控件”是其历史状态，由本节更新。


## 锻造页的布局身份与跨页父级

现代 NativeSmithWindowLayout 接受普通 ControlPageView 注入，或借生产组合创建视图；从原 XML ControlTree 拥有 33 个源控件本地身份，不创建旧根/控件/页属旧 imageset。RootAddress 为 DLL 专用（现代为 0），IsLive 独立描述生命周期。页属列表、标签、确认、动作、预览和显示适配器不获取旧 UI 模块；游戏服务继续唯一执行制作、材料/费用、强化/注灵及模型/效果。

原显示事件中的根只在呈现适配器解释。现代工具栏/信息栏是独立画布文档，显示时验证 Smith 原点后发布画布父级 0，避免本地 ID 被其它兼容 owner 当 DLL Window 解引用；隐藏时不查询已关闭视图几何。旧默认分支保持原窗口父子/事件顺序。普通视图没有增加原事件地址、旧窗口类型或业务公式。

原 Clicked 与 MouseButtonUp 分开同步传递，成功激活后跟踪导航，取消释放仍跟踪索引而不执行动作；弱生命周期门覆盖输入/释放/手势，退场解绑并释放文档。组件、F5 系统制作/强化/注灵、同程序交易/System/NewGame及旧 Smith 预览/owner回归已有边界证据，详见 [锻造页](../../game/ports/windows_rw/ui/smith_window_layout_native.md)。店内收费、其它分支/平台和全应用 CEGUI 退休继续开放；生产会话组合与其它兼容消费者仍有旧依赖。


## 装饰与信息栏的源身份退休

NativeSystemMenuDecorations 的现代分支可显式借用普通 SystemOverlayView，通过源 XML ControlTree 拥有 frameToolbar/decorator/gameInfo 的 14 个本地身份；不加载旧布局/页属 imageset、不创建 DLL 控件或订阅，也不再镜像写入旧文字。原 FrameToolbar/GameInfoWindow 规则继续调用库存、时间、帮助和关闭服务。源 frame/image ABI 仍是适配器私有实现，普通视图不包含它们或 RmlUi 对象。

LegacyRootAddress 只返回实际 DLL 根，现代为 0，SystemMenuPages::FindFrameRoot 不再向其它 owner 暴露本地 ID。未退休页面的真实旧父根仍由兼容边界验证画布原点；底部 sysToolBar 仍有独立隐藏旧对象。这个局部退休不能支持应用不需要 CEGUI 的结论。

绑定更换前取消持有手势，现代分派通过弱门并复制当前回调，退场解绑/关闭文档。组件补证按住帮助后 owner 销毁/重建不会把旧释放交给新 owner；实际 System 帮助/关闭、金额/计时、嵌入读档和相邻六组流程已有同程序证据，详见 [装饰边界](../../game/ports/windows_rw/ui/system_menu_decorations_native.md)。其它平台、完整视觉/命中和全应用退休继续开放。


## 底部工具栏的元数据适配与剩余原指针输入

sysToolBar 的现代分支现从原 XML 持有 11 个本地身份，不加载旧 imageset/布局、不创建 DLL 控件/Clicked 订阅。SystemToolbarRootAddress 是 DLL 专用，现代为 0；SystemToolbarIdentity 用于普通加载/导航生命周期。NativeSystemToolbarActions 在现代路径以空模块构造，源名字和选中/高亮/禁用/可见性经普通状态适配，源父级转换为画布上下文，框架 image/事件/偏移不进入后端。

原 Operations/Visibility/ClickActions/UiNavigationList 和游戏 delegate 继续唯一处理七动作、按键、可用性/队伍条件和返回 Scene。界面不拥有这些规则。更换/清除输入 owner 取消手势，Session 退场释放身份。默认没有现代呈现的调用方继续实际 DLL 分支；启动/其它页面尚未退休。

工具栏现通过 SystemOverlayView::BindToolbarPointer 回传普通按钮编号和同步 move/release，NativeSystemToolbarActions 复用原 hover/track 与真实活动数组。移动不跟踪索引；Clicked 后才释放跟踪，快捷键不制造移动。页面层/owner 变化及失焦/外部捕获丢失丢弃旧手势，显式取消可保留原始释放。平台层区分 WM_CANCELMODE 默认释放捕获的重复通知与外部捕获丢失，不把 Win32 消息带进公共视图。组件验证取消后 Right/Enter、真实通知/时序和生命周期；八组同程序实际游戏流程通过。详见 [工具栏边界](../../game/ports/windows_rw/ui/system_toolbar_view_native.md)。前节仍隐藏旧对象、缺移动/释放接线的说明为历史阶段，不代表当前实现。全应用 CEGUI 退休和其它平台仍开放。

## 角色状态页的逻辑身份与服务边界

NativeRoleStateWindow 可显式注入普通 RoleStateView，现代分支不获取 CEGUI 模块或创建旧布局/页属资源/订阅。107 个源 XML 本地控件 ID、角色编号和图像描述由适配器拥有；LegacyRootAddress 的现代返回值为 0。角色排序、属性比例、选择/换位和场景许可仍复用原服务；视图不持有玩家或重复计算规则。SourceWidth 为源设计像素，适配器使用原公式发布最终宽度；普通事件只携带源控件名和指针坐标。

原装饰事件的源页根在适配边界转为画布 0，避免本地 ID 被当作旧父窗口解引用。更换输入监听者取消旧按压，退场解绑并释放文档；初始化的临时文档也关闭。真实四人换位/重开/键盘还原、107 旧控件不存在和 XML 几何已有 Windows 单场景证据；单人/限制警告、其它平台及全应用旧引擎退休仍另验。详见[角色页边界](../../game/ports/windows_rw/ui/role_state_window_native.md)。历史“隐藏旧角色根/镜像状态”不代表当前现代路径。

## 任务／章节页的源身份和导航

NativeMissionWindow 可显式注入普通 ControlPageView，现代路径不创建旧布局/页属资源/订阅，也不获取 CEGUI/OIRAMLOOK 模块。21 个源 XML 本地身份留在页属适配器，List/Details/Interaction 通过值行、图像和选择/滚动端口工作；LegacyRootAddress 的现代返回值为 0。任务记录、StoryDesc、章节同步、详情、许可和活动栈继续由原服务负责，UI 不拥有第二份任务/剧情状态。

列表固定列、不可拖动/排序等政策来自原构造；表头和选中状态由视图提供，不读写旧控件字段。本地根在装饰事件边界转换为画布 0。页签 Clicked 和 MouseButtonUp 独立同步，捕获释放在动作后跟踪，取消后的原始释放不激活；弱回调门与退场解绑关闭输入/文档。实际 24 任务/127 章节、取消后接键盘、原滚动同步与返回/重开已有 Windows 单场景证据；其它 Story/平台及全应用旧引擎退休另验。详见[任务页边界](../../game/ports/windows_rw/ui/mission_window_native.md)。历史隐藏 DLL 根和镜像元数据的说明不代表当前现代分支。

## 仙术／特技页的按钮值与视图端口

NativeMagicWindowLayout 可显式注入普通 ControlPageView，现代分支拥有 71 个源 XML 本地控件身份，不创建旧布局/页属资源/订阅。RootAddress 仅表示真实 DLL 根，现代为 0；IsLive 独立检查生命周期。ControlKey/SetControlKey 在适配器本地保存按钮索引和记录键，显示/输入/学习消费者不通过 DLL UserData 或 DOM 属性传递业务身份。原玩家集合、学习/成本/施法/目标/效果继续由既有服务唯一负责。

现代输入通过弱回调门分开处理激活和释放，取消释放只跟踪原分类导航；现代合成 Stunt 点击是适配层私有普通事件数据，不构造 DLL EventArgs。装饰事件的本地根转换为画布 0；隐藏/退场释放文档和绑定。普通视图不持有玩家、游戏公式、原事件编号或 UI 引擎对象。实际六分类/学习/治疗和所列特技十次施放已有单场景证据；更多分支/平台、全部声音和全应用 CEGUI 退休另验，见[仙术页边界](../../game/ports/windows_rw/ui/magic_window_layout_native.md)。

## Equipment 本地身份与独立释放端口

现代 Equipment 的 NativeEquipmentViewBinding 拥有 XML 源控件身份、ControlKey、图像/set 键及原固定两列政策，取代隐藏 DLL 控件的 UserData/图像/列元数据。列表、动作、角色、详情、选择与交互适配器在现代路径不获取旧 UI 模块。LegacyRootAddress 现代返回 0；普通值端口不暴露本地 ID 作为外部窗口指针。默认旧消费者保留旧实现，全应用启动依赖另行退休。

InventoryPageView 的 BindPointerRelease 是独立的同步输入通知，保留原激活先于释放跟踪的时序；不改变未绑定此回调的 Property 激活契约。显式取消可保留下一次原始释放，失焦/隐藏/外部捕获丢失及监听者更换使旧手势失效。分派持有当前 view，适配器以弱生命周期门绑定，owner 退场解绑并关闭文档。后续后端须实现同一契约，不能延后一帧或让新 owner 接受旧释放。

装备/卸装/丢弃、属性公式与原模型预览仍由真实游戏 owner 唯一执行；UI 只传展示状态、实例序号及输入。原 recent-first 注册顺序和固定列宽由页面适配层解释，不进入库存业务。54 个旧控件不存在、29 个独立 XML 矩形、六槽真实名称、84 属性词恢复和实际实例变更已有 Windows 原槽 74 证据；其它平台、全部警告/限制及全局 CEGUI 退休不由此证明。详见 [迁移记录](../history/UI_MIGRATION.md)。


## Property 构造时选择后端与本地元数据

Property 现代 owner 在原生命周期执行前取得普通 PropertyView，从源 ControlTree 分配 21 个页属逻辑身份。原构造/导航兼容端点在 native 适配层解释 ControlKey、选中/高亮、固定列政策与图像描述；后端接收普通值，不接收 DLL 指针。列表/详情/面板在构造时显式借用视图，现代不创建旧控件或订阅，选择/丢弃从真实库存解析普通序号。LegacyRootAddress 现代为 0，根事件父级转换为画布 0，不能把逻辑 ID 交给其它页 owner。

分类激活与源释放分别同步连接，采用 InventoryPageView 的取消/捕获/owner 代际契约；键盘保留原激活后释放，recent-first 导航顺序由页面适配器和原控制器解释。弱回调门在退场解绑。库存、原道具效果、角色选择、场景/剧情与模型/花台/LH 仍由真实游戏服务拥有；没有新增业务镜像。生产 owner 仍借用现有会话工厂和资源 reader，后端必须在构造前接入；全局 CEGUI 启动解耦与其它消费者另行完成。实际道具使用/丢弃和 66 项测试证据见 [迁移记录](../history/UI_MIGRATION.md)，不推论全部特殊道具或全平台已验收。

Property 的退场顺序须让普通视图存活到源身份销毁完成，再 reset 视图和资源 reader；不能用已清空的视图指针判断后端而误走旧 DLL 销毁。实际 retained startup owner 的释放/关闭/重复关闭由 opt-in 原生冒烟生命周期回调验证；测试回调不进入 portable 接口或业务服务，且不能代表完整应用退出。

## 共享弹出菜单的值记录与 owner 生命周期

NativeMenuWindow 现代 owner 从源 XML 持有三个布局身份和本地动态按钮、普通标签/命令头、父子容器、几何及选中/禁用元数据，不创建隐藏旧控件或 DLL String。兼容 164 字节记录步长仅在原生适配层服务原共享命令规则，不跨入普通 PopupMenuView，也不代表业务数据的第二份 owner。后端只接收 PopupMenuEntry、位置/高度和同步普通输入；原业务消费者唯一解释命令与参数。

SourceRectangle 提供原设计局部矩形，替代在生产中查询旧 DLL 几何；构造阶段缓存后，原定位/高度逻辑继续由控制器执行。普通端口不返回窗口指针、DOM 或 GPU 类型。LegacyRootAddress 现代为 0；动态身份不能被其它 native 调用方当作 DLL 地址。

弱回调分派借用当前 Impl，PointerUp/Key 保持当前视图存活，BindInput/隐藏先取消旧按压。命令严格先清理再同步执行；回调可重开或销毁最后 facade。关闭保留视图直到源身份销毁完成，后端、命令 owner 和共享 facade 的生命周期分别管理。现代/默认旧组件与真实道具流程已有证据；角色选择器、全局启动、其它平台及完整视觉等价另验，见 [迁移记录](../history/UI_MIGRATION.md)。

## 角色选择器的源身份、释放与独立 owner

现代 NativeRoleSelector 拥有 56 个 XML 源身份、ControlKey、原导航/选中和复制回调记录，替代旧控件 +280/+1201/+1202 的直接读取；这些兼容字段仅在 native 适配层解释，不进入普通视图。角色排序、人数布局、属性条、真实规范角色/context 和道具/技能效果仍由原控制器/服务执行。LegacyRootAddress 现代为 0，不能把本地 CardButton 身份交给 DLL。

RoleSelectorView 的同步释放与成功激活分开：激活/原重排完成后跟踪 MouseButtonUp，显式取消仍可跟踪源卡片，默认失焦/隐藏/新请求或监听者替换使旧释放失效。原生回调通过弱绑定借用当前 Impl，视图在 Key/PointerUp 中保持存活；owner 可在选择回调内销毁，退休后不再访问其源身份。

工厂为每个控制器持有独立视图，显示时切换平台输入路由并隐藏旧视图。隐藏控制器的构造和退场不能覆盖当前 owner；视图资源与业务回调各自有明确 owner。源 Root 最大尺寸从 XML 读取，共用内部解析 helper；实际 RML 局部像素和源父尺寸只承担单位适配，不依赖隐藏 DLL 几何。0..4 人原 DLL 参考、56 旧控件不存在、请求/owner 隔离及真实道具流程证据见 [迁移记录](../history/UI_MIGRATION.md)，其它消费者/平台和完整应用退出另验。


## SystemSetting 旧对象退休（2026-11-09）

现代 SystemSetting 在构造前选择普通 SystemMenuView；源 XML 的 63 个控件及两个逻辑滑条 thumb 身份由 NativeSystemSettingViewBinding 拥有，不创建旧 DLL 布局、控件、imageset 或事件连接。旧字段偏移只在原生适配边界翻译为本地 ID、选中/高亮和普通滑条值；不把它们作为 DLL 地址。RootAddress 只表达旧根，现代返回 0；HasSystemSettingLayout 单独表达控制器生命周期。

原 SystemSettingVisibility/Actions/Options/Audio/Stats/SaveList/Confirmation/Result 仍负责选择、设置、音量映射、统计、存档与恢复。视图只显示普通值并同步回传输入；监听者更换取消旧手势。现代内嵌列表不构造无用途的旧 NumberedList renderer，也不构造 DLL EventArgs。关闭先退役行与输入，在视图仍存活时清除现代 frame 根身份，再释放绑定与宿主。

组件覆盖两种模式与十页、旧控件不存在、同步输入/owner 更换和正常 UI Stop；实际游戏覆盖设置/音量与内嵌 Load。当前实际 M19 场景按原规则禁存档，内嵌 Save 真正写入仍未验；不能把组件显示 Save 当作写盘成功。其它消费者与全应用 CEGUI 启动仍需继续退休。详见 [SystemSetting 边界](../../game/ports/windows_rw/ui/system_setting_storage_native.md)。


## SystemSetting 实际保存服务链（2026-11-09）

后续 Q02 原槽 7 验收补齐了系统菜单内嵌 Save：原规则启用保存，原确认/结果控制器调用唯一 NativeGameSaveWrite 服务，普通视图显示刷新后的行及缩略图。新增 NativeSystemSaveSmoke 只存在于 opt-in 测试，普通窗口输入驱动取消/关闭/重开/确认；读取真实计数和文件验证结果，不直接调用存档服务或改写许可/游戏状态。保存与读回均经过原游戏状态机。

268 帧流程覆盖取消不改文件、确认只写一次、原列表刷新/文档释放及内嵌 Load 读回；另一个进程以 41 帧冷读新档，验证 Q02/Q02/story20300。该证据补充上节 M19 禁存档场景的范围，组件本身仍不执行写档。冷读测试会按现有框架规范化私有设置，不等于设置冷启动持久性通过；空槽、全部存档变体、其它平台与完整退出仍另验。见 [系统存储服务边界](../../game/ports/windows_rw/ui/system_setting_storage_native.md)。


## HUD 的源图片资源身份（2026-11-09）

现代 HUD 的 Stats/Movement 及双页 Player 显示以空模块调用原生图片适配器；原 XML/imageset 经现有资源 reader 转为普通 UiImage，由页面绑定持有稳定 ID、当前图片和按钮单态值。进程共享的单调原子计数器只分配 ID，不保存资源、页面或业务状态。两个页面共享一次适配器调用时，返回的同一 ID 在各自 owner 登记普通资源描述；临时适配器销毁不会丢失页面当前图片。

原 Stats/MovementDisplay/PlayerDisplay 和 UiIconCatalog 继续选择分档、角色、模式及图标名，不把公式搬进 RmlUi。纯现代路径拒绝未绑定旧控件，不以旧 DLL 图片作为回退；默认旧和显式混合消费者继续原路径。空模块组件和实际四人 Tab/场景技能/读档验证已有证据，但 HUD 初始化仍创建旧布局、SelectSceneHudView 仍借旧控件身份；这些对象和父级生命周期必须继续退休，之后才能移除页属旧 imageset。见 [资源边界](../../game/ports/windows_rw/ui/hud_source_resources_native.md)。


## HUD 与小地图本地源身份（2026-11-09）

现代 portrait/minimap 构造在后端选择后读取原 ControlTree，为 12/10 个控件建立互不重叠的页内身份，不创建旧布局或控件。RootAddress 专用于旧 DLL 根，现代为 0；RootIdentity 只在原生适配层供原控制器使用，不能交给 DLL。HasLayout 表达布局生命周期，HasSceneHudView 单独表达游戏输入 owner 已绑定，避免准备视图时提前把未接线 UI 当成可用。

原 SceneUiComponent/Visibility/LayoutWindows/Stats/Movement/Player/Input/Countdown 和游戏小地图渲染服务继续负责原规则与值。现代父级操作校验 Canvas/portrait 身份后只发布 Presented，不读写旧父指针。关闭先取消捕获、解绑输入/手势、关闭文档，再释放本地身份与字段。初始化跳跃提示复用原 SetJumpHint，包括归零位置；余下旧战斗布局显式准备自己的旧粗体字体，不依赖 HUD 顺带初始化。

该局部退休经组件原 DLL 22 个矩形/旧控件不存在/同步输入/重开及正常 Stop 验证。它替代上节资源阶段仍借用旧控件的状态，但应用级 CEGUI、其它消费者与各平台仍未退休。详见 [HUD 边界](../../game/ports/windows_rw/ui/hud_source_retirement_native.md)。


## 战斗 Main 的源身份与父级边界（2026-11-09）

现代 Main 的 17 个源控件由 owner 本地绑定持有；State 不获取 CEGUI/OIRAMLOOK 模块，鼠标事件使用私有普通身份，回调继续在当前输入分派同步执行。原 CombatConsole 序列、tooltip、图标状态、计时与战斗服务不变。会话区分旧 CombatLayoutRoot 与普通 CombatLayoutIdentity；其它战斗子页的父级参数在适配边界校验并映射到画布，不把本地 ID 当 DLL 指针。

原 Main oracle 的释放检查活动 owner 和挂接子布局；现代构造不偷偷复用隐藏旧 Main。相邻三页仍有真实旧消费者，因此本轮不删除它们。组件原 DLL 对照和实际原服务攻击/施法/恢复/偷取/胜败已有局部证据，其中 5507 自然成功扣 5SP 并获得 3006×1；未把业务规则或结果写进后端。详见 [Main 源对象边界](../../game/ports/windows_rw/ui/combat_main_source_retirement_native.md)。


## Combat Action 源对象退休（2026-11-09）

现代 Action 不再创建原 CombatActionConsoleWindow 的七个 DLL 控件。源 XML 提供控件树，owner 本地身份连接原构造、可用性、导航与命令服务；原元素初始化赋予的命令编号存入本地表。RmlUi 只接收最终显示值和普通输入，不判断攻击、施法、道具、逃跑资格或执行费用/效果。普通根身份不会传入 DLL；现代适配器保持空 CEGUI 模块，旧 oracle 布局必须在其 owner 关闭后显式退休，活跃 owner 受到保护。

组件对照 128 组可用性、六个按钮几何及原同步点击/释放顺序，检查七个源控件名在真实 DLL 注册表中不存在；组件帧缓冲与上一相同夹具逐 RGBA 字节一致。实际攻击、法术、道具、特技、选择器、胜利和失败/菜单/重载分别另有游戏循环回执。这里只退休 Action 七控件；嵌入的选择器布局、Role、Ending 及全局 CEGUI 仍需继续审查与退休。详见 [Action 边界](../../game/ports/windows_rw/ui/combat_action_source_retirement_native.md)。


## 三个战斗选择器的源对象边界（2026-11-09）

Magic/Property/Stunt现代布局现分别拥有11/9/5个原XML控件身份，不再创建隐藏DLL控件。分类按钮ID由原初始化算法赋值到owner本地表，列表服务通过同一接口读取/更新；现代列表资源经普通源imageset描述取得，布局/列表适配器均不获取CEGUI或OIRAMLOOK模块。原学习、库存、MP、分类导航和选择服务仍是唯一业务实现。固定列/无排序请求在适配器中明确校验，不给通用UI加入技能分类公式。

25个源控件的独立原DLL矩形和45状态/4356单元格对照通过，源注册表缺席与实际原战斗命令分别验收。原根尺寸上限属于后端解释XML的职责：工厂复用source_maximum修正Magic根804→800的历史偏差。源身份不得作为DLL地址；普通路径关闭时解绑输入、释放文档与清理借用span，不调用DLL销毁。Action嵌入这三个源owner；Role/Ending与全局CEGUI仍待退休。见[选择器边界](../../game/ports/windows_rw/ui/combat_selector_source_retirement_native.md)。


## Role 源控件与换人元数据（2026-11-09）

现代Role已使用原XML的71个本地身份；原初始化器的61个控件、条宽、字体和四个输入仍沿用原规则。Elements/Frame图片访问使用页面拥有的普通资源，现代模块句柄为空；九个数字的原默认对齐由组件独立DLL读数核对，生产不再查询旧控件。换人actor映射由Elements owner持有，Frame写入、Input读取，再交给原替换服务；不把actor指针或资格公式放进RmlUi。

Frame明确借用匹配的Elements及普通视图，绑定寿命claim，订阅失败回滚，关闭后释放。Elements在Frame存活时拒绝关闭；失败的重复owner构造只清理自己的状态，不解绑原owner。旧oracle必须在owner关闭后显式退休，现代父级身份不交给DLL。公共编译门新增Role Elements/Frame/Input头，当前55个头逐个独立编译。组件、四人服务夹具、真实战斗及遗留栅格差异分别记录在[Role边界](../../game/ports/windows_rw/ui/combat_role_source_retirement_native.md)；Ending和全局CEGUI仍未退休。


## Ending和现代战斗装载边界（2026-11-09）

Ending现与其它三张核心战斗主布局一样使用原XML本地身份，原报告/奖励/升级/声音/任务与Scene返回保持原服务。普通源绑定拥有图片描述，现代Window/Elements/Presentation/Tasks/Result的模块句柄为空；独立source helper共享71控件映射，完整Window及独立Elements都保护退休。同步按下、异常转抛与重入/生命周期约束保持原规则。只改水平格式时保留原垂直值，独立DLL读数验证StaticMoney的2/2。

现代LoadOriginalCombatLayouts不再装载旧四布局/字体/imageset，默认旧加载仍保留事务回滚。旧资源准备与单布局装载成为明确入口；参考选择器只请求其自身资源，不借创建无关Ending来触发字体准备。核心四布局均已普通化，不代表全局旧引擎/其它调用方已清除。公共头编译门新增Ending Elements/Window/Presentation，当前58头逐个检查。真实流程、惰性owner观察器修正及未复现的旧装备oracle异常分开记录在[Ending边界](../../game/ports/windows_rw/renderware/combat_ending_source_retirement_native.md)。


## Poetry presentation and script ownership (2026-11-10)

PoetryView presents the original images and scalar opacity without owning reveal,
pause, fade or script progression. NativePoetryDialog receives a view factory;
PoetryResumeDialog, the original named timer and the SDK visibility wait remain
the only game rule owners. The RmlUi adapter uses numeric opacity properties so
reading the previous value cannot accumulate decimal serialization error. The
modern runtime maps page-owned control records, never fake CEGUI windows. Its
document closes on original visibility/lifetime boundaries. Two actual Windows
player SDK fixtures pass full animation, callback continuation and resource
recovery; natural story entry remains open. See [evidence and limits](../../game/ports/windows_rw/ui/poetry_rmlui_native.md).

## Windows source coordinates and configured resolution (2026-11-10)

The ordinary player entry now retains the configured display size instead of
injecting fixed diagnostic dimensions. SystemMenuView rectangles and pointer
input share original 800x600 design coordinates; the backend owns viewport
scaling and letterboxing. Game option/audio/navigation services retain their
original rules. Frame evidence records both actual client and raster dimensions
so a changed configuration alone cannot establish a resolution pass. See
[implementation and validation limits](../../game/ports/windows_rw/ui/player_resolution_native.md).

## Windows player audio and automation policy (2026-11-10)

The current task targets Windows only; other platform integration belongs to
the separate port tasks. Player settings persist through the existing game
reader/writer. The RmlUi view publishes input and receives slider state, while
the original services own inverse volume mapping, music/SFX state and saving.
The independent native startup master policy enables normal player audio and
mutes diagnostics/automation without changing saved user volumes. The Miles
adapter reads the actual DLL master value rather than a cached mirror. Real
UI write/cold-read processes and the silent original-DLL policy test pass;
see [evidence and precise limits](../../game/ports/windows_rw/ui/player_settings_storage_native.md).

## Specialized feedback and input lifetime (2026-11-09)

Common/YesNo prompts and Property/Equipment now use the injected typed feedback
port, preserving distinct original button/list release order. Role StaticImage
hotspots retain business callbacks without invented default button sounds. Input
replacement, callback reentry and final-owner release receive explicit lifetime
protection. The118-target relink, eight wrapped components,69 selected CTests,
22 same-build bounded game workflows and separate80-case prompt regression pass.
Original font and natural Stunt prerequisite failures remain retained and unresolved;
no gameplay formulas were changed. Full migration/visual/audio/shutdown equivalence
is still unproven. See [scope and evidence](../../game/ports/windows_rw/ui/specialized_feedback_native.md).


## Popup/RoleSelector feedback boundary (2026-11-09)

Popup and RoleSelector now use the injected ordinary feedback port. Native
keyboard simulated-mouse adapters use explicit portable Activate operations,
retaining original business services and default feedback/release ordering.
Actual original popup traces establish click/Enter feedback and disabled denial;
Escape stays silent. Final118-target relink plus one audited object rebuild,
three components, three same-build actual game workflows and69 selected CTests
pass. Session/Popup/RoleSelector header freshness gates report zero stale objects.
Full migration and visual/audio/shutdown equivalence remain open. See [implementation,
first failures and evidence](../../game/ports/windows_rw/ui/popup_selector_feedback_native.md).


## System overlay feedback (2026-11-09)

Help/Close/toolbar now publish typed feedback through the existing audio owner.
The portable ActivateToolbar operation preserves shortcut callback/feedback/raw
release order without synthetic hover input. Disabled mouse buttons deny; hidden
or disabled shortcuts stay silent. Four actual original DLL traces and expanded
component f pass. Final118-target relink, three wrapped components, three
same-build actual game workflows and69 selected CTests pass; session/overlay
header freshness reports zero stale objects.
Help precise-pixel input remains a concrete open discrepancy. See [evidence and
remaining boundaries](../../game/ports/windows_rw/ui/overlay_feedback_native.md).


## Help source-pixel input and base canvases (2026-11-09)

Help hit testing now uses original XML image states and packed PNG alpha crops.
The portable view/game service contract stays unchanged. Transparent gestures,
source target windows, mask release/reload and cancellation/reopen pixels pass
focused checks. Cancel no longer reorders four overlay documents; empty System,
Property/Equipment and Role canvases pass input to explicit overlay controls.
The retained System stage2012 failure passes after that canvas correction. Final
118-target relink, three wrapped components, five same-build actual game workflows
and69 selected CTests pass; three interface freshness gates report zero stale
objects. Whole UI/game/visual/audio/shutdown equivalence remains unproven. See [source
evidence, corrected failures and remaining scope](../../game/ports/windows_rw/ui/overlay_precise_hit_native.md).

## Source FrameWindow titlebar (Windows 4:3)

FrameWindow dragging remains presentation state. The RmlUi ControlPage reads
the source enable flags and title image dimensions, captures a title gesture,
and stores the resulting local root position with the retained page controls.
Cancel/hide/disable end capture without reverting the achieved position;
document reopen restores it. No drag event changes game actors or messages,
and no engine object is added to ControlPageView. Original public-DLL root
behavior and actual game UI input are recorded separately in the
[FrameWindow evidence](../../game/ports/windows_rw/ui/frame_window_input_native.md); resizing,
close-button semantics and complete skin equivalence remain open.
