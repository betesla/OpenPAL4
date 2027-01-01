# 随身视角与御剑：VK 作者侧实验

对照 RW 的「随身视角」0.4.9 与北风7P「御剑飞行」1.0.1 的实际玩法，验证**不改引擎**时的可行部分。这里是独立的 VK 试作，不是原作者发布的版本，不加载原 DLL，也不带原游戏素材或存档。仅在有对应 P3 插桩的 VK 目标上使用。两个包各自独立，也可同时启用。

| ID | 实际介入的生产路径 | 仍有差距 |
|---|---|---|
| `port.beifeng7p.first_person` | 自动跟随时，把主镜头移至领队眼位附近；右键拖拽、触屏镜头、WASD 沿用 VK。 | 不是骨骼眼位，没有局部隐藏头发/头部、独立无按键鼠标捕获、Home/End、剧情自动取景或战斗换人。 |
| `port.beifeng7p.swordflight` | 原世界地图选点确认后，在真实航程上起步、巡航加速和收速；原飞行图标增加腾空弧线，飞行中 Enter 或 Esc 请求跳过余程。 | 仍是二维地图。没有三维场景、御剑人物模型、自由驾驶或独立的飞行相机，不能当作原 3D MOD 验收。 |

## 签包与离线验证

在工作树根执行；Node 需能解析仓库打包工具使用的 TypeScript（可设置 NODE_PATH）。选择**全新隔离**输出目录，不能传现有安装目录。base 为带 library/pal4.base.p4mod 和 trust.json 的已信任基础安装，不写它。

```powershell
python -B tools/mods/ports/view/verify.py --host $hostExe --sdk $sdk --base $cleanRoot --out $newRoot
```

脚本核对 SDK 双端目标、指纹及依赖的反射字段，使用本地测试密钥签包，调用真实 CLI apply/replay，校验 19 个阶段绑定。输出 library/、trust.json、profile.json、profile.lock 和测试报告；**不要分发 private.pem**。管理器组合时只导入两个 port.* 包和对应的两个公钥映射，保留自己已信任的基础包。两个包只需要在 profile 的 enabled 中列出其 ID，没有额外资源胜者要求。不要同时启用其他接管同一镜头或航程的扩展。

frames.cjs 从本轮签包提取 dist/main.js，在 Node 模拟帧命令下验证数值及作用域。默认跟随样例脚点 (100,10,30)、目标 (100,160,30)、面向 +Z，眼位 (100,160,52)，16:9 投影半窗 (1,0.5625)。四象限长度 0.5、原步长 0.001 的航程各在 199 个有效步越过终点，第三步请求跳过即越过终点。这里测的是包内代码，不是 VK 的实际帧数；CLI 激活也不代表游戏实际命中。

## 实际验收

给 VK 玩家程序设置 PAL4_MOD_ROOT 指向测试配置，使用独立私有档。自动可见测试先按仓库要求重新枚举 3840×2160 屏幕并清除继承的显示器选择；以下路线用隐藏模式。启用和停用对照各用新目录。

1. **随身视角**：普通跟随探索档中，静止及移动时分别观察投影与视点。切换领队、左右转、上下看，确认原行走、碰撞和交互仍然工作。切入原镜头轨道、非主相机、战斗和退出战斗，核对无残留；专门检查贴墙、披风、头发及粒子穿帮。调 eyeLift（眼高微调，默认 0）、ahead（水平前移，22）、horizontalFov（水平视野，90°）再对照。不要用纯 CLI 或仅一张截图代替。
2. **御剑**：使用下方 90500 狐仙居 M13/1 原档，放置在原脚本回走位置后通过正常输入穿越出口，选第二项御剑，自动点击陈州并确认。目的地 18 是零基索引 Q04，不是按钮名字。检查实际中段图标是否上升、同路线启停时的推进速度及结尾只入队一次。另手动试取消确认、飞行中跳过、同地图或不可用目标。调 cruise（中段最大倍率，4）和 lift（界面弧高，80）作对照。

```powershell
# slot = 私有 pc-vk-gap-m13-patrol-r1/save/2.dat；脚本检查已知摘要，只复制该档到新目录。
python -B tools/mods/ports/view/world_map.py $run --slot $slot
$env:PAL4_PC_LIVE_WAYPOINTS='1'  # 切入下一地图后不要因缺少后续路点报错
$env:PAL4_MOD_ROOT=$newRoot
$a=Get-Content -Raw "$run/args.json" | ConvertFrom-Json
& $player --data $gamedata @a  # 按构建需要另传 --rmlui-data
if ($LASTEXITCODE -ne 0) { throw "VK player failed" }
python -B tools/mods/ports/view/world_map.py $run --check
```

脚本不启动游戏。检查器按顺序核对原出口、选择、地图、一次到达和 Q04/Q04C 实际加载，并要求两张捕获；mapSamples 含提示框和布局时间，不能等同于飞行步数。world-map-flight.bmp 只覆盖开头，不足以证明中段弧线。若未命中或出现宿主错误，应查真实 engineHits 与运行日志，不应由路线通过推论扩展已生效。

## 设计边界与源码落点

- [CameraFollow::Advance](../../../../game/core/scene/camera_follow.cpp) 更新自动跟随对象时才记录脚点；[Refresh](../../../../game/core/objects/base_object_scene_parameter.cpp) 的目标高度为脚点加绑定半径的 1.8 倍。[RenderPose、Matrix](../../../../game/core/objects/game_camera.cpp) 作用域内只修改 64 位主索引字符串 "0" 的 Pose 返回副本与相应的 CameraViewWindow。保留原基向量、目标、移动、监听器与存档。切换模式、自动跟随失效、目标明显偏离时放手。这不是精确的剧情状态机，摄像机仍沿用原碰撞距离算法，移动视点后没有新眼位防穿墙保证。RenderPlayers 按角色提交动画和附件，不应直接吞掉整队或整人 draw 来冒充头部遮罩。
- [ChapterWorldMap::Confirm / Advance](../../../../game/core/scene/world_map.cpp) 仍负责选点和飞行。两个轴在同一 Advance 中使用相同的增益，接近终点时限制步幅；从当前帧只读 threshold_ 和 travel_，不持有借用句柄。[Sync](../../../../game/ui/game/world_map_presentation.cpp) 内仅改变 ImgRole 的绘制位置，不把视觉弧线写回真实路径。[AdvanceChapterWorldMap](../../../../game/core/session/game_session.cpp) 仍以原等待令牌调用 WorldMapArrival；不直接写地图、剧情或提前完成等待。
- [SDL 主循环](../../../../game/app/sdl/main.cpp) 已接相对视角移动及右键拖拽；世界地图态则单独绘制 UI，不经过普通三维探索渲染。现有探索时间轴不能在这一模态下直接借用活动章节的三维队列。若要完整还原，需可控的相对鼠标事件与焦点生命周期、分角色骨骼和局部可见性、地图模态的三维过场提交与资源/相机生命周期，以及合法可用的飞行场景与动作资源。不能仅以存在函数 ID 推断上述对象都可构造、可持有。
