# 从 PAL4Mods 到 VK：44 个作品的需求与验收矩阵

后续专项：[北风7P 13 项试移植结果](../../tools/mods/ports/README.md) · [P4 四项机制与跨端复验](../../tools/mods/ports/P4.md)。下文保留全作者目录核查的原始口径；专项区分源码对照、签包、解释器、真实 PC 场景和 Android 原生宿主验证。

[实施手册](VK-MOD系统实施手册.md) · [运行契约与编辑器](VK-MOD运行契约与编辑器.md) · [可复查的目录快照](VK-MOD目录核对快照.json)

**2026-12-26 03:33（UTC+8）元数据核查，未运行这些 MOD。** [总目录](https://gitee.com/betesla/pal4_inject/raw/mod-catalog/catalog-v3.json) 直接条目为 0，沿 6 个作者源找到 **44 个不同 ID**。逐条读取 44 份更新源、[8 组冲突](https://gitee.com/betesla/pal4_inject/raw/mod-catalog/conflicts.json)与[3 份整合包](https://gitee.com/betesla/pal4_inject/raw/mod-catalog/packs.json)。44 个更新源的 ID 和作者公钥文本与各自登记一致，43 个版本与字节数同时一致。未对发行包签名、内容或可玩性背书。

这里核对的是**公开条目表达的创作需求**。不是移植清单，不含未上架、本机私装或已撤下作品；不会从 44 个简介推断全部内部行为。补充对照 PAL4Mods v0.3.32 文档（检出 `f3548a5` 的 `docs/mod_host.md`、`mod_author_guide.md`、`mod_cli.md`）、北风 7P 的 `host-v2` 源码说明及发行记录。前者说明管理器功能，后者帮助构造反例；版本以本次公开快照为准。

## 先处理四个容易漏掉的差异

| 编号 | 核对结果 | 新系统怎么处理 |
| --- | --- | --- |
| D01 | [随身商店目录](https://gitee.com/aitherbunny/pal4-mod-catalog/raw/main/v2/author-catalog.json) 是 0.1.24 / 217,309 B，[更新源](https://gitee.com/aitherbunny/pal4-pocket-shop/raw/master/update-key-v2.json) 是 0.1.25 / 218,153 B；再次读取仍不同。后者还提到图谱货架。 | 同时显示目录与候选版本。以锁定版本、来源和验证过的包为准；不要把新包伪装为旧版本，也不要漏掉图谱和剧情条件。 |
| D02 | 目录显式稳定 15、开发 6、实验 4、未填 19。平行时空标题及发布说明写明实验性，目录没有该字段。 | 可变状态只从作者目录取，缺失必须可见，不推断为稳定。展示作者风险说明，保留未标记与实验的区别；状态变更不重打包。 |
| D03 | 冲突组 `widescreen-dream-trial` 实际列的是两套过场，登记表也没列全部按键与能力争用。 | 只按实际成员与所占能力判断，组名不作为规则。安装前和切换配置时均计算；动态绑定也要检查。 |
| D04 | 4K 条目超过 8 GiB，900P 超过 2 GiB；移动端、主机与桌面的存储和解码能力不同。 | 64 位计数、预检下载/临时/展开空间与单文件限制，分块校验、断点恢复、流式读取；不支持的目标提供低档或明确拒绝。不能让 MOD 作者重新编译逻辑。 |

## 按作者逐项验收

主验收阶段见实施手册。路线是设计建议而非现成功能：**包 34** 项以通用内容、TS、Wasm 或 Shader 表达；**设备 6** 项还需可选的宿主服务或设备能力；**宿主 4** 项主要验证底层行为，必要时用定制引擎。归类按首要风险互斥计数，不代表其余项无设备依赖。每行当前均为「已映射，待实现与实测」。

每项应分别记录：无扩展基准 → 仅该扩展 → 同类组合 → 停用后从新进程读取 → 再启用。以**实际调用、画面、状态差异与恢复**判定，不能只看安装勾选。设备缺失时记「未测」；声明不支持时另验拒绝原因。

### [北风7P](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/author-catalog.json) · 13 项

| 编号 | 作品 · 目录版本与更新源 | 主验收 | 验证动作与通过条件 |
| --- | --- | --- | --- |
| M01 | 脚本修正 · [1.3.2](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/pal4plus.cs_scripts/update.json)<br>`pal4plus.cs_scripts` | S4 · 包 | 按模块与函数或剧情节点挂补丁；核对第四章脚本 `M19.cs / func2001` 的虚凉对手（不是案例 M19），另一包改不同节点可共存；旧基线漂移报冲突，不用整文件覆盖。 |
| M02 | 对白音量 · [1.3.0](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/pal4plus.dialogue_volume/update.json)<br>`pal4plus.dialogue_volume` | S5 · 包 | 独立对白总线；播到一半调倍率立即听到变化，音乐和手动静音值不变。 |
| M03 | SDL 手柄 · [1.3.0](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/pal4plus.gamepad/update.json)<br>`pal4plus.gamepad` | S5 · 包 | 移动阈值、右摇杆俯仰、战斗导航、鼠标接管和热插拔；切模式无卡键，极限仰角不翻转。 |
| M04 | 画质与抗锯齿 · [1.4.0](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/pal4plus.graphics/update.json)<br>`pal4plus.graphics` | S6 · 设备 | 按颜色与深度共同支持的采样档选择 MSAA，分开测 AF、视频缩放、VR 采样让权；截图与存档缩略图不能变黑。 |
| M05 | 第三人称 VR · [1.3.0](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/pal4plus.steamvr/update.json)<br>`pal4plus.steamvr` | S6 · 设备 | 头显姿态、双眼视图、独立屏幕合成；探索转战斗、过场与菜单走大屏，摘下或断开后可恢复。无 XR 宿主时不伪称立体可用。 |
| M06 | 宽屏与 HUD · [1.3.4](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/pal4plus.widescreen/update.json)<br>`pal4plus.widescreen` | S5 · 包 | 分别配置场景、HUD、飘字、小地图与教程遮罩；从 4:3 换到 16:9，遮罩覆盖全屏，按钮命中和文字仍对齐。 |
| M07 | 帐里人 · [0.1.6](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/beifeng7p.dream_trial/update.json)<br>`beifeng7p.dream_trial` | S4 · 包 | 以剧情事件在酒关和财关间插入私有地图、台词、配音与独战。败退、重试、跳过、缺包都能还队；胜利只交还一次。 |
| M08 | 御剑飞行 · [1.0.1](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/beifeng7p.swordflight/update.json)<br>`beifeng7p.swordflight` | S5 · 包 | 地图选点和到达仍归基础包；实时三维旅程用 VK 子场景与预热缓存替代旧外置程序。测冷缓存、跳过与进度 100200 前往神农洞，到达脚本只触发一次。 |
| M09 | 花间宴 · [1.2.9](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/beifeng7p.dance_stage/update.json)<br>`beifeng7p.dance_stage` | S5 · 包 | 用演出时间线驱动角色进退、服装和机位；五段节目与 160 套造型按需加载。中断续播、余额不足、退出和依赖合包升级均不重复扣费。 |
| M10 | 第一人称 · [0.4.9](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/beifeng7p.first_person/update.json)<br>`beifeng7p.first_person` | S5 · 包 | 按骨骼选眼位和局部隐藏部件；探索、剧情、回忆、受击、菜单间可让出镜头再恢复。观察者不改变领队、碰撞或攻击目标。 |
| M11 | 平行时空 · [0.4.0](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/beifeng7p.parallel/update.json)<br>`beifeng7p.parallel` | S5 · 设备 | 默认离线；房主明确选含自己 2–8 人，版本协商、邀请码、同场虚影和中文聊天分离。转场、剧情与断连不串档，不让聊天键驱动角色。详见 X06。 |
| M12 | 霁月流萤 · [0.1.32](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/beifeng7p.lm107_tripo/update.json)<br>`beifeng7p.lm107_tripo` | S5 · 包 | 将 106、107、独立剧情模型及阴影、骨骼、动作作为同一组。检查 90 段动作映射，实机抽日常、战斗、剧情；缺一项整组回退。另测骨骼姿势与蒙皮变形在双眼、多通道绘制时不重复积分。 |
| M13 | 重开无声修复 · [1.0.0](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/beifeng7p.audio_focus/update.json)<br>`beifeng7p.audio_focus` | S5 · 宿主 | 区分持久音量、手动静音与瞬时失焦状态；重复失焦、后台退出再启动，临时音量不落盘。 |

### [道安澜](https://gitee.com/asdsay/pal4_mods_by_dodge/raw/master/author-catalog.json) · 4 项

| 编号 | 作品 · 目录版本与更新源 | 主验收 | 验证动作与通过条件 |
| --- | --- | --- | --- |
| M14 | 对白加速 · [1.0.1](https://gitee.com/asdsay/pal4_dialogue_speed/raw/master/feed.json)<br>`daoanlan.dialogue_speed` | S5 · 包 | 独立文字显现时钟，约四倍不改变配音速度、剧情事件或跳过按键。切回原速且多语言排版不截字。 |
| M15 | 支线配音 · [1.1.0](https://cnb.cool/pal4_inject/pal4_sidequest_dub/-/git/raw/main/update.json)<br>`daoanlan.sidequest_voice_zh` | S5 · 包 | 按任务、说话人、语言和台词键查找；无语音号时才走规范化文本后备。核对 8 段支线的 792 句映射，重名台词不抢主线语音。 |
| M16 | 900P 过场 · [0.1.0](https://cnb.cool/pal4_inject/pal4_900Pvideos_mod/-/git/raw/main/update.json)<br>`daoanlan.900pvideos` | S5 · 设备 | 14 段 Bink 替换按逻辑片段匹配，4:3 和宽幅保全画面；依赖的是适配能力，不写死某一个画质包；落空回原片。 |
| M17 | 4K 过场 · [0.1.0](https://cnb.cool/pal4_inject/pal4_4Kvideos_mod/-/git/raw/main/update.json)<br>`daoanlan.mp4pilot` | S5 · 设备 | 14 段 HEVC/AAC 流式读，校验硬解或软件路径、音画同步、跳过和结尾。8,777,826,973 字节条目要覆盖大文件、断点、空间和单文件上限。 |

### [Aither](https://gitee.com/aitherbunny/pal4-mod-catalog/raw/main/v2/author-catalog.json) · 20 项

| 编号 | 作品 · 目录版本与更新源 | 主验收 | 验证动作与通过条件 |
| --- | --- | --- | --- |
| M18 | 高清宽屏重制 · [2.0.13](https://gitee.com/aitherbunny/pal4-aither-widescreen-hd/raw/master/update-key-v2.json)<br>`aither.widescreen_hd_redrawn` | S5 · 包 | 可整套替换布局和贴图；分辨率不足提示，测试战斗结算卡、升级提示、四人阵容及额外卡片不被裁切。 |
| M19 | 宽屏重制 · [0.2.29](https://gitee.com/aitherbunny/pal4-aither-widescreen/raw/main/update-key-v2.json)<br>`aither.widescreen` | S5 · 包 | 支持局部布局和边缘贴图重绘，检查跳跃箭头与 UI 点击坐标；切到高清版后只启用一个布局提供者。 |
| M20 | 字体与高清化 · [0.1.28](https://gitee.com/aitherbunny/pal4-dialogue-font/raw/main/update-key-v2.json)<br>`aither.dialogue_font` | S5 · 包 | 对白、普通和粗体字体分别选资源；字形栅格倍率不改变逻辑字号。字体缺失、换设备或缺字使用后备，不带绝对路径。 |
| M21 | 内存优化 · [0.3.4](https://gitee.com/aitherbunny/pal4-memory-pool/raw/main/update-key-v2.json)<br>`aither.memory_pool` | S7 · 宿主 | 按包统计峰值、切图回收与资源引用；连续进入高清场景观察常驻量。分配器改革走定制引擎，不复刻 RW 地址空间补丁。 |
| M22 | 拖动镜头 · [0.5.16](https://gitee.com/aitherbunny/pal4-camera-drag/raw/master/update-key-v2.json)<br>`aither.camera_drag` | S5 · 包 | 右拖、横移、滚轮和复位按上下文分派；按住右键再前进立即按镜头方向移动，退出模式恢复原控制。 |
| M23 | 仙灵重置 · [0.1.12](https://gitee.com/aitherbunny/pal4-magic-reset/raw/main/update-key-v2.json)<br>`aither.magic_reset` | S5 · 包 | 按战斗外条件做一次点数重分配；与另一难度规则同时启用时总额守恒，撤掉扩展后基础点数无变化。 |
| M24 | 渲染距离 · [0.2.3](https://gitee.com/aitherbunny/pal4-render-distance/raw/main/update-key-v2.json)<br>`aither.render_distance` | S6 · 包 | 区分 NPC、植被的加载距离、剔除和细节层级，远处可见不激活远端剧情；资源紧张时按声明降低可选档。 |
| M25 | 随身商店 · [0.1.24](https://gitee.com/aitherbunny/pal4-pocket-shop/raw/master/update-key-v2.json)<br>`aither.pocket_shop` | S4 · 包 | 区分剧情解锁与全货模式；按命名空间合并外部物品及图谱，重名报来源。购买与扣款同层，供应包缺失不生成空物品。核对 D01。 |
| M26 | 城镇换领队 · [0.2.8](https://gitee.com/aitherbunny/pal4-town-leader/raw/master/update-key-v2.json)<br>`aither.town_leader` | S5 · 包 | 角色控制、队伍次序与任务触发角色解耦；从菜单和快捷键切换，主支线仍能触发，剧情强制接管后恢复合法领队。 |
| M27 | 剧情跳过 · [0.1.29](https://gitee.com/aitherbunny/pal4-story-skip/raw/main/update-key-v2.json)<br>`aither.story_skip` | S4 · 包 | 短按确认；计算必需剧情终态，清除镜头、语音和等待。取消不变，确认后奖励与事件各一次。 |
| M28 | 剧情快进 · [0.1.8](https://gitee.com/aitherbunny/pal4-story-fast-forward/raw/main/update-key-v2.json)<br>`aither.story_fast_forward` | S4 · 包 | 长按加速、松开恢复；不重复触发短按跳过，不把墙钟、网络和音频设备时钟一并加速。 |
| M29 | 战斗跳过 · [0.1.5](https://gitee.com/aitherbunny/pal4-battle-skip/raw/main/update-key-v2.json)<br>`aither.battle_skip` | S5 · 包 | 提供可见的测试/辅助入口，按原版四等规则走一次合法结算；MOD 自发奖励另存，跳过不得重复掉落或推进两次。 |
| M30 | 跳过跑图 · [0.3.60](https://gitee.com/aitherbunny/pal4-fox-waypoints/raw/main/update-key-v2.json)<br>`aither.fox_waypoints` | S4 · 包 | 依据任务前置显示可到达的主支线节点，缺机关条件要提示。开发强跳使用私有检查点，不在玩家档补写机关状态。 |
| M31 | 敌方状态栏 · [0.1.18](https://gitee.com/aitherbunny/pal4-enemy-hud/raw/main/update.json)<br>`aither.enemy_hud` | S5 · 包 | 订阅真实参战者和增减益快照，可分别开关血条和详情；敌方增援、离场、隐藏 UI 时不残留。 |
| M32 | 闪屏修复 · [1.0.2](https://gitee.com/aitherbunny/pal4-flicker-fix/raw/main/update.json)<br>`aither.flicker_fix` | S6 · 宿主 | 核对切图和主循环呈现时序、首帧就绪及失败帧丢弃；逐帧验无空白，不靠额外画一次游戏逻辑掩盖问题。 |
| M33 | 存档点恢复 · [0.1.0](https://gitee.com/aitherbunny/pal4-mod-catalog/raw/main/save-rest/update.json)<br>`aither.save_rest` | S4 · 包 | 交互前置恢复精与神，开窗后取消仍保留本层效果；关窗不再恢复，读档不重复，未启用时不写主档。 |
| M34 | 隐藏界面 · [0.2.3](https://gitee.com/aitherbunny/pal4-mod-catalog/raw/main/hide-ui/update.json)<br>`aither.hide_ui` | S5 · 包 | 按层控制并恢复，避免透明按钮拦截；保留必要恢复操作，录制与四人切换抢 F10 时能改绑。 |
| M35 | 暂停与逐帧 · [0.1.2](https://gitee.com/aitherbunny/pal4-mod-catalog/raw/main/frame-pause/update.json)<br>`aither.frame_pause` | S3 · 包 | 暂停模拟仍可调试与渲染，步进一次只走一个模拟刻；网络不超时、音频策略可解释，释放后不追赶积压帧。 |
| M36 | 截图格式 · [0.1.2](https://gitee.com/aitherbunny/pal4-mod-catalog/raw/main/screenshot/update.json)<br>`aither.screenshot` | S5 · 设备 | 选择含 HUD 或纯场景的最终帧；PNG、JPG、BMP 走宿主导出，连拍不覆盖，拒绝写入时报告原因，F8 可重绑。 |
| M37 | 回忆彩色 · [0.1.1](https://gitee.com/aitherbunny/pal4-mod-catalog/raw/main/color-memory/update.json)<br>`aither.color_memory` | S6 · 包 | 按场景和事件选择是否应用 OldTV 效果。两段回忆与其他复用此效果的场景分别对照，撤销后恢复基准。 |

### [ShiZi-OuO](https://gitee.com/ShiZi_OuO/pal4-mods/raw/main/author-catalog.json) · 3 项

| 编号 | 作品 · 目录版本与更新源 | 主验收 | 验证动作与通过条件 |
| --- | --- | --- | --- |
| M38 | 战斗倍速 · [2.0.2](https://gitee.com/ShiZi_OuO/pal4-mods/raw/main/feeds/shizi.combat_speed/update.json)<br>`shizi.combat_speed` | S5 · 包 | 战斗域切换 1、1.5、2、3 倍，键盘、手柄与设置面板使用同一数值；不加速菜单、系统时钟，配合四人阵容检查行动次数。 |
| M39 | 四人出战 · [2.0.2](https://gitee.com/ShiZi_OuO/pal4-mods/raw/main/feeds/shizi.four_party/update.json)<br>`shizi.four_party` | S5 · 包 | 三四人切换牵涉站位、选敌、增减益、行动条、结算和手柄焦点。正在执行动作时推迟切换，不只修改人数校验。另测手柄 Y 的防御与切阵容占用。 |
| M40 | 仙三式战斗重制 · [1.2.4](https://gitee.com/ShiZi_OuO/pal4-mods/raw/main/feeds/shizi.pal3_battle_demo/update.json)<br>`shizi.pal3_battle_demo` | S5 · 包 | 更换战斗提供者，含行动条、换位、合击、融合仙术和连携。与独立四人模块去重，第三方可新增连携，结束时只交还一次结果。 |

### [谛听](https://gitee.com/jajahaha/diting-pal4-mods/raw/main/author-catalog.json) · 1 项

| 编号 | 作品 · 目录版本与更新源 | 主验收 | 验证动作与通过条件 |
| --- | --- | --- | --- |
| M41 | 点击走位 · [2.0.0](https://gitee.com/jajahaha/diting-pal4-mods/raw/main/feeds/walktools.click_move/update.json)<br>`walktools.click_move` | S5 · 包 | 由屏幕点反投影到导航面，绕开空气墙，验证中心落点、断路、连续点选和对白打断；不占用右键。 |

### [懷●尐┡蔢](https://cnb.cool/pal4_inject/pal4-no-minimize/-/git/raw/main/author-catalog.json) · 3 项

| 编号 | 作品 · 目录版本与更新源 | 主验收 | 验证动作与通过条件 |
| --- | --- | --- | --- |
| M42 | 方向镜头跟随 · [0.8.1](https://cnb.cool/pal4_inject/pal4-cam-follow/-/git/raw/main/feeds/dbqw.cam_follow/update.json)<br>`dbqw.cam_follow` | S5 · 包 | 区分左键单击转身、按住前进、拖动视角；键盘、右键、聊天或剧情接管后正确让权，松开不残走。 |
| M43 | 后台不最小化 · [1.0.1](https://cnb.cool/pal4_inject/pal4-no-minimize/-/git/raw/main/feeds/dbqw.no_minimize/update.json)<br>`dbqw.no_minimize` | S5 · 宿主 | 区分失焦、系统挂起和玩家主动最小化。只对支持的窗口策略生效；切后台不误改音量，不覆盖设备生命周期。 |
| M44 | NPC 配音 · [1.0.9](https://cnb.cool/pal4_inject/pal4-voice-embed/-/git/raw/main/feeds/dbqw.voice_embed/update.json)<br>`dbqw.voice_embed` | S5 · 包 | 按 NPC、场景、台词实例匹配补录；1860 段与支线和主线分开。重复派发不重播，催字不掐音，真正离场或取消时释放。 |

## 八组已登记冲突

| 原登记 ID | 案例 | 新机制的判定与反例 |
| --- | --- | --- |
| widescreen | M06/M18/M19 | 同一布局根只允许一个提供者；可独立的字体、遮罩补丁继续生效。切换后热区随布局更新。 |
| four-party | M39/M40 | 只选一个阵容管理者；重制已含四人时去掉重复项，不把倍速和敌方信息栏一起禁掉。 |
| widescreen-dream-trial | M16/M17 | 按影片键选择可解码版本；缺一段只回退该段，与剧情和宽屏布局无关。 |
| mouse-action-1 | M41/M10 | 自由视角锁指针时不把转向误判成点击走位；释放指针后允许地面选点。 |
| mouse-action-2 | M42/M10 | 同一时段只有一个相机姿态写入者，支持切模式，退出恢复前一状态。 |
| mouse-action-3 | M22/M10 | 右拖与第一人称按上下文拆开；不能拆开就选控制者，禁止一帧转两次。 |
| mouse-action-4 | M41/M42 | 左键轻点转向与寻路是真冲突；预览后改绑或二选一，不能同时行动。 |
| mouse-action-5 | M22/M42 | 左键长按跟随时右键接管，先取消前一手势；失焦、松开、恢复后不残留捕获。 |

## 整合包不是单项测试之和

三组都是推荐顺序。这里的编号来自快照，原顺序保留在 JSON；不推断它们是完整依赖锁。八组登记与三套推荐列表交叉比对均没有命中同组两个成员，这**不代表组合已通过**。

| 配置 | 条目 | 组合验收 |
| --- | --- | --- |
| 初入仙四 · 4（`aither.classic`） | M18、M20、M21、M24 | 高清 UI + 字体 + 距离下连续切图，检查资源峰值、字形、点击范围和恢复。 |
| 故地重游 · 14（`aither.replay`） | M18、M20、M21、M24、M22、M23、M25、M26、M27、M28、M31、M39、M14、M15 | 换领队进支线，长按快进和短按跳过，四人进战，战后查奖励、语音和商店资格。 |
| Aither喜欢的大礼包 · 15（`aither.favorites`） | M18、M20、M21、M24、M22、M23、M25、M26、M27、M28、M29、M30、M31、M39、M14 | 从剧情定位到跳过战斗，验证依赖、机关状态、掉落与控制权。若缺前置，拒绝或仅进入私有测试分支。 |

## 从功能交叉推导的新用例

下面是待验证风险，不是对 RW 版故障的断言。既要测解决后的组合，也要测无法组合时能否只停掉必要部分。

| 编号 | 同时启用 | 必须验证 |
| --- | --- | --- |
| X01 | M36 + M38；M34 + M39；M03 + M39 | F8 截图/倍速、F10 隐藏/切阵容、手柄 Y 防御/切阵容。列出现有占用者，按上下文重绑；不可改变的冲突让玩家选择。 |
| X02 | M27 + M28 + M29 + M08 | Esc 短按、长按、战斗、飞行和菜单不能穿透；一次操作只有一个消费者，场景变化时取消未完成手势。 |
| X03 | M02 + M13 + M14 + M15 + M44 | 主线原声、支线、NPC 三路按语句仲裁；失焦后催字、快速翻页、重复派发、切后台退出，不错播不改持久音量。 |
| X04 | M01 + M07 + M09 | 一个修正函数，一个插入支线，一个引入演出资源。更新基线后显示哪个节点仍命中；不静默用旧文件抹掉另一修复。 |
| X05 | M05 + M10 + M04 + M06 | 头部姿态、角色眼位、桌面输出与立体采样分权；不支持的相机组合明确互斥，菜单、过场和截图仍工作。 |
| X06 | M11 + M10 + M42 | 相机、远端角色、标签与聊天独立；协议不符拒绝；断网重连，不同步主档。先测同机，再测真实独立出口。旧版八人说明包括测试客户端，不能算八台实机通过。 |
| X07 | M25 + 外部图谱/材料包 + M23 | 在商店购买跨包物品再用于合成；供应包停用时关联交易整体封存，重装不重复扣款或复制物品。 |
| X08 | M38 + M39 + M31 + M18 | 倍速中第四人进退场、增援、结算和焦点切换，屏幕布局、真实队列与行动条一致。 |
| X09 | M35 + M09 + M11 + M36 | 暂停只冻结约定的时钟；步进一帧、拍照、续播，不让网络心跳和界面一起冻结。 |
| X10 | M12 + M10 + M06 + M33 | 眼位、动作、剧情模型、缩略图与读档恢复联测。无服装包的设备不应去加载已缺失的模型。 |
| X11 | M16 + M17 + M04 | 开始播放、时间跳跃、音频设备变化、影片结束与强制跳过；画面比例不变，完成回调只到一次。 |
| X12 | M08 + M26 + M30 | 自定义领队走剧情航线，检查传送目的地与抵达脚本；定位工具不能绕过必须完成的机关或二次到达。 |

## 如何核对下一次目录

1. 从总目录的直接条目和作者表同时开始。按作者取公开清单，保留失败源、抓取时间和原始响应摘要；不要把无法连接解释为作者下架。
2. 按作者身份和规范化 ID 检查重名、前缀与来源。逐个查更新元数据的 ID、版本、声明大小与作者公钥。**元数据一致不等于包已验证**。快照的 `sha256` 和 `feed_sha256` 是 JSON 响应摘要，不是发行物摘要。
3. 检查冲突组、推荐列表的引用以及说明中没有结构化的前置、互斥、键位、设备与版本要求。每个新 ID 增加新编号；旧编号不复用，下架时记录最后观察版本。新增需求先找通用接口，再决定是否需要新增宿主能力。
4. 记录每行的阶段、所需设备、验证结果、失败证据和复测版本。**没有矩阵行的作品、没有可复现实例的能力、没有实测的设备都不得标为已通过。** 当前已完成逐项映射，不代表未来目录、私有作品或每个隐藏分支均无遗漏。
