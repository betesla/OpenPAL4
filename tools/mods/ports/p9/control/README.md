# 场景控制服务：点地走、跟随转向、场内自由飞行

这是 P9 的通用接口夹具，**不是** RW DLL、作者原包或原地图长途航程。没有选定 `control/scene` 时不改原输入、渲染、存档。PC 和 Android 使用同一个签名包。

## 试玩和复验

从仓库根运行；使用已配置 Node 和 Python 依赖的 P9 SDK、签名密钥和全新隔离目录。

```powershell
$c = 'tools/mods/ports/p9/control'
python -B $c/package.py --host $cli --key $key --base $official --out $z/control
python -B $c/verify.py --host $cli --packages $z/control
python -B $c/accept.py --packages $z/control --exe $exe --data $data --slot $m01Free --out $z/control-pc
```

- **只在玩家配置启用 manual/library/example.control.p4mod**。首次导入按 trust.json 确认作者。选开放的可行走区域，不要在剧情、菜单或动态平台上试。左键/点地寻路，方向键盘或摇杆抢回；F /「跟随」在点地和左键转向模式之间切换，跟随时点击转向、按住持续前进，右键优先。T /「起降」起飞，再按一次尝试落地。WASD 或原虚拟杆移动，鼠标右拖或空中触屏拖动看四周，Q/E 或按住「上升」「下降」调高度。Shift+T /「归位」放弃当前操作，空中回到起点。手动核对墙边、屋檐、临近剧情和失焦；遇遮挡不要靠反复起降穿墙。
- **exercise/library/example.flightcheck.p4mod 只能用于自动测试**：会自行移动并尝试起飞。不能和 manual 同时选主。accept.py 按项目显示器策略枚举并核验 3840×2160、仅复制私有测试档，要求原生射线命中与走到终点、空中角色与载具实际提交、落地位移与画面、换代退回手动控制。保留 events.json、air/land 画面和 runtime.log。它不伪造 SDL 事件，也不替代真人键鼠或手机多指测试。verify.py 使用真实签名 VM 和构造的输入验证两个模式、按键优先级和飞行命令，不代表实景通过。
- `game/tests/mods/view_layers_tests.cpp` 还验证错误绑定、射线符号、绕障、寻路预算和不可达；确定绕障的单测是合成墙，不代表真实关卡一定出现绕行。视觉测试中仅 `route nodes>1` 且真实坐标到达，才有实景绕行证据。

## 作者契约

声明 schema 1 资源 `control/scene`，与签名提供者 `scene.control` 的 `director(json) -> json` 必须同包，示例见 [package.py](package.py)、[director.ts](director.ts)。每代只用当前获选资源 owner。声明 `pointer`、`flight` 和至多 32 个 bindings，id 唯一；key 用 SDL 键名，可选 shift，touch 是屏幕归一化 [x,y,w,h]，label 是对应可见按钮。不要挡住其他 UI。普通点击在 HUD 判断后处理，保留按钮映射有自己的触摸捕获。

主线程在原场景模拟子步前交付 `event=step`、dt、context、当前领队 controller/role/model/position、eye/forward、pointer(held/pressed/released/x/y/dx/dy)、right、axis、action、buttons、air（空中代理坐标或 null）、blocked、navigating、remaining、query 与上一次返回的 state。脚本必须返回含 state 的对象；空闲不轮询，除非返回 poll:true。事件与状态都不授予场景指针。

- `ray:[u,v]` 对当前呈现相机反投影，下一步 query 为 {kind:"ray",point:[x,y,z] 或 null}；`navigate:true` 只使用本场景上次命中。`pick:[u,v]` 合并取点和寻路，返回 route 的 point/nodes；行进结束反馈 reached 或 blocked。A* 先查直线，再按脚下主地面和墙/物体碰撞快照检查边，最多扩展 640 个平面节点、水平 2400 单位。行走使用原 PlayerFreeMovement，再遇动态阻挡会停止。当前仅主地面，非任意跨层网格、梯子、浮台或跨地图传送。按键输入优先，右键不会被点地程序重绑定。
- `turn` 单步角度（度），`face` 同步角色朝向，`walk` 走当前方向。空中返回 `velocity:[横向,升降,前进]`（各轴 ±450 单位/秒）、turn、pitch。起飞再给 takeoff:true、height:8–250、mesh：≤256 个局部三角形 [a,b,c,rgb]。示例为包生成的双面剑形，不等于读取背包已拥有武器的选剑页。
- 起飞检查真实角色体积、墙/物体及世界线段，空中按短段扫描，限制水平半径 2200、高差 900，必须有下方主地面。飞行中墙/物体用起飞时的隔离快照，落地重新取快照检测整段下降和站立；运动中的 NPC 不承诺逐帧实时避让。`land:true` 仅在成功时通过原 PlayerPlacement 提交到地面；失败保持空中，可 `cancel:true`。飞行代理复用领队骨架和采样姿态，替代该槽绘制，原游戏继续运行，存档、任务与交互仍认地面领队，不在半空触发地面事件。加载、切代、镜头/菜单/剧情抢占、角色变化或失焦时归还控制，不用旧坐标覆盖剧情新位置。
