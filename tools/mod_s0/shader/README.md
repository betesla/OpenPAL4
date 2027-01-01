# S0.3：在目标进程组合并编译湿润材质

这是[实施手册 S0.3](../../../docs/architecture/VK-MOD系统实施手册.md)的独立 Windows 对照探针，不链接游戏，不创建窗口。输入只有 **stone.glsl** 和 **rain.glsl** 两个固定测试片段。进程读取片段、现场生成组合源码，通过 shaderc 库生成 SPIR-V，再由 Vulkan 计算管线写入 64×64 RGBA8_UINT 图像，复制到主机核对。不读预制 SPIR-V，不调用系统编译器子进程，不联网下载依赖。只接受报告为独显或集显的设备，不用 CPU 渲染结果顶替。

## 复现

从仓库根在 PowerShell 执行。需要 Visual Studio 2022 的 x64 C++ 工具、CMake 3.22+、Vulkan SDK（本机对照用 1.4.363.0，含 shaderc_shared 的头、导入库和 DLL）及带计算队列的硬件驱动。预先准备 SDK；以下不修改系统设置。其他机器按实际情况更换 SDK 及树外工作路径。并行额度由主代理统一调度。

~~~powershell
$env:VULKAN_SDK = 'H:\PAL4\builds\vulkan-sdk-1.4.363.0'
$lab = 'I:\PAL4\objs\mod-s0-lab\shader'
$env:TEMP = 'I:\PAL4\objs\mod-s0-lab\temp'
$env:TMP = $env:TEMP
New-Item -ItemType Directory -Path $lab,$env:TEMP -Force | Out-Null
$source = 'tools/mod_s0/shader'
$run = Join-Path $lab ([guid]::NewGuid().ToString('N'))
cmake -S $source -B "$lab\build" -G 'Visual Studio 17 2022' -A x64
if ($LASTEXITCODE) { throw 'configure failed' }
cmake --build "$lab\build" --config Release -j2 --target mod_s0_shader mod_s0_check_arm
if ($LASTEXITCODE) { throw 'build failed' }
& "$lab\build\Release\mod_s0_shader.exe" $source $run
if ($LASTEXITCODE) { throw 'shader probe failed' }
Get-Content "$run\report.json" -Raw | ConvertFrom-Json | Select-Object -ExpandProperty draws
Get-Content "$run\bad.log"
Get-FileHash "$run\*.ppm" -Algorithm SHA256
~~~

每次要求**不存在的输出目录**。仅退出码为 0 且本次新生成的 report.json 标明 pass 才通过。失败保留已有中间证据，错误输出到标准错误。输入必须使用受信任的测试片段；此程序没有对任意第三方 Shader 的沙箱或超时防护。

## 如何判断确实执行了新组合

| 次序 | 现场操作 | 必须看到 |
| --- | --- | --- |
| dry | 仅石材，进程内缓存为空 | 编译未命中，石材基准与 CPU 整数参考一致 |
| wet | 加入湿润片段，编译时常量 WET_LEVEL 在进程启动后生成 | 新源码、缓存未命中、输出与 dry 不同 |
| warm | 再交相同完整源码 | 命中内存中的 SPIR-V，不再编译 GLSL；新建 Vulkan 管线，RGB 等于 wet |
| bad | 在湿润片段追加故意的编译错误 BROKEN_RAIN | 拒绝该候选、缓存不增长，bad.log 中来源 2 表示 rain.glsl；用上一管线重新绘制，RGB 等于 wet |
| edited | 修好并将编译时常量加一 | 再次未命中，RGB 与 dry、wet 均不同 |

每次提交把递增帧号写进 Alpha。CPU 核对全部 4096 个像素的 RGB 与帧号，故意复用旧的拷贝也会失败。PPM 只保存 RGB，wet、warm、bad 三张的 SHA-256 应一致。组合源码保存为各次 .comp，数字源码编号 1 为 stone.glsl，2 为 rain.glsl，0 为公共入口。非缓存命中时生成编译日志。源码和 RGB 的 FNV-1a 仅用于记录对照，缓存直接比较完整源码；同一进程内编译器、选项和目标环境固定。常量变化特意模拟**源码变更**，不是建议在正式渲染器中为动态雨量逐帧编译。

反例：复制两片段到树外目录，把 rain.glsl 的 `s.roughness -= water;` 改为 `s.roughness -= 0u;`。即便着色器编译成功，输出也应因像素错误被拒绝，不能生成通过报告。不要改仓库内原片段。

## ARM64 交叉检查

同一份 [组合函数](compose.h) 也交给 [ARM 探针](arm/compile.cpp)。它在进程内用 glslang 15.1.0 生成三种变体并拒绝坏源码。构建时 CMake 3.27+ 下载带 SHA-256 校验的源码；已有同版解压目录可传 `-DFETCHCONTENT_SOURCE_DIR_GLSLANG=绝对路径`，运行时无需下载。以下是 WSL Ubuntu 示例，沿用[总入口](../README.md)的目录布局。

```bash
cd /mnt/i/PAL4/objs/mod-s0-lab
src=/mnt/h/PAL4/pal4_rewrite/tools/mod_s0/shader
cmake -S "$src/arm" -B gl-arm -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc -DCMAKE_CXX_COMPILER=aarch64-linux-gnu-g++ \
  -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64
cmake --build gl-arm --target s0-compile -j4
```

回到 Windows 运行 [run.py](../run.py)。它把 Windows 探针随机选到的湿润值交给 QEMU 中的 Linux ARM64 进程，读取两个源码片段，输出 `arm.spv`。先过 `spirv-val --target-env vulkan1.0`，再由独立的 [Windows 硬件回读程序](arm/readback.cpp) 检查第 17 帧全部像素；将预期湿润值加一必须得到 `pixel mismatch`。**只证明 ARM 进程能生成正确内容，最终执行 Shader 的是 Windows GPU。**

另行交叉链接 Switch ELF（非综合命令必需；沿用上面 WSL 的目录和变量）：

```bash
export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64
/opt/devkitpro/portlibs/switch/bin/aarch64-none-elf-cmake -S "$src/arm" -B gl-nx \
  -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build gl-nx --target s0-compile -j4
```

## 证据边界

- firstVerifiedDryMs 是从 main 开始到完成首张基准图验证与写出，包含初始化；各次 compileMs、readyOrRejectedMs、throughReadbackMs 从本次候选开始计时，后两项为**累计**墙钟耗时，含编译日志写入，非 GPU 时间戳。peakProcessBytes 是进程峰值工作集，不是显存占用。
- 只验证进程内 GLSL→SPIR-V 缓存，不清理驱动缓存，也未测跨进程缓存。对照运行未禁用主机网络，不等同于物理断网实测。探针同步等待队列空闲，再换管线；没有验证游戏内多帧并行、图形渲染、Q01 或设备丢失恢复。
- Android、Switch、iOS 等设备待测。须为目标端链接可在进程内运行的编译库、适配实例与设备创建、资源包读取和峰值统计；Apple 还要核对 MoltenVK 及可移植设备枚举。仅复制产物或换 Vulkan 驱动不能视作跨端通过。每个目标在断网、无应用缓存、新组合源码下独立取得五次回读和本机诊断。
