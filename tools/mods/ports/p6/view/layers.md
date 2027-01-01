# 观察者与旅行展示轨道（schema 1）

以下四个示例均不带本机代码。编辑 `layers.py` 的 descriptions / kite，或直接改生成的 projects，再用自己的密钥签。PC 和 Android 使用同一资源。无需开启第一人称才能加肩扛、震动或染色。

|资源|作用与限制|
|---|---|
|`camera/layer/<id>`|探索领队相机。joint ≥ 0 解析实际 DFF HAnim ID，按角色世界矩阵和当前采样姿态定枢轴；−1 从上层相机继续。keys 为镜头局部右、上、前方向的距离，collision 表示对枢轴至目标执行场景线段检测，遇阻缩短。|
|`outfit/layer/<id>`|按领队当前骨架 joint 及子树权重阈值、命名 hook、atomic、material 槽交集来选 Draw。−1 / 空字符串表示该条件不限。至少指定前三项之一。keys 是 0–1 RGB 乘数，沿用原始贴图、可见性与透明度。|
|`travel/presentation`|单一选主，须有 schema 2 的 view/modal。keys 表示原航程归一进度对应的侧向偏移、额外升高、0。mesh 为至多 1024 个 [a,b,c,rgb] 局部三角形，随每组乘员实例变换；speed 0.1–4。原地图继续控制可达性和抵达令牌。|

各资源的 keys 是按归一时间严格升序、含 0 和 1 的 2–256 个 [时间,三分量向量]，逐段平滑插值。镜头和材质按 order 从小到大、同序按完整资源键组合，seconds 为循环秒数，跟随实际时钟，不按帧计数；换代后重新解析。同名资源仍通过管理器选主。相机中后出现的定枢轴会替换之前的位置，震动等加法项应放在它之后。材质只作用于有实际绘制回调的探索领队，不改存档、不做换骨架重定向。示例使用真人物头部关节 1001，不代表所有自定义模型都含该关节。航线仅改变呈现，不提供自由飞行或地图传送。

```powershell
python -B layers.py --host $cli --original $p6Signed --key $pem --out $new
python -B layers.py --host $cli --out $new --verify
python -B layer_accept.py --exe $exe --data $data --packages $new --slot $m13Save --eye-slot $walkSave --out $unused --case all
```

第一步仅复制原有签名基础包及御剑包，并另签四个小包。第二步验证组合、单肩扛、原版、普通航线的 apply / replay 一致，并拒绝未挂原地图的新载具。第三步使用有显示器枚举和独立游戏档的真实回放，分项为 walk、flight、retire：切换镜头和部位染色，提交动态网格，及飞行中撤去展示层后仍抵达 Q04C。命令按此目录执行。离线插值与非法字段用例见 game/tests/mods/view_layers_tests.cpp。
