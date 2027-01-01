# 两个独立御剑作品的 VK 版

* **御剑飞行**，Aither 0.1.21（`aither.sword_flight`）。已核原作者 P-256 签名及发布归档。工程与本目录同级，以作者发布说明、控制表及原作可读角色姿态资料重写，不执行原 DLL。需要启用 `aither.camera_drag >=0.5.17`。在自由探索时 T 起飞/落地、Shift+T 回起点，WASD 平移，右键拖转，Q 或空格上升、E 下降。设置支持两组 SDL 键名（空串取消，Shift+ 前缀组合）。触控点右侧御剑按钮，用原摇杆、中央拖动和右侧升降/回原地；队列页右侧进入御剑选剑，翻页切换武器，左右切换角色，点御剑使用。每角色选择只在会话保留，每次起飞重新检查拥有情况，更新实际实例时不把原装备或背包写成坐骑。无可用装备则使用声明的原版载具。缺姿态时沿用实时角色骨架。可通行位置才能落地，剧情抢占、切图、失焦和重载撤回代理。
* **山海行 · 御剑飞行**，北风7P 原作 1.1.3，VK 1.2.1（此前 VK 1.2.0）。沿用原世界地图起终点、切换和一次性到达事件，取原队伍装备、角色服装与座位设置，基于作者 DEM、地标、骨架和权重重建 VK 呈现；加速 F 或按住 Shift，Backspace 回原版地图，Esc 跳过；手机点按底部对应按钮。未加载数据或校验失败时不可把原版地图回退当实测成功。仅分发恢复器和 TS，不附作者发布包、原版素材、Windows 组件；需两份本地原作档案。NeDO 权重与 Apache 许可、NOTICE 及地形/水系许可共同入包。

## 还原及检查

在工程根目录使用已有签包 Python 和 Node/TypeScript 环境。原作目录须仅含唯一的 `*.p4mod.zip` 与 `*-source.zip`（可有其他不匹配文件），输出选新目录。

```powershell
python -B tools/mods/library/flight/restore.py --source $original113 --out $edition
node tools/mods/library/flight/check.cjs $edition
python -B tools/mods/build.py tools/mods/library/aither.sword_flight "$temp/local.p4mod" --key $key --host $hostExe
python -B tools/mods/build.py "$edition/projects/beifeng7p.swordflight" "$temp/world.p4mod" --key $key --host $hostExe
```

`flight.verify.edition(path,upstream)` 校验原始签名、归档和所有可签工程文件的固定清单；更新来源时不能只改 receipt。合包器另校验旧 VK 版号不降级，给两版写入原作者来源，用本地 VK 分发密钥重签。check.cjs 为作者 TS 脚本级组合测试，不证明原生渲染。

## 通用契约与实测

1. `control/scene.carrier` 可选，限开启 flight；类型筛选已拥有装备，声明 title/confirm、fallback 模型纹理、长度及按模型映射的 [clip,frame] 与 fps。binding.setting 必须与 id 同名，air 限飞行状态。director 返回 takeoff+carrier 后由宿主解析真实装备、模型、动画与落点，脚本不能指定任意资源路径。旧 mesh 路径保留。
2. `view/modal` schema 3 可选 environment：trees 0..4000，cascades 0..200，cloth 必须为 journey/ 下已挂载的小端 FP32 优化器。travel.sample 可返回按开场分组同序的 carriers（offset，angles 度）以及定机位 flyby=[横偏、纵程、机侧距、机高、瞄准纵程]，不控制游戏位置。编队转弯、错层曲线和掠镜由 TS 计算；虚拟地形和投影由渲染端消费。基于原始发布的 NeDO 图优化器，以相邻衣物骨骼链作降阶节点（最多六个）实时求解，非原 D3D11 的逐顶点布料、光照或绘制复刻。弯道、林地与水体按 VK 走廊和原 DEM 采样近似重建；出现落差的水道才生成瀑布，短途无掠镜。
3. Windows/Android 各做一次：原版、仅本地图包、仅世界地图包、两者+依赖；测试原版队列与世界地图不被误改。实地在开阔地取两把不同的剑分别选用，两次起飞找日志 `scene/control equipped carrier`、`vehicle=`、`submitted` 并核对真实纹理及姿态、升降落地和回原地。两人以上选长线如 Q01→M15（已开启的私有档），2 剑，录制中途交叉和掠镜、回原地图、跳过及正常到达；查 `travel.sample provider=`、`view/modal fabric=fp32 trees=`、`carrier=`、`travel.handoff` 和 `travel.release`。再次测 0 剑仅领队、1 剑多人和全队多剑。缺块、权重截断或资源不全不得卡图；切勿以原地图到达代替飞行画面证据。
