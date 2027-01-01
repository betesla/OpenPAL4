# Aither 六款衣装：签名资源与原版阴影继承

六个作者公开 RW ZIP 及签名 feed 仅存本机树外。每份 feed P-256 签名、目录版本/大小/摘要、ZIP 摘要、包内 `mod.json` P-256 签名、全部文件长度和 SHA 均校验；没有下载音乐。作者为 **Aither**，转换包 `origin` 保留作者原登记与源签名公钥；VK 包另用本机独立测试密钥签名，不声称作者签署了 VK 转换。

|作品|版本|模型|原始成员|
|---|---:|---|---:|
|天蚕月瞑衣|0.1.8|103|4|
|婵幽幻暝衣|0.1.8|106|5|
|婵幽幻暝衣（无披风）|0.1.2|106|5|
|白狐耳（原贴图）|0.1.1|105|2|
|白狐耳（剑匣深蓝）|0.1.1|105|2|
|赤膊|0.1.3|105|2|

共 20 项字节均与作者原包一致；梦璃两版 4 张贴图相同、模型不同；紫英两个狐耳版本模型与贴图均不同。作者要求衣装包保持停用，通过衣柜选择穿着；**不是把同角色多包同时启用**。这六份均只提供主 DFF 和对应 PNG，未提供 `_shadow.dff`、动作或其他原版资源，需要安全继承原版；不能伪造阴影或选择其他 MOD 的阴影。原作动作、骨架适配及最终视觉尚未逐项实测。

## 复现

源码工具仅处理已下载的六个指定本地文件，不联网，不带私钥。依赖既有 Python cryptography、Node/TypeScript、当前 host 和本机签名密钥；目标必须是新的树外目录。

```powershell
$env:PYTHONPATH='I:/PAL4/objs/mod-s3/sdk'
$env:NODE_PATH='I:/PAL4/objs/mod-s0-lab/tooling/node_modules'
python -B tools/mods/library/outfits/build.py --raw I:/PAL4/objs/mod-s4/goal/outfits/raw --feeds I:/PAL4/objs/mod-s4/goal/catalog --host I:/PAL4/objs/mod-s4/vm/pal4_mod.exe --key <本机测试密钥> --out <全新树外目录>
python -B tools/mods/library/outfits/verify.py --raw I:/PAL4/objs/mod-s4/goal/outfits/raw --converted <输出> --host I:/PAL4/objs/mod-s4/vm/pal4_mod.exe --base I:/PAL4/objs/mod-s4/p3/official2 --out <新报告.json>
```

旧转换没有提供原版阴影摘要，规划时应报 `actor.incomplete`，只作为负例。正式安装必须使用带原版成员声明的新转换。

## 原版成员声明

上述不带原版声明的 `converted` 仅留作旧基线。新版 `converted-original2` 是六份真实来源 ZIP，额外在每份已签 manifest 写入 `originalActorShadow:{"模型":{"body":"原CPK主DFF的SHA256","shadow":"原CPK影子DFF的SHA256"}}`；本机的 103/105/106 原版摘要在其 receipt 中，实际原版成员不放包。源 CPK 必须由调用者自己提供，使用既有 `pal4_cpk_tool unpack` 在新输出的临时子目录解包 `PALActor.cpk`（会占用磁盘，结束清理临时副本）；不使用不存在的单成员读取器，不下载、不写原 CPK。重新构建：

```powershell
python -B tools/mods/library/outfits/build.py --raw I:/PAL4/objs/mod-s4/goal/outfits/raw --feeds I:/PAL4/objs/mod-s4/goal/catalog --host I:/PAL4/objs/mod-s4/vm/pal4_mod.exe --key <私有测试密钥.pem> --cpk-tool I:/PAL4/projects/pal4_cpk_toolkit/build/Release/pal4_cpk_tool.exe --palactor <原版gamedata/PALActor.cpk> --out <全新树外目录>
```

解析器要求逐模型提供合法的主模型和阴影摘要。加载时从物理 PALActor CPK 读取两个成员并重新计算，不让挂载层提供自己的校验证据；同时比对所选模型与原版层级。摘要错误、缺失成员或骨架不符都应拒绝，不自动猜测替代模型。

原生检查：`pal4_mod_actor_original_shadow_tests`、`pal4_mod_wardrobe_panel_tests`、`pal4_mod_wardrobe_selection_tests`。计划和数据验证不代替实际角色的试穿、确认、撤销、重新加载、动画与阴影视觉检查。实测状态见 [验证记录](../VERIFY.md)。
