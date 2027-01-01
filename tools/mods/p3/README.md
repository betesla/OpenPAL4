# P2 → P3 对照门禁与私有联调

P2.0–P2.10 的原验收见 [P2](../p2.md)。P3 是在相同验收上增加实际服务、逐帧命中、
有签名的官方基础包及双端启动交接，不是一个与 PC 不同的 Android 加载器。所有命令
在独立 worktree 根目录运行。测试数据、开发密钥、SDK、编译目录、APK 与报告放库外。

## 1. 生成与审计

需要两份配对的 SDK 与语义文件。目录含 functions.json、selection.json、inputs.json；semantic.json 可在同目录或其上一级，也可用 --semantic / --baseline-semantic 指定。运行环境采用 native_surface.py 的 Python 依赖（tree-sitter、tree-sitter-cpp），不构建目标。

```powershell
python -B tools/mods/p3/compare.py --baseline "$old/sdk" --sdk "$out/w" --out "$out/migration.json" --live
python -B tools/mods/p3/test_compare.py
```

- 校验每个目录和匹配的语义库字节摘要、选择表、输入哈希、已提供的镜像输出清单；如存在 native_sites.inc，复核编译表的 ID、V1 契约摘要、V2 模式和 token、旧指纹兼容列。--live 额外比对新 SDK 与当前 checkout，只在对应版本执行。
- 拒绝旧 ID、平台、V1 通道、反射 ABI、旧帧指纹、可替换能力或平台定义见证丢失。只允许有双端证据的单一受限来源扩展，旧观察签名必须保留在兼容名单。
- migration.gainedReplace 是**原有 ID**的增量，新增 ID 另见 migration.added，两者不是同一口径。generatorEvidence 是生成决策的证据来源，不等于设备执行证据。
- 更换 SDK 后须用 semantic_build.py 重新关联，不能只复制旧 semantic.json。完整采集、增量复用与首次生成见 [语义库](../weave/semantic.md) 和 [P3 生成说明](../weave/semantic_frames.md)。

## 2. 先证明原版和官方包等价

下例用 PowerShell 7、Python 3.11+，每条命令失败必须停止。`$out` 为本轮证据根，`$old/sdk`
是 P2 冻结目录，`$vm`、`$vk` 分别为按 P2 配置的宿主和 Windows VK 构建目录。
`$clang` 是能编译 Wasm 的编译器，`$key` 为库外测试签名文件。各编译顺序执行，合计不超过
10 个任务，不与软件渲染重叠。脚本新建的输出不要复用。私有目录、存档、密钥不打包发布。

~~~powershell
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$cli="$vm/pal4_mod.exe"; $exe="$vk/pal4-windows-vulkan.exe"; $official="$out/official"
$env:PAL4_MOD_SURFACE="$out/w"
$env:PAL4_SDK_SURFACE="$out/w/functions.json"
ctest --test-dir $vm -j1 --output-on-failure
& "$vk/pal4_windows_launcher_contract.exe"
python -B game/tests/mods/p3_oracle.py --baseline 99f3fe4d5
python -B tools/mods/combat/prepare.py --host $cli --clang $clang --root $official --key $key
python -B game/tests/mods/script_parts.py --official "$official/library/pal4.base.p4mod" --host $cli --clang $clang --key $key
python -B game/tests/mods/p3_rules.py $cli $official "$old/sdk/functions.json" "$out/w/functions.json" "$out/rules"
python -B game/tests/mods/p3_animation.py $cli $official "$out/uvprofiles"
python -B tools/mods/dev/test_engine_sdk.py
~~~

`p3_oracle` 用 g++ 分别构建 Git 基线和当前公式，逐项核对 12,288 组返回、读取顺序、随机数和别名写回。
真实签名调用是另一层：三套输入 official / observer / change 分别检查 768 组伤害与 1,280 次五灵步骤。
旧观察契约不能获得新增替换权。UV 使用真实 librw 材质，不以 mock 代替，构建见
[动画探针](../../../game/tests/mods/p3_animation.md)。服务格式见 [结构化服务](../services/structured.md)。

## 3. 同一套包分两条 Android 路线验证

1. **宿主 ABI**：准备只用于测试的 API 35 AVD。`$native` 直接包含 x86_64 的 pal4_mod、
   pal4_mod_p0_probe 和 libpal4_combat_host.so；`$uvpc` 和 `$uvnative` 是上述动画探针的
   两个构建根。`$libcxx` 取同 ABI 的 NDK libc++_shared.so。运行器核对 AVD 名称和序列号。
