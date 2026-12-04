# 2026-11-12 移植源码检查点（WIP，未验收）

本次保存 `codex/android-chapter1` 工作树累计的共享运行时、librw、
Android/Switch/SDL 接线、原版观察工具和合同测试。它是可继续开发的源码检查点，
不是第一章完成声明，也不代表满足 README 的原版对照合并门槛。
用户要求暂停主线推进，先整理和提交；本轮不推进游戏、不发布新包。

## 已部署版本与源码边界

Switch 最近部署的是 0.3.20。其后加入的以下改动尚不能算作真机修复通过：

- 存档卡片接回原版 NumberedListItem 渲染链、原始存档头、缩略图与确认流程。
- 战斗音乐事件 owner、探索 HUD 离场通知和回场状态读取。
- 战斗队列、HP、ATB、动作和手部/武器矩阵只读诊断。
- 场景 H_082 的 CameraObject 工厂接线，以及手部挂件在 BeginFrame 前同步和销毁顺序修正。
- 共享 CombatCallbackSlot、指针几何和 UI 借用接口，为 Android 真正的战斗宿主做准备。

Android JNI 尚未完整接入战斗 factory/bootstrap、触摸、音频及 EGL 生命周期。
Switch 用户反馈的存档 UI、战斗姿势/武器、怪物攻击表现、结算 UI 和魁召退出，
仍需逐项以原版为基线复测。场景环境音暂停尚未证明完成。
手部动画左侧矩阵仍有最大 4 ULP 差异；不得放宽严格数值门槛。
CameraObject 覆盖后 CPU billboard/距离消费者仍需检查。

## 验证记录

本轮完成以下检查（Ubuntu HOST/EGL，O2，最多 3 个并行编译任务）：

- CMake 配置生成通过。
- `pal4_script_stack_host_contract` 编译和运行通过：嵌套上下文、等待、操作令牌、共享模块、取消和生命周期。
- `pal4_script_immediate_host_contract` 编译和运行通过：IMM 步进、等待、上下文隔离和指令预算。
- `chapter_main_menu_ui.cpp` 连同新增存档卡片适配器编译通过。
- `test_read_pal4_combat_pose.py` 的 3 项只读观察器测试通过。
- SDL 战斗输入适配器的两个基类成员原先同名导致编译歧义；将平台实际拥有的成员改名为 `sdl_pointer_`，受影响源文件重新编译通过。
- 暂存内容 `git diff --cached --check` 通过；未纳入游戏资源包或构建二进制。

完整 SDL 宿主/战斗合同的依赖构建已主动收窄，不记录为完整链接通过。
本轮未启动原版游戏、模拟器或 Switch；编译和局部合同通过不等于原版等价。
清理记录、独立构建目录和日志保存在仓库外：
`H:/PAL4/artifacts/code-checkpoint-20261112/`。
运行生成的根目录杂项已可恢复地移出；独立 `plane-war/` 项目不属于本次提交。

后续恢复主线时，先处理尚未验证的新增接线，再从真实新游戏/存档继续；
不要把历史单段通过、诊断驱动超时或仅主机测试当作第一章和 Switch 验收。
