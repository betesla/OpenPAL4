# 让点光跟随世界中的特效子对象

[demo.spell](demo.spell/mod.json) 是可单独签名的 vk.render.points@1 工程，不需要日照或脚本。它只绑定战斗中第一个实际可见的特效子物体，避免混入领队灯、固定灯或其他补光。它演示的是 battleEffect，不自动声称为魔法。原有 [点光资源](../examples/points/README.md) 的参数和预算继续有效。一个包胜出 render/light/points；换设备能力或策略后重启。

### 作者规则

在 effect（探索或战斗）、battleEffect（只战斗）或 cast（战斗且原生 AttachedCast 非零）光上可选添加以下字段。没指定 anchor 仍只绑定根，不能携带其余新字段。旧版宿主检查未知字段会拒绝新计划，不能仅凭旧版同名能力判断是否安装了新扩展。

~~~json
{"source":"cast","anchor":"particle","ordinal":0,"position":[0,5,0],"local":true,
 "color":[1,0.6,0.3],"radius":196,"power":2.5,"emitter":6,"samples":2,
 "envelope":[[0.08,0],[0.16,1],[0.5,0.65],[0.9,0]]}
~~~

- anchor 选 particle（粒子系统发射器）、billboard、clump、sequence、cylinder、strip、dynamicStrip、thunder 或 visual（这些类别任一）。读取的是实际由任务更新的子对象世界矩阵，既不是粒子的质心、单个火花、雷电的每段节点，也不是 2D 屏幕采样。队列与对象 Visible 是游戏提交前的逻辑可见标记，不代表未被遮挡或一定有存活粒子。无可见子对象不会退回根或延用旧帧。
- name 可限制顶层效果名，object 可限制子对象名（均区分大小写，非空匹配，UTF-8 最多 128 字节）。先用 audit:true 观察运行日志中的真实名称。ordinal 为 0–15，指定按现有施法优先顺序、深度优先子对象槽位枚举的第几个符合条件的可见物体；不保证不同帧都由同一实例占据。先选再按时间调光，包络熄灭时不会串到另一个实例。local 默认为 false；true 时 position 是子对象空间偏移（含旋转和缩放），否则是世界轴偏移。
- envelope 为可选 2–16 个 [秒,功率倍率]，时间有限、严格递增、范围 0–3600 秒，倍率 0–1；线性插值、区间外为零。取所属 EffectSequence 的 AdvanceTasks 实际局部累计时间，不使用 GPU 时间、UI 时钟或脚本 seconds。对象晚于序列起点出现时，以序列时间选曲线。任务重启重计；等待、离队、隐藏、效果回收或退战无旧光残留。
- 如果有 render.points 的 structured handler，顶层 includeAnchors:true 可在同一脚本快照读取 anchors 和 anchorsLimited。每个元素有 name、object、kind、cast、position、root、dialog（字符串生命周期编号，非地址）、epoch（序列轮次）、slot（当前对象下标）、seconds。脚本返回仍是绝对世界坐标的 lights，不能伪造 source/anchor 重新查询。未打开时不改变原快照。
- 沿用原 32 个效果根上限，在同一帧里总共检查至多 128 个子槽、深入 3 层嵌套、保留 16 个候选；先施法后其他，静态绑定过滤无关候选。开启 includeAnchors 时保留包括未命中静态规则的对象，候选很多时会截断。只查询，不调用渲染或模拟、不复制粒子数组、不改变随机序列。仍最多 4 灯/8 条阴影射线预算。无策略时不访问效果；没有 anchor 与 includeAnchors 时不遍历子对象。audit=true 会记录已匹配静态灯的来源和功率，首帧和其后每三帧采样，单场最多 1024 行已选光源、512 行候选对象；不建议长期打开。

### 重放

主代理先按现有流程构建 pal4_mod_point_file_tests、更新双端 SDK 与私有编织玩家。EffectSequence 只多两个非虚读方法，没有新库。用首次私有输出目录，传入相同封存包、M01 冷档与数据；Android 仿真环境按 [专用回放说明](../ports/android_game/README.md) 预置，不能对普通用户应用运行。下列命令不自动选择公共玩家档。PC 驱动每次重新枚举 3840×2160 显示器并清理继承环境。

~~~powershell
$r='tools/mods/render'
python -B "$r/test_effect_lights.py"
python -B "$r/effect_lights.py" build --sdk $sdkTools --base $official --host $hostExe --key $privateKey --out "$lab/profiles"
foreach($mode in 'off','query','raster'){
  python -B tools/mods/ports/p10/replay.py --profile "$lab/profiles/$mode" --exe $exe --slot $slot --data $data --seal $seal --normal-clock --combat-seed 1 --out "$lab/pc-$mode"
  python -B tools/mods/ports/android_game/replay.py --adb $adb --serial $serial --avd $avd --data $data --ui $ui --instrument-apk $runApk --seal $seal --fixture "$lab/profiles/$mode" --slot $slot --route --combat-seed 1 --output "$lab/avd-$mode"
}
python -B "$r/effect_lights.py" verify --platform windows --stock "$lab/profiles/off" --baseline "$lab/pc-off" --profile "$lab/profiles/query" --result "$lab/pc-query" --mode query --moving
python -B "$r/effect_lights.py" verify --platform android --stock "$lab/profiles/off" --baseline "$lab/avd-off" --profile "$lab/profiles/query" --result "$lab/avd-query" --mode fallback --moving
~~~

若普通路线有光但 --moving 未命中，可用 `python -B tools/mods/render/effect_lights.py scan <runtime.log>` 按实例和轮次查实际有时间推进的可见子对象，输出名称、粒子类别、位移及相对根的距离。仅凭 candidatesOnly 不是灯光命中。选取实际对象后重签带 --anchor、--object、--name 的配置、重放并通过严格 verify 才算通过。

显式光栅另用 raster 配置与 --mode raster；Android 若为真实硬件查询机，则使用 --mode query。只在无片元计数能力且日志为 gpu=unavailable 的光栅设备可显式传 --allow-submit-only；报告为 submission only，不算 GPU 贡献或 RT 验收。要求同一实例、同一轮次和槽位，时间与采样序号推进，--moving 要求世界位移，--relative 还要求与根点有偏移，--particle 要求真实粒子系统，--cast 要求该行的 attached cast。配置专门的施法试验时用另一目录重签 build --source cast --anchor particle，可按上一次观察追加 --name 与 --object；验收追加 --cast --particle --moving --relative。普通攻击路线不保证存在真实施法或移动发射器；未命中即该项未验证，应在有确证的法术/技能战斗中复查，不能去掉断言当作同项通过。

检查 compare_battle 的原档、精确锁、胜利及返回、战斗前后状态，再验来源日志、熄灭和 GPU 的真实提交/贡献。计数来自当前玩家本次运行的点光 pass，不是每个物体独立读回或逐帧像素差；使用纯战斗光配置便于归因。若需人工核对每个源，分别用单灯单 object 的签名配置和同机位前后截图。工具本身不构建或启动游戏。