2. **APK / Launcher**：按 [Android P3](../android/README.md) 先以 `$official` 替换旧私有目录
   中的官方包，生成 `$mods` 和 `$out/android-proof`；再用 stage_probes.py 从完整 P2 夹具
   导出 `$out/fixture`。构建两个 ARM64 APK，运行 compare.py 和三个设备合约，日志输出到
   `$out/suite`。ARM 转译与 x86_64 原生运行都不能替代物理手机上的 GPU、性能和触屏验收。

~~~powershell
python -B game/tests/mods/p3_device.py --adb $adb --avd $avd --serial $serial --libcxx $libcxx `
  --host $cli --clang $clang --native $native --uvnative $uvnative --uvpc $uvpc `
  --official $official --rules "$out/rules" --uvprofiles "$out/uvprofiles" --out "$out/device"
python -B tools/mods/manager/verify_catalog.py --host $cli --catalog $mods --proof "$out/android-proof" --output "$out/catalog"
~~~

不得分平台重签。PC 管理器对照 13 个包、7 个公钥、10 份可解计划及 1 份冲突的完整候选；
设备端验证实际安装、冲突选择、回退和启用。服务用同签名输入跑 33 个请求，覆盖 5 代、
版本与模式拒绝、TS/Wasm 重绑、状态保留和失败不重放。

## 4. 真实玩家会话与汇总

先按 [P2 原版回归](../p2.md) 在 `$out` 生成对应文件，使用本轮 `w` 和 `fixture`，
保存 `native`、`cold`、`hot` 三次 M01 回执。另按 [存档隔离](../../../game/core/saves/layers.md)
用本轮生成的分支档运行 layer_hot.py，输出 `$out/layer-hot`。`$slot` 是只读 M01 原档副本，
`$data` 是合法导入的 gamedata，`$editor` 是 S3 编辑器构建目录。每次可见自动测试前重新枚举
3840×2160 测试屏，自动 `--play` 用 `PAL4_TEST_DISPLAY=1`，私有配置不得继承玩家屏幕。

~~~powershell
python -B tools/mods/manager/build_private.py --host $cli --exe $exe --catalog $mods --proof "$out/android-proof" `
  --save $slot --data $data --output "$out/manager"
$manager="$out/manager/dist/VKModManager/VKModManager.exe"
python -B tools/mods/manager/verify_vk.py --manager $manager --slot 0 --output "$out/game"
python -B tools/mods/manager/verify_world.py --manager $manager --proof "$out/android-proof" --output "$out/world"
python -B tools/mods/render/global_fixture.py --source $official --host $cli --key $key --output "$out/render" `
  --clang $clang --exe $exe --data $data
python -B tools/mods/dev/verify.py --rounds 1 --output "$out/mcp" --exe $exe --data $data --slot $slot `
  --host $cli --clang $clang --key $key --editor $editor --surface $env:PAL4_SDK_SURFACE --native 90b69e8cb5a76e14
python -B tools/mods/p3/verify.py --evidence $out --official $official --catalog "$out/catalog" `
  --device "$out/device" --apk $apk --suite "$out/suite" --manager "$out/manager" --game "$out/game" `
  --world "$out/world" --render "$out/render" --mcp "$out/mcp" > "$out/verification.json"
~~~

`verify.py` **检查现有证据，不会替你执行游戏**。只有退出码为 0 且 `verified=true` 才算通过。
它复用 `verify_p2.py --layer-branches`，另对照官方包摘要、APK 内字节、计划锁、引擎槽、
分支、真实帧、像素和设备回执。更换输入后不能沿用另一轮的测试日志。

本轮实测：原始日志 7 组、存档及预览 9 个、画面摘要 30 项一致。M01 原生与基础包均
197 → 176，热换后 172 并保留至回场。PC 受管档进入剧情 10600；独立世界 25 帧完成胜利、
拔插与分支回退。MCP 同一进程真实命中一次，坏候选恢复源文件和运行代。Q01 全局效果在
默认与降级配置分别改变 479,996 / 479,592 个像素，冷启动与重开一致，必需能力缺失时拒绝。
设备端两次收到伴生引擎就绪回执，错误版本未替换当前槽。以上不是全剧情通关或真机验收。
