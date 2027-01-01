# 岚映星辰 · 仙剑四角色贴图与换装合集 1.0.1

[原作者](https://gitee.com/starshine0) · [签名来源目录](https://gitee.com/starshine0/pal4-mod-catalog)。
上卷 `starshine0.actor_textures` 和下卷 `starshine0.actor_textures.part2` 是两个独立签名的
content 包，共同构成一件作品。原包均为默认关闭、无设置、没有 DLL 或可选安装组；
作者的选择方式是**两卷同时启用，沿用游戏当前请求的角色与换装目录**。不会凭空新增
“一键换角色模型”或把同一张图拆成多个服装选项。VK 两包共享 work，必须同版本、
同一 VK 签发者并同时启用；上游作者公钥只用于校验来源，不代替本地签名或信任决策。

## 一次转换，两端共用

从作者签名目录取得两个原 ZIP，保存在仓库外 `$raw/<ID>.zip`。需要 Python 3.11+
与现有上游签名校验依赖 cryptography。命令在仓库根目录执行：

```powershell
python -B tools/mods/library/actor_textures/convert.py --raw $raw --feeds $feeds --out $converted
python -B tools/mods/library/actor_textures/verify.py --raw $raw --feeds $feeds --converted $converted --mapping $map
# 既有 assemble.py build 命令额外传 --textures $converted，不能把原 ZIP 当作 VK 包。
python -B tools/mods/library/actor_textures/verify.py --raw $raw --feeds $feeds --converted $converted --host $hostExe --dist $dist --base $base --out $freshProfile
```

- `$feeds` 包含 `<ID>.feed.json` 和 `<ID>.feed.sig`；来源钉在相邻 sources.json。
  输出目录和新映射表必须为私有新路径。转换器不联网、不调用作者二进制、不写游戏目录。
- 对照 P-256 签名清单、ZIP 长度与 SHA-256、包内原 manifest 签名和逐项摘要。仅接受单层
  PALActor 目录下的 PNG/DDS。保留原文件字节、大小写原名、透明度及 mip 层，规范化查找键。
  CAS 文件名是原资源的 SHA-256，描述符按摘要共享。100 个目录、255 个逻辑文件
  （上 123，下 132；132 PNG、123 DDS）去重为 168 块；287,598,651 B → 206,547,238 B。
- `receipt.json` 可由原文件名定位 VK 资源键、内容摘要、描述符、图像信息、工程摘要；
  `proof/` 保存上游已签元数据。全库签包前根据 proof 重新生成预期 manifest 并逐项比对，
  不接收额外脚本或私改清单。最终包摘要看 dist/index.json，复验产生 textures.json。
  只交付两个小包不足以离线运行，还须提供 dist/store 的相应内容块。
- 未启用任何包时不改变图像。启用后使用 `vk.resource.overlay@1` 和
  `vk.wardrobe.texture@1` 的 `stream/actors/palactor/<目录>/<文件名>`；
  同一逻辑键沿用解析器选主，完整衣橱/角色包已有的同名贴图优先，随后才从贴图层查
  DDS、PNG，最后是原有资源链。原版骨架、动画、阴影 DFF 和原始校验不被重写。
  原版会明确请求某个 PNG 变体时仍仅按该 PNG 精确匹配。低内存策略沿用原生解码路径。

## 验证边界

`verify.py` 的第一阶段不启动引擎，验证签名、清单身份、路径、像素头/行、mip、
去重和 255 份逐字节映射；带四个额外参数时才验证真实签发的双包加载计划、CAS 清单和单包拒绝。
测试目标 pal4_portable_arena_source_loading_tests 在启用 PAL4_MOD_COMBAT 的 PC VK 开发构建运行：

```powershell
& $arenaTest --actor-textures $gameData $map "$converted/store"
```

此原生测试用离线验签产生的映射作只读传输夹具，核对每个块摘要，逐个走 ArenaSource 和真实
纹理解码器，并用本机 PALActor.cpk 的四位主角模型冷载检查材质请求；不替代签包测试。
场景和战斗的最终画面仍需在 PC、手机分别加载：原版、双卷、双卷加独立换装、停用后，
对照同地图/同机位。目录完整不等于原剧情一定访问了每一张材质。
