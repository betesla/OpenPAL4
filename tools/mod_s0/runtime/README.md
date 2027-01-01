# S0.2 同一份 TS + Wasm 包，两个解释器、两个架构

验证的是**构建工具在优化前保留内部调用点**，不是运行时自动识别任意已优化二进制。没有修改 VK 游戏或接入 S1 包管理器。只运行本目录的可信样例；临时容器不是面向玩家的格式，未设计不可信代码隔离、签名或执行预算。

| 角色 | 做什么 |
| --- | --- |
| [rules.ts](rules.ts)、[rules.c](rules.c) | 原始函数没有显式 Hook 调用。包含私有直调、引用调用、递归和捕获外部变量的函数。 |
| [pack.cjs](pack.cjs) | TypeScript 编译器先检查类型，给目标函数返回值插入调用点，再用 Terser 压缩；Clang 从 AST 找出内部函数，在编译到 Wasm 前插桩，开启 `-O3 -flto --strip-all`。仅两个 Wasm 函数导出：分派入口和处理 TS 的观察者。 |
| [host.c](host.c) | 宿主只嵌入 [QuickJS](https://bellard.org/quickjs/) 与 [wasm3](https://github.com/wasm3/wasm3/tree/v0.5.0)。TS 私有返回值送入 Wasm，Wasm 私有返回值经导入送回 JS。不使用 Node、浏览器、WASI 或宿主原生 JIT。 |
| [verify.py](verify.py) | 同包四次独立启动，逐项核对输出、12 个事件的顺序与参数、5 个声明位置、主动报错后的恢复和停用后的结果，另验截断文件被拒。比较 JSON 值而非平台换行符。 |

固定样例的未启用结果为 `[10,10,6,21,9,9,6]`，启用后为 `[33,33,48,46,119,119,736]`。这不是仙四伤害公式。闭包样例应返回 46；三层递归需三次命中；故意让 TS 抛错后同一进程下一次调用得到 119。

### 额外实验：同进程切换两版 TS 与 Wasm

打包器在树外同时生成 A（`rules.p4s0`）与 B（`edited/rules.p4s0`）。B 的 TS 防御值改为减 4、C 护甲值改为减 5；两个语言的编译产物都必须变化。验证时保留这对文件的相对位置。`verify.py` 除常规双跑，还在每个架构启动**一个** `s0-runtime --swap` 进程，按下表依次试装。每个实例独有两个 VM 和回调上下文；候选初始化并检查入口后，才切换并释放旧实例。

| 候选 | 生效代 | 该实例调用序号 | TS / Wasm 结果 |
| --- | ---: | ---: | --- |
| A | 1 | 1 | 33 / 119 |
| 损坏的 Wasm | 1 | 2 | 33 / 119 |
| 初始化抛错 | 1 | 3 | 33 / 119 |
| B | 2 | 1 | 31 / 115 |
| 缺少入口 | 2 | 2 | 31 / 115 |
| A | 3 | 1 | 33 / 119 |

`*-swap.json` 每行数据依次为代次、是否接受、调用序号、两个返回值。坏候选只销毁自己的 VM，旧实例计数继续增长，排除重启旧包冒充回退。新代重置计数，**没有迁移进行中动作**。这是同步调用之间切换已构建包，不是文件监视、游戏帧内换代或编辑器端到端热更新。

## 复现：Windows 与 WSL ARM64

前置：Python 3.12+、Node/npm、MinGW-w64 GCC、CMake、Ninja、带 wasm32 后端和 wasm-ld 的 clang（这里用 Android NDK 27.2）。在仓库根使用 PowerShell。所有下载和构建在树外，`$lab` 选一个新的工作目录。下例各次构建依次运行；命令非零先停止并查明原因。

```powershell
$lab = 'I:\PAL4\objs\mod-s0-lab'
$runtime = 'tools/mod_s0/runtime'
$clang = 'H:\PAL4\Tools\android\sdk\ndk\27.2.12479018\toolchains\llvm\prebuilt\windows-x86_64\bin\clang.exe'
$cc = (Get-Item (Get-Command mingw32-make.exe).Source).Directory.FullName
$env:PATH = "$cc;$env:PATH"
New-Item -ItemType Directory -Force -Path "$lab\tooling","$lab\temp" | Out-Null
$env:TEMP = "$lab\temp"
$env:TMP = $env:TEMP
python -B "$runtime/prepare.py" $lab
Copy-Item -LiteralPath "$runtime/package.json","$runtime/package-lock.json" -Destination "$lab\tooling"
npm.cmd ci --ignore-scripts --no-audit --no-fund --prefix "$lab\tooling"
$env:NODE_PATH = "$lab\tooling\node_modules"
node "$runtime/pack.cjs" "$lab\package" $clang
cmake -S $runtime -B "$lab\host-win" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DS0_DEPS=$lab" "-DCMAKE_C_COMPILER=$cc\gcc.exe"
cmake --build "$lab\host-win" -j4
```

`prepare.py` 只获取两份固定摘要的上游源码。如果已经放入同名归档，校验通过后直接解包。npm 缓存齐备时可在 `ci` 加 `--offline`。宿主编译与 MOD 打包是两件事：后续平台只编译宿主，始终传入刚生成的同一个 `rules.p4s0`。

在 WSL Ubuntu 上使用交叉工具链与 `qemu-aarch64-static`。下例是 bash 命令，使用上面的盘符布局。

```bash
cd /mnt/i/PAL4/objs/mod-s0-lab
src=/mnt/h/PAL4/pal4_rewrite/tools/mod_s0/runtime
cmake -S "$src" -B host-arm -G Ninja -DCMAKE_BUILD_TYPE=Release -DS0_DEPS="$PWD" \
  -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64
cmake --build host-arm -j4
```

回到仓库根的 PowerShell。输出目录须不存在，避免拿旧回执当成本次证据。

```powershell
python -B "$runtime/verify.py" "$lab\package\rules.p4s0" "$lab\host-win\s0-runtime.exe" --arm "$lab\host-arm\s0-runtime" --output "$lab\runtest"
```

可暂时去掉 `--arm` 只做本机测试，不能据此判跨端通过。ARM64 是异架构 Linux 机器码经 QEMU 用户态执行，不是真机，也不能据此推断设备耗时。

## 另两份交叉构建

Android：同一工程增加 `-DCMAKE_TOOLCHAIN_FILE=<NDK>/build/cmake/android.toolchain.cmake -DANDROID_PLATFORM=android-26 -DANDROID_ABI=arm64-v8a`，使用独立目录，不带 MinGW 编译器参数。只产出 Android 原生测试可执行文件，不是 APK。

Switch：沿用上面 WSL 的当前目录和 `src`，使用 devkitPro。newlib 有 `malloc_usable_size`，但要显式含 `malloc.h`；没有 `tm_gmtoff`，在树外生成的 QuickJS 源副本中改走其现有的标准时间函数后备路径。源码归档和包不改变。产出 ELF，只验证编译链接，未做主机入口、NRO 封装、设备文件系统和性能验收。

```bash
export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64
/opt/devkitpro/portlibs/switch/bin/aarch64-none-elf-cmake -S "$src" -B host-nx \
  -G Ninja -DCMAKE_BUILD_TYPE=Release -DS0_DEPS="$PWD"
cmake --build host-nx -j4
```

## 尚未证明

当前仅处理命名的一元数值 TS 函数和单条 return 的 C 静态函数，演示 After。以声明顺序生成的 ID 仅在**本次构建**内有效，位置映射到声明行而非通用调试映射。未覆盖所有语言前端、任意闭包、Before/Around/Replace、跨帧热更新、真正冷路径开销和嵌套跨 VM 重入；当前主动拒绝观察者递归进入同一个 Wasm 实例。运行时组合用于验证可行性，不等于正式选型。
