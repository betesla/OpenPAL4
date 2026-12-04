# Machine 默认动画的真实场景所有权

2026-11-09 实际场景接线：type5 改用规范 typed Machine 存储，已组合现有播放器、
共享任务所有者与 Interact/Advance/可见性入口。Linux/Android 六案例、2,100条
姿态/帧记录逐字节一致；librw 活动开箱/奖励提示等待中的三次 Engine 交接，
图像及 CPU/资源状态与连续运行一致。默认 ChapterHost 已绑定实际背包、角色装备、
提示/音频与会话事件记录；尚未持久化事件集合，不代表第一章或原版整帧通过。
见 [SCENE_MACHINE_TASKS.md](SCENE_MACHINE_TASKS.md)。

2026-11-09 任务组合后续：MachineTaskOwner 已复用共享构建/触发/库存条件核心，
拥有实际 typed task image，并组合真实动作、奖励和已有提示生命周期。
Linux/Android 的 21 案例、1,438 条逐帧记录逐字节一致；实际 SceneObjects
交互入口及章节事件/图形生命周期仍待接入。见
[MACHINE_TASK_OWNER.md](MACHINE_TASK_OWNER.md)。

2026-11-09 后续组件：共享任务分派和 MachineFrame 已有独立验证；奖励和动作
适配器分别复用 GetItemTask、ActionTaskObject 与实际背包/播放器。动作组件在
Linux/Android 的三个原宝箱上共 18 案例/4,320 帧逐字节一致。以下 2026-11-08
记录保留其当时边界；实际 SceneObjects 触发/任务工厂/生命周期仍未完成，不能
把新组件通过当作完整宝箱交互。见 [MACHINE_REWARDS.md](MACHINE_REWARDS.md)
及 [MACHINE_ACTIONS.md](MACHINE_ACTIONS.md)。

2026-11-08。接续 [全局 Frame 检查点](RENDER_FRAME_RUNTIME_STATE.md)。本轮把 type5
Machine 的默认播放器交给正式 SceneObjects 所有；并未将 Machine 任务、奖励或
完整 GameHost 图形恢复宣称为完成。UI 未迁移。

## 行为与复用

SceneObjects 在读原始 TAB/选择默认 ANM 之前先向当前实际资源工厂取得绑定；
与 Action 共用已有读取/ActorPlayback 路径，保留 TAB 原顺序和原始资源名。
Machine 使用原先 PC GobMachine::InitializeSceneAndConfig 的加载尾部：先设暂停
为 1，再设重播为 0。这两次原有调用抽为 GobMachine::FinalizeLoadedAnimation，
PC 原调用者和 portable 适配器共同消费；没有再写一套暂停/循环规则。

Machine 的原始 AMF/ANM、时钟与缓存姿态现在由同一个 SceneObjects/ActorPlayback
持有；SampleFrames、碰撞消费者和图形退休/恢复读取该实际播放器。资源工厂会
把 native consumer 交给该对象，首次 Select 前已存在。缺少 TAB/default clip
明确失败，不用任意 bind pose 代替已声明的原始默认动画。

验证探针原先在工厂内临时创建的外部 Machine 播放器已删除，也不再提前直接
SetOriginalPose 来替代真实首次选择。交接时 SceneObjects 自身负责解绑/恢复
Machine 播放器；与 Action 一样保留原对象地址、时钟、消息和碰撞注册。
未协调借用的负向测试改用真正未借用动画的静态资源，保留失败前不部分退休的
原有门槛，不能再向已独占动画的 Machine 强行借第二个消费者。

Machine 任务调度仍未组合进 SceneObjects::Advance/Interact；当前拥有并验证的是
加载后的暂停默认动画。配置任务不会被当作空列表执行，未支持的机关交互仍明确
报错。普通 GameHost 的资源工厂仍待生命周期接线，不能把本次探针工厂验证当作
应用已全面使用 native animation consumers。

## 原始资产盘点

新增 machine_asset_inventory CPU 工具，通过正式 C++ PackageReader、原 database.cpk
场景目录和 ReadSceneGobs 读取实际配置。CPK 的文件名表仅保存 basename，不能把
ListFiles 返回的 GameObjs.gob 直接当作完整路径；工具使用真实数据库路径。
输出只用于诊断，包含原始属性类型/浮点字和可逆转义的原始文本字节，绝不是运行
时读取的离线缓存或脚本替代品。

本次目录中读取到 258 个实际 GOB 成员、825 个继承 Machine 的对象；另 34 个目录
路径未找到成员，逐条保留 missing，不据此宣称为空。盘点覆盖的任务类型共 21 种。
新游戏至离开青鸾峰相关的三个 Machine：

