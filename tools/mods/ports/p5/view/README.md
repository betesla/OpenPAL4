# P5 独立地图与观察视角

这是原版 VK 接口的两份独立作者工程。版本 0.2.0 与 P3 实验使用同一对包 ID，不能同时装两个版本。两包不需要对游戏函数做插桩，不含原版模型或地图。地形是示例高度场，不是复刻原 RW MOD 的地图。游戏仍需玩家自备原版资源。

## 契约

- `view/observer`：单赢家。仅在正常探索且有受控角色和姿势时借用主相机。frame 是当前模型的骨骼下标，-1 先找 hideHooks 指定几何的主要蒙皮权重，缺少标记时在绑定姿势中找靠近头部的关节。offset 为相机 right、up、forward 局部位移（RW right 指向屏幕左侧），fov 为横向角度。hideAtomics 是原始 Atomic 编号；另可按 hideHooks 和 maskWeight（每个 draw 中该骨的平均权重；0 禁用）屏蔽。只过滤借用期间受控角色的原始可见提交；保留其余角色、阴影、碰撞与脚本。无适用绑定或掩码将隐藏全人时交回原视角；自动选骨不保证适合每个模型，生产包应在目标模型上校准。
- `view/modal`：单赢家。仅在真实世界地图确认航程后创建专属三维地形、载具和队长模型。terrain 为边长 2–160 的方形网格，以原界面从上至下、从左至右排序；宽度 width、载具高度 altitude、镜头后距 distance、抬高 lift 使用游戏单位。carrier 为最多 512 个局部三角形，每项为三个 xyz 和一组 0–1 RGB；空数组允许不带载具。队长使用进入航程的姿势快照，不接管场景演员。二维选点、确认、取消、速度、到达及目的地脚本仍由原游戏维护。没有篡改 wait、二次入队、传送或开放地图边界。此版本不提供 P3 的 TS 加速和跳过。
- 资源存在非法字段、非有限值、网格越界等错误时，P5 预检拒绝。运行时图形资源不可用则仅回退原视图。完整范围见 `game/core/mods/view_spec.h`。

PC：Home 切换观察视角；End 保留视角但释放/重获鼠标；按住 Alt 可临时用指针，松开后继续。capture 为 false 或隐藏预览不请求相对模式。焦点丢失、脚本和对话、系统界面、离开探索或卸载会归还借用。普通移动及手柄仍由游戏处理。飞行时右键拖拽或触摸拖拽调镜头，Backspace 交还二维地图但不取消航程。

## 复验

使用全新输出目录。只把 library 与 trust 中对应的公钥交给试验安装，不分发 private.pem。

```powershell
python -B tools/mods/ports/p5/view/package.py --host $hostExe --base $base --out "$v/packages" --edge-cases
python -B tools/mods/ports/p5/view/accept.py --exe $exe --data $data --packages "$v/packages" --slot $m13 --eye-slot $explore --out "$v/check"
```

第一条生成无扩展和双扩展两个真实签名配置并执行 CLI apply/replay。`--edge-cases` 另加 `missing`（不装模态资源，走二维回退）和 `quick`（独立的试验 Hook 缩短原版航程，非三维包自身传送）。第二条使用 P4 私有观测环境（Pillow）与 M13/1 90500 档，另给正常探索档测观察视角。MapSession 与 Player 重新枚举并确认 4K、跳过保存显示器选择，仅用独立档拷贝。可单跑 `--case eye`、`views`、`base`、`quick`、`missing`。核查相机、遮罩、热换还原、地图镜头跟随、单次到达 Q04/Q04C、二维回退。另看 receipt 对应的原图，检查队长与地形。脚本不打分性能。移动设备触控和可见模式鼠标归还需单独检查。
