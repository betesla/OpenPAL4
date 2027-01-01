# 导航与领队联合验收

在独立 VK 工作树根目录执行；实际签名包使用本库 assemble.py 的 build 和 profile 流程。当前已有 aither.town_leader 0.2.8，不要重新注册 interaction/leader。

1. 数据：python -B tools/mods/library/tests/navigation_check.py。可附 --original 私有输入目录，目录须有原两个包（以 ID.zip 命名）及 Aither v0.3.60 两份源表。仅校验已验证来源，不获取、不执行 DLL。重建比较包括顺序、条件、坐标与函数。
2. 通用单测：game/tests/mods/navigation_tests.cpp 是独立 C++20 入口，包含路径为 game 与现有 nlohmann 头目录；执行程序时传 tools/mods/library。验证实表、31000 段入口、两组财酒关条件、M13 冲突飞行、失活 EVF、空快捷键、错误坐标/槽位/重键、绕墙/无路。
3. 真包：python -B tools/mods/library/tests/navigation_check.py --host 新版pal4_mod.exe --base 官方配置目录 --dist assemble输出目录 --out 新建空白目录路径。应在库外生成 normal（已有领队包）、walk、waypoints、combo 四个独立 profile；验签、解析、应用、核对选主与设置，无播放器。不要用旧版 CLI 伪造新能力。
4. 真机 PC 与 Android 使用同一组签包。把 M01/1 10600 基线存档复制至隔离测试目录；保留主档哈希。combo 使用 Ctrl+J；Android 点「路标」。应只在自由状态打开；取消不变更坐标；再打开选择首项，到 ev_M01_1_7 附近 (492.21,-27.17,-691.24)，朝向 202.5°。点可达地面，等待停下，复查日志 python -B tools/mods/library/tests/navigation_check.py --log 路径/runtime.log。渲染位置、地图及地图脚本应另做目视验收。没有目标、卡住或传送超时不能算通过。
5. 点移：左右拖动、点 HUD、键盘/摇杆接管、打开菜单、右键转相机、切换走跑。改动容差后长拖不得变成点移。自动寻路开启点空气墙后方有路的地面，应有 replans>0 并到达；关闭时遇阻停止；不可达不能穿墙。速度 5/10/20 同路比较。切换禁用和重新挂载后不留旧动作、锁角。
6. 跨图：M06 31100，cover03 可见经原入口 func1005 至 3A，再进四层；已开时仅调用 func1023。M13 90500 区分世界地图未开放、开放但支线冲突和允许飞行。Q06 支线触发时不补写降落坐标。M10/1 61002 两选项分别确认与取消，核对 99 坛酒交付或酒仙翁战斗；M10/10 61005 核对少于 13 颗只可收集、满 13 只可交付。拔包后必须回原配置，主档 SHA-256 不变。
7. Q01–Q14 至少两名队员时验证 Tab、「换领队」和系统队列，Q13 核对替身交接。切换中旧寻路目标失效，五毒兽首遇仅初始队长出现。再仅加载原版，顶部入口、额外行为均应消失。所有桌面可见自动测试先重新枚举 3840×2160 当前模式并遵守 PAL4_TEST_DISPLAY=1 策略。

## 开放资源

- navigation/click（vk.navigation.click@1）：format=1，toggle 是键盘组合，其他八个字段值引用本包配置键。每代读取 profile.lock 后的实际类型和值，不写回配置。射线和目标都不入档。
- navigation/waypoints（vk.navigation.waypoints@1 + vk.save.branch@1）：format=1，key 引用本包打开键；routes 描述世界、场景、标签、at、yaw、spawn、阶段闭区间、slot/value、leader、active/portal、object/visible、fly/via 等。command 只在当前房间确认后执行，支持 item、minimum/below、ensure（最大 99）、hide、clearTimer、function。transits 按源地图和目标事件预筛，through/then 指定过渡，alternate 可依据场景物体绕行。blocks 是禁飞条件。锁内每键一个资源提供者，命名冲突由配置选主；未知字段、越界、缺分支能力、撞帧控制键会拒绝。
- 地图转接仍从真实世界脚本或 worldMap.csb 入栈；仅借用游戏自有场景与输入，在加载重置、资料代变化、失焦后不重新执行上一动作。加载游戏时不会将旧的自动行走路径或跨图继续指令写进 DAT。
