# 章节角色阶段与 librw 消费者

2026-11-07：实际 DrawChapterSceneModels 在 GOB 之后复用原版角色阶段，
按 Player -> NPC -> Monster 分派。上层接口只使用标准 C++ 回调与逻辑相机身份，
实际 GPU 类型留在 RenderBackend 中；UI 层保持独立。

## 原版证据与共享代码

规范 I:/Games/original/PAL4.exe 的 SHA256 为
9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3。
实时 IDA519C50 的完整 251 字节与其一致。519CB5..519CDB 的三个连续角色阶段
提取为 GameWorldFrameProcessor::ProcessCharacterModels，完整 PC Process
也调用同一函数。既有完整帧、提前 Player/NPC 更新与 RenderWorld 失败门控
合同继续检查原有全部调用和参数顺序。

RenderChapterCharacters 将三个必需的实际集合服务接到这个公共游戏分派。
调用内角色值只用于检查服务分派身份；不分配管理器或构造另一套对象内存。
其职责限于三个连续角色阶段，完整原版还有 Pet、PalObject、ArenaSkill、
场景队列及更新阶段，后续仍须由各实际 owner 接入。

## 实际章节调用

DrawChapterSceneModels 使用真实玩家姿态和 NPC/距离材质；怪物阶段构造
MonsterSceneRenderServices，并通过 MonsterSceneRuntime::Render 遍历其实际
actor group，再调用共享 BaseObjectActivity、资源、动画和 CollisionActor。
视锥使用当前 librw 相机，绘制使用同一设备的实例，模拟时钟不在此推进。

非空集合要求同一个场景的 actor、图形和当前设备。
不满足条件时在选择目标/开始 GPU 帧前拒绝。明确验证为空的集合可跳过绘制。
渲染侧 CollisionActor 回调属于实际 actor，复用共享 BaseObjectCallbackData 和
actor 自有路径存储，不再要求 ChapterHost 提供外部路由，也不把原生指针截为身份。
这替代此前独立回调 owner 的组合边界及其清理测试；场景碰撞事件/接战是另一组
服务，仍须完整绑定。monster_draws/monster_triangles 表示实际观察到的提交，
Android 状态报告包含这些计数。

## 验证与边界

纯 CPU 合同检查原版完整调用轨迹、独立角色阶段、相机身份、三个完整服务和
异常短路。M01/M02 原 CPK GPU 合同另通过同一角色阶段执行整组 runtime.Render，
明确只激活选中的一个实例，并使用拟合相机；图像必须与同一实例的已验证
单独绘制逐字节相同，角色遍历不改变动画时钟。该受控活动选择不代表真实入洞。

实际 ChapterHost 图形合同检查未验证空集合和缺失非空 owner 在目标选择前拒绝；
此前阶段最终源码的 23 项 SDL 回归、HOST 角色分派/怪物/阴影测试、Linux 菜单和
新游戏烟测通过。20 张怪物回归图、32 张阴影图及 M01/M02 整组角色阶段的
受控绘制均与既有基线逐字节一致。

实际 Android API35 x86_64 从菜单进入 Q01/N01 首句对白；HOME 后返回验证
同 PID、新 EGL generation、暂停游戏状态和画面不变，再单步验证真实重建
渲染器。gl_error=0，scene_samples=0，空怪物计数为 0。APK 安装读回哈希一致，
不包含原游戏资产或 Windows 二进制。ARM64 受影响模块编译和 7 个 Switch
源文件语法检查通过，未生成应用 ELF/NRO。Q01 原版并排及绝对 RGB 差异图
保存在证据目录，RGB MAE 仍为 1.6097159722222223/255，非完整视觉验收。

非空 ChapterHost 的创建者、场景碰撞/交互/Combat 服务仍未完成，
ValidateArenaGameplaySupport 门禁保留。不能凭绘制入口接通声明 M01 或第一章通过。
原版视觉对照继续附并排图和绝对 RGB 差异图，不以旧 GLES 图像代替原 EXE。

证据目录：H:/PAL4/artifacts/librw-chapter-characters-20261107/。
后续 actor 自有渲染回调证据：H:/PAL4/artifacts/librw-monster-callbacks-20261107/。
Apple 验证由用户延期；本轮只允许 Switch 配置/语法检查，不生成 NRO。

## 渲染回调归属复核（2026-11-07 后续）

原版 444320 写 +608 的路径身份；444330 写 +60C/+630 的端点、Y+0.3 和
DCF01414 颜色；7E1840 仅 RET。实时 IDA 的三个完整函数字节分别为 15/96/1，
均与规范 PAL4.exe 一致。MonsterSceneActor 的实际渲染 Runtime 现在直接
消费这些回调，路径节点从其自有 ObjectMemory 读取，写回同一真实 manager。
复用既有 BaseObjectCallbackData，不引入第二套位置/路径算法。图形服务接口
删除 Output/Path/Move，ChapterHost 删除未被创建的外部路由字段和对应清理。

独立原版指令探针已整理到 tools/base_object_callback_probe。Win32 执行原指令，
仅重定位两处常量地址，1024 组完整记录与共享实现逐字一致；Linux64 消费同一
原版结果也逐字一致。这是探针 FPU 环境下的函数对照，不是整个游戏状态等价。
M01/M02 真实 actor GPU 测试另检查路径位门控、同一 actor 的端点/Y/颜色写回、
未知 Output token 拒绝、异常后释放渲染 lease，以及回调前后模型图像完全不变。
场景组合合同、23 项 SDL 图形回归、Linux 菜单/新游戏、ARM64 模块编译和
7 个 Switch 源语法检查通过；非空玩法 owner 与碰撞事件/Combat 门禁仍保留。