- Q01/Q01/item101：3（动作）、8、8（装备）、7（道具）。
- M01/1/item101：3、7、7。
- M01/1/item102：3、8、8。

其他地图还有移动、旋转、脚本、回滚、震动、等待与触发其他物件等任务。后续应
沿共享 GobMachine::BuildAndStartTaskRun、GomTaskContainer、ActionTaskObject、
GetItemTask 等现有核心接服务，不复制一套任务调度/触发/奖励算法。

## 后续必须满足的真实服务

1. 调用原 GobMachineTrigger/库存条件核心，保留 uses、运行标志、marker/CRC 事件
   与失败顺序；GameDataEntries 的标量条目不是机关事件账本，不能擅自塞入 CRC。
2. 用已有 GomTaskContainer/Base 执行真实任务，保持 phase2 进入后下一帧才 Tick、
   生命周期与分配顺序。Native PC 的 Finish 是空的 +C 槽；Reverse/followup 是
   独立 +10 槽，不能在任务完成时自动倒播或增加 context task。
3. 动作任务复用 ActionTaskObject，并消费本轮实际拥有的 ActorPlayback。声音和
   AMF/持有状态均须接原有实际服务，不能用完成时间覆盖/跳帧代替正常更新。
4. 奖励复用 GetItemTask 和既有文本格式函数、实际库存及现有提示/音频队列。
   PlayerEquipment::Add 对应“获得并装备”，负 player id 会提前返回；不能拿
   Add(-1,id) 当作获得装备，也不能自动给当前主角装备。现已新增 PlayerEquipment::Acquire 并与 Add 复用
   EquipmentInventory/CollectionSlotGroup 的实际获得入口，保留独立实例与序号/近期
   索引；详见 EQUIPMENT_ACQUISITION.md。Machine 奖励调用者尚待接线。
   提示等待须读取实际窗口可见性，不伪造计时结束。这里不要求迁移 UI renderer。
5. 原生工厂默认接入 GameHost 前，处理 Android 持有同一 SceneObjects 的 EGL
   退休/恢复：现有 Abandon 后再放弃 renderer 不足以释放新绑定持有的旧设备。
   还需协调章节内主角/效果/其他所有者；现物件域检查点拒绝这些尚未纳入的资源。
   不能仅凭外部主角的探针通过就打开不完整的应用恢复，也不能重建 CPU 游戏集合
   或重放首次 Select 来掩盖状态丢失。

## 验证边界

共享 PC GobMachine 核心测试、SceneObjects CPU 资源/首选动画测试及实际原 CPK 的
章节工厂/全局 Frame 交接测试是独立门槛。本轮继续对照已有原版 held 数值记录，
图像对比额外保存绝对 RGB 差异，不替换历史 117 像素基线或声称原版整帧已验收。
第一章任务/奖励、ARM64/设备与 Apple 验证状态不由本轮初始化验证推导。

证据根：H:/PAL4/artifacts/librw-original-targets-20261107/。
原始盘点：machine-asset-inventory-summary-20261108.json 与对应 jsonl。
本轮最终执行结果以 machine-animation-owner-production-audit-20261108.json 为准。


## 2026-11-08 最终执行结果

SceneObjects CPU 契约、共享 GobMachine 测试和 Linux 全量 O2/符号 j6 构建通过。
实际 Q01 Machine 默认播放器 1 个，诊断替代播放器 0 个；两个新 Engine 的全局
Frame 交接与四轮 SceneObjects 交接通过。旧缓存测试使用独立原 CPK 资源，保留
实际游戏动画消费者的独占保护，不改写它的姿态或已冻结提交。

原版 held 记录的候选、距离位值、输入/回调顺序及空间关联精确一致；未推进原进程。
GL3 回归 22/23，仍仅历史 chapter-resources 角色背部 117 像素差异，
bbox [388,295,415,332)，环境零差异。本轮对上一 native 输出均零差异。
原基线未替换，匹配姿态原版整帧验收仍开放。

Linux 静音离屏 800×600 主菜单/新游戏通过。Android x86_64 APK 构建通过，
未安装运行，ARM64 未验证。Switch 39 源文件/40 条生产编译命令语法通过，
未构建应用 ELF/NRO。用户暂无 Apple 环境，macOS/iOS 验证延期。

最终审计为证据根下 machine-animation-owner-production-audit-20261108.json；
绝对 RGB 差异图在 machine-animation-owner-images-final3-20261108/；
源码与 SHA256 清单在 machine-animation-owner-source-20261108/。
旧失败日志保留，final3 记录为修正后的最终执行。Machine 任务/奖励与默认
GameHost 工厂/完整恢复仍未接通，不由这些结果推导为已完成。
