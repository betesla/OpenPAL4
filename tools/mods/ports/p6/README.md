# VK 五作联合试玩

本机私有测试，不是正式发行版。PC 和 Android 使用同一组签名的 VK 包、外部块及激活锁；不加载 RW DLL。不将游戏数据、玩家档、派生素材、APK、私钥或手机日志加入 Git。工作树 `feature/vk-mod-s4`；测试应用 `org.pal4.port.vkmods.p6`，显示名「仙剑四 VK · 五作试玩」。

## 玩家路径

在启动器选择「更多启动」，不是在 MOD 管理页启动。以下存档只播种到测试应用 `files/mods/play/save`，启动器不会覆盖已存在的同名档。返回启动器即可换场景；禁用所属包时对应入口不可用。普通「启动游戏」不载入试玩档。

|入口|包版本|操作及已验证范围|
|---|---|---|
|[色关 · 帐里人](trial/README.md)（12）|0.1.6|须臾幻境·酒，带 99 坛，在池边按右下「交互」。手机到梦境切镜并确认新增配音；PC 胜利路线经 61003 回到 M10/10 财关 61005。不要直接改剧情号。|
|[花间宴](feast/README.md)（13）|1.2.11|倚栏歌榭，点「花间宴」→ 可选邀客 → 入座 → 点曲 → 点人 → 核价 → 付款。手机验证双人、600 文一次扣费，余额 49400，原档 50000，停演恢复。|
|[御剑飞行](view/README.md)（14）|1.1.0|狐仙居向前走几步，选第二项「御剑飞行」，大地图选可到达地点并确认。按住加速，松开恢复。真机 M13→Q03 落地，PC 另测 M13→Q04。|
|[霁月流萤](outfit/README.md)（10/11）|0.1.32|选 106 或 107 的预览卡。手机与 PC 都载入两档，手机已核对相应模型和阴影来自同一签名包。|
|[第一人称](view/README.md)|0.4.9|无需专用档。可探索时点顶部「第一人称」切换；接管镜头的场景结束后可收起 MOD UI 恢复切换。手机确认借用、头部遮挡和归还，PC 验证移除观察者而保留其他包。|

和 RW 的逐项差异见各自说明。五套功能不是全组合回归：没有宣称手机战斗全胜负分支、每个技能镜头、宴会所有人选和航线都验证过。

## 组装和重测

1. 先按各子目录说明转换作者提供的输入，使用同代隔离签名基包。按 [slots](slots/README.md) 生成 12、13、14；106、107 的 DAT 和预览来自已有私有测试素材。`feast3` 仅放升级后的包，`feast/store` 放 1488 个按 SHA-256 命名的原块，531066623 字节。用全新输出路径，勿用正式发布资产根。
2. 更新引擎镜像并检查历史 ABI，构建 `pal4_mod`、`pal4_combat_host`、PC VK 玩家和 Android 原生库。下例在独立工作树根运行，路径对应本轮本机测试。

```powershell
$o = 'I:/PAL4/objs/mod-s4'
$p = "$o/p6"
$cli = "$o/vm/pal4_mod.exe"
$live = "$p/feast/live3"
$assets = 'G:/vkm28/assetsP6/mods'
$tools = 'tools/mods/ports/p6'
python -B "$tools/stage.py" --cli $cli --seed G:/vkm28/assetsP3/mods --assets $assets --live $live `
  --slots "$p/slots/ready/save" --trial "$p/trial/v2" --feast "$p/feast3" `
  --view "$p/view/build1" --outfit "$p/outfit/release"
```

3. Android 使用独立的本地测试签名和应用 ID。启用 `pal4ModManager`，`pal4Assets` 指向上面 mods 的父目录。构建时不要跳过外部原生任务；校验 APK 中的 libpal4_android、libpal4_launcher、libpal4_combat_host 与 NDK 剥离调试符号后的文件一致。只安装 APK 不足以冷启动：在**初次启动前**为测试应用准备合法的 `PAL4/gamedata`、`PAL4/mods/openpal4/gamedatas/ui` 和 `files/mods/store`。已安装测试版可用 `python -B "$tools/push_blocks.py" $adb $serial org.pal4.port.vkmods.p6 "$p/feast/store"` 断点传块并全量回读。无需复制玩家存档或设置。
4. `trialProfile` 只用于首次安装、无旧数据且带隔离签名的目录。普通目录仍只启用基础包；升级不覆盖玩家选择，包变化须在管理器重新安装并启用。激活时从锁取完整资源归属，不再让 Java 与 JNI 各自筛选前缀。用已有 `view/observer` 独立包作为回归：该包没有 VFS 项，旧过滤方式会出现 `map::at`。本次 6 包 1983 项资源，PC/手机锁摘要 `47fce0854357e0d239bc0cd771202a88c648be6c09249f85f25046fa8ba24f9f`。
5. PC `play.py --slot 13 --banquet` 使用真实宿主动作、私有存档与 dummy 音频输出；其他四档去掉 `--banquet`。均需传 `--exe --data --assets --live --out`，每次用新目录。`view/accept.py` 热卸载测试的 `--base` 应为只移除第一人称的配置，不可同时卸载章节资源；纯原版另用 `p5/stock.py` 与历史同一基包比较，M01 第 45 帧差异 0 像素。
6. 真机先由「更多启动」走准备和启动路径。每场结束前分别保留 `files/vulkan-logs/runtime.log` 为 `device-{106,107,trial,feast,flight}.log`；两次造型测试另保留 `files/mods/last-session.json` 为 `device-{106,107}.json`。运行 `python -B "$tools/verify_device.py" --logs $p --live $live --apk "$p/PAL4-VK-Playtest-arm64.apk"` 核对包哈希、锁、实测事件和落地。脚本不操作手机。

旧 APK 的试玩卡片通过 catalog `trials` 数据声明 `owner`、`slot`、`title`、`hint` 和可选 `preview` 文件名；启动器不再按角色或固定槽号创建卡片。旧目录只有一个 `trial` 标记但缺少卡片时，兼容层从内置数字 DAT 文件推导通用入口（不推断封面）；若作者归属不唯一则不猜。未启用或未验签的包不显示试玩卡片。新 manifest `trials` 使用独立动态入口和分支，不依赖 APK 内置卡片。目录元数据纯 Python 检查：在本目录运行 `python -B -m unittest test_stage_cards`；Android 的实际显示和启动仍需统一构建及设备验收。
