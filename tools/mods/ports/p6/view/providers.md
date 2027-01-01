# P8：签名的观察者、航程与骨架层

`package.py --directed` 从作者提供的同一批源数据导出第一人称 0.5.0 和御剑 1.2.0，保留原 ID。**替换**旧版本，不并装同 ID。不传该参数仍生成 0.4.9 / 1.1.0。两者都用原游戏的地图、角色与装备。正式默认关闭小窗；验收可加 `--inset` 改包内初值，或在游戏点「小窗」/ V。请勿将两种同版本不同摘要的构建当作可互换的锁。

## 从哪个文件改

- [camera.ts](camera.ts) 和 [travel.ts](travel.ts) 由生成器加上眼位数据或动作表，写入各自项目的 `src/main.ts`。view/observer、view/modal 选中的 schema 3 资源必须由同一签名包提供 camera.provider 或 travel.sample 的结构化 `director(json) -> json`。宿主只调用该资源获选的 owner，状态每代独立，返回 `state` 最多 8 KiB，整个回复最多 32 KiB。主线程取样，提交绘制时不回调脚本。
- 观察者输入含 event=explore/story/battle、相机原目标、说话者、角色句柄与位置、手动操作时间、动作等。探索与剧情用 observer 选择玩家或剧情替身，返回 fov、target、blend、zoom、lift、ahead 等；战斗按上次真实采样的 phase、acting、health、hurt 选择 slot 和注视点。队列没有可靠攻击目标时 combatTarget 为空，示例指向最近对手而不是声称得知实际目标。PageDown/顶部按钮切观察者或回正。菜单、独立舞台、转场和电影让权，加载代变化释放临时遮挡。相机层按 order 在基础机位之后应用。可选 viewport 只画附近至多 8 个角色，不重跑场景或再次推进剧情；关闭时原机位不依赖小窗。
- 航程 open 输入 crew、seats、offsets、装备、起点和目的地；返回 groups 仅此时校验和绑定。sample 返回每名乘员的 poses、path、attitude、camera、风声和速度，参数由真实进度、前方地形及加速状态驱动。F 切换加速，Shift 按住加速，Backspace 交回原图，Esc 请求跳过。到达只由游戏原地图派发；handoff 回报 arrived/skip/cancelled/fallback，正常落地后 loading、release 报告新世界是否已就绪或超时打断，**不可**另发传送或接管脚本等待令牌。切代不在新代重发旧回调。
- [layers.py](layers.py) 的 `--assembly` 把第二载具改为 travel/presentation schema 2：tangent 按路径侧移导数转向，attitude=[俯仰,偏航,滚转]（度）、framing=[距离,升高,环绕角] 与 keys 等长，载具和乘员共享旋转。原 schema 1 仍可用。
- [assembly.py](../outfit/assembly.py) 将双面金玉腕环、飘带和手腕摆动分成三个独立 owner。outfit/slot/* 与 pose/layer/* 按 role（0 不限）、model、frames、frame（原始骨架序号）、order、seconds 与归一化 keys 绑定；挂件另含局部 mesh，keys 表示局部位移，姿态层为角度。探索用玩家实际采样矩阵追加挂件，姿态只作用于同关节挂件；御剑在独立乘员的骨架子树上叠姿态，再提交挂件。**不是**全身蒙皮替换、跨骨架重定向或战斗装备同步。未知骨架不猜绑定。最多 16 条挂件、32 条姿态轨；单挂件上限 1024 个局部三角形。

## 复验

以下命令由工作树根执行。沿用 SDK 的 Node、Python 环境；`$source` 是 [README](README.md) 中的源目录；`$official`、`$cli`、`$pem` 和 `$z` 分别为官方基础配置目录、新版宿主、签名密钥和隔离输出根。子目录必须全新。

```powershell
$v = 'tools/mods/ports/p6/view'
python -B $v/package.py --source $source --base $official --host $cli --key $pem --out $z/direct --directed --inset
python -B $v/director_test.py --host $cli --packages $z/direct --inset
python -B $v/layers.py --host $cli --key $pem --original $z/direct --out $z/tracks --assembly
python -B $v/layers.py --host $cli --out $z/tracks --verify
```

director_test 通过真实包和宿主回放**构造的输入**，涵盖观察者换人、空场、受击、1–4 人组队和到达生命周期，保存 director.receipts.json。不能代替画面实测。独立 C++ 测试 game/tests/mods/view_layers_tests.cpp 覆盖切线、越界帧、坏构图、姿态数量、错误座次与速度。验证包用缺少基础航程的 invalid 配置检查拒绝路径。

可见测试前按项目要求逐次枚举并选择当前为 3840×2160 的测试屏，设置 PAL4_TEST_DISPLAY=1，清除私有配置继承的显示器选择。传入测试游戏、数据目录、可飞 M13 私有槽、可自由行动的 M01 私有槽：

```powershell
$s = @('--exe',$exe,'--data',$data,'--slot',$mapSlot,'--eye-slot',$walkSlot)
python -B $v/accept.py @s --packages $z/direct --directed --inset on --base $z/tracks/flight-only --out $z/pc
python -B $v/layer_accept.py @s --packages $z/tracks --assembly --out $z/assembly
$env:PAL4_MOD_NO_INSET='1'
try { python -B $v/accept.py @s --packages $z/direct --directed --inset off --case eye --base $z/tracks/flight-only --out $z/off }
finally { Remove-Item Env:PAL4_MOD_NO_INSET }
```

撤销观察者时，flight-only 保留御剑的地形等固定资源。直接换成 original 会同时卸掉地形，必须重开章节。飞行中切 plain 也要保留已绑定的骨架层；独立挂件的装卸测试在探索时进行。

小窗 on 检查真正的 viewport.request 提交，off 检查请求被拒且主眼位仍提交。轨道验证检查非零切线、双挂件、单层卸除后另一项再次提交、航程中切代和原地图唯一到达；依然要看截图确认接缝和遮挡。旧版验收使用原 schema 2 项目和原参数，不传 --directed、--inset 或 --assembly。以上不构成设备验收或性能结论。
