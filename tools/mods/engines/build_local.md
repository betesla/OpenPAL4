# P1.8 本地可信引擎构建与系统安装

`build_local.py` 是作者本机受信任的原生构建流程，不是普通 MOD 的 VM 功能。它验证
明确 commit 与 patch SHA、建立独立 worktree、执行调用者提供的 argv 构建计划、封装并
以本地 Ed25519 私钥签名；不联网发布。构建计划可执行任意用户权限的程序，必须自行
审阅；隔离目录不是安全沙箱。生成失败的工作目录保留以便诊断，不会覆盖已有目录。

## 输入与命令

计划 JSON 中 commands 是参数数组，不通过 shell；`{source}`、`{build}` 分别替换为
专用源码和构建目录，artifact 是相对构建目录的路径。例如（仅示意，具体工程构建
参数由构建者提供）：

```json
{"commands":[["cmake","-S","{source}","-B","{build}","-G","Ninja"],
             ["cmake","--build","{build}","--parallel","10"]],"artifact":"install"}
```

```powershell
python -B -m tools.mods.engines.build_local --repo $repo --commit $commit --patch $patch --patch-sha256 $sha `
  --plan $plan --key $privatePem --output $newDir --target windows --publisher test/engine `
  --release 1.2.3 --abi 1.0.0 --arch amd64 --entry engine.exe --capabilities combat
```

Windows artifact 为已准备好的独立目录（含 PE 和必要运行资源）。输出 `candidate/`
中的 manifest.json、manifest.sig 和 ZIP 可用现有 `EngineStore.trust/install/activate`：
先独立确认返回的 publicKey，再明确允许 native 信任；激活时给出匹配 profile.lock，
实际 VK 健康探针另需 `mod_root`。安装不等于健康试启，试启不等于完整游戏验证。

Android artifact 为 APK 文件，增加 `--target android --android-cert <64位小写证书摘要>`
`--apksigner <Android SDK apksigner> --apkanalyzer <SDK apkanalyzer>`；其余公共参数
仍需填写，当前 `--arch`/`--entry` 对 Android 不生效。必须自行构建并签好 APK；
该工具运行 SDK 工具校验其签名、包名 `org.pal4.port.vkmods` 和 versionCode，然后
生成 Ed25519 签名的本地候选。AndroidStore 可用独立信任库登记和校验本地候选，
但登记状态不是系统安装状态。候选 APK 由玩家传至设备后，在 MOD 管理页来源诊断
选择“安装本地定制引擎 APK”；只允许独立测试包自身、相同 APK 签名且 versionCode
更高，随后交给 Android PackageInstaller 的系统界面确认。OS 仍会执行完整 APK 验签。
**不会**加载 MOD 携带的 native 库，也不会覆盖正式包 `org.pal4.port`。
Android 不支持本流程自动降级；切回旧版不能通过自动卸载/重装完成，因为这可能
删除应用数据，需用户先备份并由系统允许的流程操作。当前没有 Android 健康回滚槽。

直接 ninja/make 必须明确 `-j1` 至 `-j10`，Gradle 必须传 `--max-workers=1` 至 `10`；
CMake 使用 `CMAKE_BUILD_PARALLEL_LEVEL=10`。构建命令由受信任的作者提供，此检查不能
限制其自行启动的其他进程。禁止把私钥或凭据放在命令参数、计划或源码补丁中。

## 验证边界

```powershell
$env:PYTHONPATH='I:\PAL4\objs\mod-s0-lab\weave-deps'
python -B -m unittest discover -s tools/mods/engines -p test_build_local.py -v
```

测试在临时 Git 仓库中运行模拟命令，Windows 使用本机 Python PE 验证真实 EngineStore
签名安装但不启动游戏；Android 使用模拟 APK 检查器，不证明 APK 可安装。真实验收需
主代理以真实源码和补丁、真实编译命令及独立密钥生成候选；Windows 运行
`verify_vk.py` 检查签名、真实 provider 健康、失败和回退；Android 用真实 SDK 工具
验 APK，确认独立包名、证书、版本及保留存档，再在测试设备通过系统安装 UI 观察
拒绝错误签名/包名/旧版及成功安装，另测游戏实际加载。没有进行发布。

## 本地真实产物验证（本次）

`I:/PAL4/objs/mod-s4/p1/local-engine-verification/validation.json` 记录：用已编译的 P1 VK
播放器和运行依赖打包两个仅版本元数据不同的候选，真实 EngineStore 安装、两个私有
MOD 分支的 provider 健康探针及回退到第一槽通过。该实验使用临时 Git 仓库的示例
patch，两个候选是**同一 exe**，不证明不同源码补丁各自构建成功。

同次将现有 Android APK 用 SDK apksigner 验证 v2 签名，以 apkanalyzer 验证包名
`org.pal4.port.vkmods`、versionCode 40，并登记签名候选；该 APK 使用 Android Debug
证书。未对实体设备安装、未测试系统安装 UI，且该旧 APK 不包含本次新写的管理界面。
无新编译、无公网发布。

## 不同源码补丁的独立编译验收

```powershell
$env:PYTHONPATH='I:\PAL4\objs\mod-s3\sdk'
python -B -m tools.mods.engines.accept_custom --output <全新私有目录> --compiler D:\Coding\Cygwin\bin\g++.exe
```

仅创建临时示例 Git 项目，依次使用两份真实补丁、各一次单作业编译；验证运行身份、
两个 exe SHA-256 不同、安装槽内文件与对应产物一致，并实际执行两次健康检查及回退。
不是 PAL4 工程构建，也不证明设备或渲染。此次实际回执在
`I:/PAL4/objs/mod-s4/p15/custom/acceptance.json`，两份运行身份分别为 1 和 2，检查通过。
