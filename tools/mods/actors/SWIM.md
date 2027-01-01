# VK 换装实测 · 柳梦璃 106 / 107

本地验证，不是外发许可或公开更新源。不要把作者素材、开发密钥、用户数据或原始包提交到 Git。只读取本机提供的试衣素材，**不加载 RW 代码、清单或钩子**。Windows VK 与 Android VK 独立试玩构建包含新资源桥；原 S8 验收副本不支持这个新命名空间，不能用其安装成功代替实际加载。设备端不用为每个包编译 DLL，但必须有支持这套协议的宿主。

## Android VK 独立试玩

沿用下文产出的同一份签名包，不为手机重新打包模型。仅用于本地测试；禁止把素材、
测试存档、APK 或签名私钥加入仓库。先准备好两份不同的 M01 试玩档 `10.dat` / `11.dat`
（分别为 106 / 107，放在 `$lab/select`），用空的树外路径暂存。`$deps` 为
`tools/mods/prepare.py` 准备的依赖根。以下在仓库根使用 Android 构建环境，SDK、NDK、
SDL 和 FFmpeg 版本同[安卓开发说明](../../../game/ports/android/README.md)。

```powershell
$trial = @('--package', "$lab/signed/1.1.0.p4mod", '--trust', "$lab/https1/offline-release/swim-trust.json", '--saves', "$lab/select")
# 可选：树外目录内的 106-device.png 和 107-device.png。仅作试玩入口预览，不进源码。
if ($previews) { $trial += @('--previews', $previews) }
python -B tools/mods/actors/android_trial.py @trial --stage "$build/assets"
if ($LASTEXITCODE) { throw "stage failed" }
# 上一步仅产生兼容输入；不要将该单包目录直接交给新版 Gradle。
```

将 `$build/assets/mods` 作为 [Android 多包准备](../android/README.md) 的旧版试玩素材输入，
通过多包目录构建及核验 APK。新版运行时不按此案例的包 ID 或模型白名单筛选。下方为历史单包版实测，不是新宿主的验收。

### Android 实机验收记录

0.1.38-mod3 管理页改为紧凑列表，点击行查看详情，启停在行尾操作。启动全部移回首页，
「更多启动」仅在包已启用且通过验签时开放 106 / 107。实测停用后入口不可用，恢复后可进入。
`index-contract/result.txt` 是 780×360dp 与 560×300dp 的 96 行离屏回归，非真实安装数量。

0.1.38-mod2 在 mod1 上原位升级，原有包和 10 / 11 档保留，使用相同的签名资源。
新版合约另验确认前取消、验签后文件变化、过期选择、双向回退、损坏备份拒绝及清理旧候选。
跳过启动直接进入普通游戏，不改 `active.json`；再次试玩时重新读取已启用的包。

SM-G9810 / arm64-v8a，`org.pal4.port.vkmods` 0.1.38-mod1，独立 SD 卡目录。
安装后回读 base.apk、包体和两档哈希一致；85 个原版 CPK 与来源逐项核对文件名、长度。
Launcher 选择 SD 卡，从「MOD 管理」进入 106，冷启后无需 Intent 参数即可进入 107。
两档均在石沉溪洞看到了换装，`PAL4Mods` 记录 122 项挂载，106 / 107 的本体及阴影
均命中 1.1.0。107 档也会预读 106，不能只看第一条命中。未覆盖 Android 战斗和特殊剧情。

真机 instrumentation 在缓存沙盒调用 `AndroidModsContract.run`，使用本地 ContentProvider
提供损坏包和同一签名的 1.0.0，验证安装、失败保留、停用后换版、重新启用、篡改拒绝、
卸载重启、重装不覆盖测试存档及损坏配置保护。未测试第三方文档选择器交互。
本机记录在 `I:\PAL4\objs\vkmodandroid`：`device-hashes.log`、`contract/result-final.txt`、
`trial106.log` / `trial107.log` 和 `106-device.png` / `107-device.png`。

## 从作者工程到实机

按[独立构建说明](../../../docs/architecture/VK-MOD开发版验收.md)准备 MinGW 宿主 `$vm`、MSVC 玩家 `$vk`、Clang、Node、TypeScript 和 Python（Pillow、cryptography）。以下路径使用绝对路径。`$src` 是只启用 pal4.base、带 library / profile.json / trust.json 的经典配置；`$fixture` 是私有 M01 10600 的 0 号档根；`$old`、`$new` 是两份授权的试衣素材 ZIP，`$lab` 是新的树外空目录。

