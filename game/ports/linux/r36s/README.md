# OpenPAL4 — R36S VK 测试版

这是 ArkOS4Clone / RK3326 的实验性增量包，不能当作通用 PortMaster 包。
保留机上 r8 的 `pal4-test/lib` 和 `pal4-test/PAL4/gamedata`。将包内
`PAL4VK.sh`、`images/PAL4VK.png` 与 `pal4-vk/` 按原有层级放到同一个 ports 目录，另将本人的 OpenPAL4
运行时 UI 放在 `pal4-vk/ui/`（含 `layouts`、`fonts`、`sprites` 等）。
从 Ports 选择 **PAL4VK**。不覆盖旧 PAL4，设置和存档在
`pal4-vk/user/pal4/`，日志在 `pal4-vk/logs/`。包不附带原版资源、存档、驱动或 UI。

菜单图位于 `./images/PAL4VK.png`。使用自定义 `gamelist.xml` 的前端可在
`PAL4VK.sh` 条目中引用该图片；安装包不覆盖设备上的游戏列表。

## 运行条件

- 真机固件自带 `/usr/local/lib/aarch64-linux-gnu/libmali-bifrost-g31-rxp0-gbm.so`，
  直接导出 Vulkan 1.0.108，无常规窗口呈现支持。启动器只在进程私有的库搜索路径
  绑定该文件。不修改系统 ICD，不回退 GLES 或 CPU 渲染。
- SDL dummy 窗口负责输入，Vulkan 在 640×480 绘制，复制到 DRM card0 的
  XRGB8888 帧缓冲。需可用的 DRM master。退出后还原原先的 CRTC。
  单缓冲可能撕裂。SSH 后台诊断可指定 `PAL4_R36S_HEADLESS=1` 跳过显示，
  `PAL4_R36S_CAPTURE=/tmp/pal4.ppm` 每 60 帧保存一次，测帧时不要开启截图。
- 启动器默认 `PAL4_LOW_MEMORY=1`：场景及角色贴图长边限制 128，缩减 Vulkan
  历史缓存、上传暂存和额外几何副本，UI 不缩图。设置为 0 可测全分辨率，
  但大场景可能耗尽内存。其他平台默认不开此限制。
  全平台共用的像素快照、原生角色渲染数据精简和资源流读取不依赖此开关。
- 用 `--save-root /绝对路径/测试目录 --load-slot 71 --test-seconds 28` 可复测
  独立档（文件为测试目录下的 `save/71.dat`）。按 5 秒窗口记录帧率，排除载入。
  日志的 submit+wait+readback 包含 CPU 等待，不是独立 GPU 计时。

## 构建

使用 Linux 主机、CMake 3.26+、Ninja、aarch64-linux-gnu GCC、glslangValidator
和 ARM64 开发 sysroot（SDL2、SDL2_mixer、MPV、libdrm、Vulkan 头和链接库）。
在源码根目录执行：

```sh
cmake -S game/ports/linux -B build/r36s -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/game/ports/linux/r36s/aarch64.cmake" \
  -DPAL4_LINUX_SYSROOT="$SYSROOT" -DPAL4_R36S=ON -DBUILD_TESTING=OFF \
  -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG"
cmake --build build/r36s --target pal4-linux-vulkan -j10
cmake --install build/r36s --prefix "$PWD/build/ports" --strip
```

开发库与运行库 ABI 必须匹配。特别是该机使用 r8 内的定制 libmpv，不替换固件库。
