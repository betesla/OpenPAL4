# Android VK 离屏后处理探针

只为没有可用章节数据或窗口的测试环境提供独立证据。此目标没有被加入游戏、安装器或发布包。使用生产版包验签、着色器编译、图调度、Vulkan 资源分配与命令录制；用测试图替代场景，在无交换链设备上采用已有的直传附件布局（仅探针与 post_gpu.cpp 编译单元），不模拟窗口呈现。模拟器和软件 Vulkan 结果不代表物理手机、性能或章节验收。

1. 按 [后处理图说明](../../../../tools/mods/render/post-graph.md) 生成两个独立、已签名且在 PC 预演过的 `bloom`、`halation` 目录。各需 `library/*.p4mod`、`trust.json`、`profile.lock`。锁由 PC 产生，探针重新校验签名及包摘要并读取获选资源，不作另一份包选择。私钥绝不放入这两个目录。
2. 使用 `tools/mods/prepare.py` 准备的依赖目录和 `tools/mods/android/shaderc.ps1` 为指定 ABI 生成的静态库，单独配置本目录。例：

   ```powershell
   cmake -S game/tests/mods/post_probe -B $out -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake" "-DPAL4_MOD_DEPS=$deps" -DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-30 -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Release
   cmake --build $out --target post_probe -j4
   ```

3. 在隔离测试设备新建唯一的 `/data/local/tmp/` 子目录，只放入两组目录和 `post_probe`，以此为 cwd 执行。检查成功退出及 stdout 的 JSON：设备名称、类型（4 为 CPU）、驱动、两个与 PC 计划一致的 lockSha256、每图两帧、分配字节、顺序与提供者。无效绑定候选必须被拒绝、继续显示前一个正确结果；替换后结果不同；停用后恢复基线。四个 `.rgba` 文件均为 256×128 RGBA8，按文件原字节复核 SHA-256。取回证据后仅清理本次隔离目录。

以上 shell 方式不调用应用、不开启 Activity、不读写游戏存档。若 Vulkan 不可用，直接报告失败，不改用 CPU 图像算法作为等价证明。

## 自目标测试 APK

默认构建 ARM64。x86_64 模拟器请给 `build` 加 `--abi x86_64`，并先用 `tools/mods/android/shaderc.ps1 -Abi x86_64` 准备同 ABI 编译器。即使系统声明支持 ARM64 转译，也可能枚举不到 Vulkan 设备。两种 ABI 复用同一份原生代码，`PAL4_POST_APK=ON` 只在此独立目录中将原目标切换成静态 libc++ 的 JNI 动态库。没有游戏依赖或外部存储权限。

在 Windows 运行，`--out` 首次构建必须是一个新目录；SDK 使用 35.0.0 build-tools、Android 35、NDK 27.2.12479018、CMake 3.31.6，使用 JDK 17 和已准备好的 ARM64 shaderc。若工具不在默认位置，用 `--sdk`、`--jdk`、`--deps` 指定。输入 `--sets` 下除两个配置外需有 `identity.json`：`plans` 按配置名记录 PC 的 lockSha256；`inputs` 按包 ID 记录 `sha256`。构建只复制上述两份锁、信任表和三个指定签名包，另行生成一次性 APK 测试签名，不使用正式密钥。

```powershell
$script = 'game/tests/mods/post_probe/apk.py'
$lab = 'I:/PAL4/objs/mod-s4/p15'
python -B $script build --sets "$lab/gpu-sets" --out "$lab/probe-apk-01" --jobs 4
python -B $script run --out "$lab/probe-apk-01" --serial emulator-5586
```

`run` 核对 APK 哈希、独立随机包名及设备 ABI，拒绝已有包。它只安装自己的新测试 APK，执行指向自身的 instrumentation，在包内 cache/post 生成结果；通过 run-as 拉取 proof 和四份 RGBA，独立比对两组锁、SHA-256、顺序、来源、回退及复原后输出 PNG。执行结束时卸载本次成功安装的随机包并复查。若运行中断导致设备失联，使用本次输出目录的 `fixture.json` 与设备包名核对后只清理此次测试包。

`run-*/proof.json` 同时记录编译 ABI、系统 ABI 列表、native bridge 属性及实际 Vulkan 设备名和类型。安装成功并不保证转译器支持 Vulkan；需以实际回读验收，不能将转译或模拟器结果写成真机结果。