```powershell
cmake --build $vm -j3 --target pal4_mod pal4_combat_host pal4_mod_tests pal4_physical_bridge_tests
cmake --build $vk -j3 --target pal4-windows-vulkan pal4_layer_snapshot_tests
$env:PAL4_MOD_CLANG=$clang
ctest --test-dir $vm -j1 --output-on-failure
$reader="$vm/pal4_mod.exe"
$key="$lab/local.pem"
node tools/mods/sign.cjs keygen $key
python -B tools/mods/actors/pack_swim.py --source $old --output "$lab/author/1.0.0" --version 1.0.0
python -B tools/mods/actors/pack_swim.py --source $new --output "$lab/author/1.1.0" --version 1.1.0
foreach ($v in '1.0.0','1.1.0') {
  python -B tools/mods/build.py "$lab/author/$v" "$lab/signed/$v.p4mod" --key $key --host $reader
  if ($LASTEXITCODE) {throw "build failed: $v"}
}
python -B tools/mods/manager/outfit_cycle.py --loopback --source $src --v1 "$lab/signed/1.0.0.p4mod" --v2 "$lab/signed/1.1.0.p4mod" --key $key --host $reader --output "$lab/https1"
& "$vk/pal4_layer_snapshot_tests.exe" $data $fixture "$lab/fixture2"
python -B tools/mods/actors/verify_swim.py --exe "$vk/pal4-windows-vulkan.exe" --data $data --fixture "$lab/fixture2" --receipt "$lab/https1/receipt.json" --output "$lab/plays"
```

`--loopback` 仅在独立 CLI 进程中临时监听 127.0.0.1 的随机端口，客户端只信这次证书，不改系统证书。实际请求目录、更新清单、分离签名、包体；下载前拒绝改动过的 feed。安装、验签、预演和激活走管理器后端，不是人工逐页点击。卸载保留历史配置和用户数据，最后一次重新从 HTTPS 下载 1.1.0 并激活。进程结束源随即关闭，回执 URL 不可作为永久更新地址。省略 `--loopback` 只做本地文件模式。

`receipt.json` 的 `reinstalled.root` 是最终配置，交接健康引擎时使用其中的 `lock.json`，传入含独立 10 / 11 号档的 saves 目录。参见 [管理器交接](../manager/INTEROP.md)。`play_outfit.py <管理器exe> 10` 或 `11` 通过同一个 `verified_game` 检查当前锁及私有分支，选择相应档。`--check` 每次重枚举 4K 屏，隐藏运行并检查实际加载日志，普通试玩不设置测试策略。模型变更须关闭并重新进入章节，不支持在播放中更换骨架。

## 包和引擎契约

- `actors/palactor/<模型>/<文件名>` 全小写，按逻辑键映射到 `content/<原始字节 SHA-256>.p4z`。先按原字节去重，P4Z1 为四字节 ASCII 标识、uint32 小端展开长度、zlib 数据。单成员原始/压缩均限 32 MiB，保留原 64 MiB 包上限，不重采样贴图。
- 原生解析器按模型目录要求同一来源的主 DFF 与阴影 DFF，禁止混配另一包的动作和私有贴图。整包由签名覆盖；宿主通过独立二进制响应返回，不经过 JSON 文本编码，不接收文件系统路径。读时限量解压。找不到覆盖键才查原 CPK；损坏的已声明成员报错，不悄悄用原版顶替。
- `ArenaSource` 的主模型、阴影、私有纹理和即时/延迟动作共用该入口。动作名仍以原版目录为准，未新增原版没有的动作。AMF 音效/事件和未覆盖资源沿用原版。本次共 122 个资源键、102 个去重成员，包括 106、107、106J15、106J16_J17。只对 106 / 107 进行了探索和普通战斗实机验证；不把打包或读取当作两段特殊剧情和全部动作的视觉验证。

## 本机回执

`I:\PAL4\objs\swim-vk`，源为 LM107 试衣资产 .30 和 .31。签名包 61,049,496 / 64,267,809 字节。`https1/receipt.json` 记录 HTTPS 请求、篡改拒绝及六个实际配置；`reject.json` 另验改动包体触发 install.integrity、即使替换预期散列仍触发 package.signature，安装索引未变。`health/verify-vk.json` 和 `handoff/evidence.json` 记录私有引擎健康检查及启用 107 的实际交接。

`plays/comparison.json`：两套模型各 6 个独立进程，原装、初装、升级、回滚、卸载、重装。固定探索与战斗待机帧在三组恢复对照中均为 0 像素差异。1.0.0→1.1.0 的 106 站姿变化 6280 像素、107 变化 6117。首轮对照发现命中帧会出现不同的特效粒子；保留命中图和像素差异，但恢复断言改用粒子发射前的第 206 帧，攻击另核验输入、随机数、来源、目标与 HP。实际两个目标均从 30 降到 18、19。`Review-Swim/index.html` 可选择状态对照；`Play-106.cmd`、`Play-107.cmd` 从本机私有管理器打开。
