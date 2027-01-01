# VK 版 MOD 系统 · 开发与验收

**P10 玩法接口：** [创作手册](ports/p10/README.md) · [增量数据](ports/p10/database/README.md) · [战斗决策与状态](ports/p10/battle/README.md) · [物品和配方](ports/p10/content/README.md) · [动态遭遇](ports/p10/world/README.md) · [冻结与双端复验](ports/p10/VERIFY.md)。

**P9 多人战斗与通用接口：** [PC / Android 机制、适用边界与冻结复测](ports/P9.md) · [持久队伍和交易](ports/p9/party/README.md) · [场内移动](ports/p9/control/README.md) · [衣柜](ports/p9/wardrobe/README.md) · [布局与媒体](ports/p9/media/README.md)。

**P4 真实作品回归：** [作品、分片与组合验证](ports/P4.md) · [场景私有资源](scene-timeline.md) · [剧情节点与异步动作](story/patches/README.md) · [MCP 画面验收](dev/visual.md)。

**引擎开放 P2：** [面向 MOD 系统的重构](../../docs/architecture/面向MOD系统的重构.md) · [P2.0–P2.10 复验](p2.md) · [接口服务](services/portable.md) · [会话对象](objects.md) · [双端语义库](weave/semantic.md)。

**P1.1–P1.8 共用引擎扩展：** [作者与维护者手册、复验和覆盖边界](p18.md) · [MCP / 类型生成](dev/engine_sdk.md) · [GPU 多遍后处理](render/post-graph.md) · [定制引擎构建与安装](engines/build_local.md)。

**PC / 安卓共用引擎扩展 P1：** [机制与验收](p1.md) · [底层函数与重编兼容](weave/README.md) · [角色与队伍](party.md) · [战斗框架](battle/README.md) · [场景时间轴](scene-timeline.md)。

**PC / 安卓共用引擎扩展 P0：** [接入与复现](p0.md) · [大资源与挂载](streams.md) · [引擎 Hook](engine-hooks.md) · [面板与输入](ui.md)。只验证机制，不内置作者作品。

**后续阶段：** [S2 物理普攻、四阶段 Hook 与 VK 同战热换](combat/README.md) · [S3 编辑器、MCP 与同场景回放](dev/README.md)。以下 S1 历史结果仍以装载为范围；`examples/pal4.base` 与 `combat/pal4.base` 是两个独立测试库的基础包，请勿混装。

[总手册](../../docs/architecture/VK-MOD系统实施手册.md) · [示例配置](examples/profile.json) · [作者编译](compiler.md) · [解析和错误码](resolution.md) · [语言适配](guest.md) · [管理器与编辑器](clients.md)

**2026-12-26：S1.1–S1.4 无界面验收通过。** Windows x64 与 WSL Ubuntu Linux x64 各自编译宿主，在独立目录安装相同的 6 个签名包，Linux ARM64 另用 QEMU 用户态执行。三份 `profile.lock` 字节一致，三套实例的激活、回退、调用链、模块结果、资源来源和负例诊断相同。对应主干工作区 `4ced9e94f` + 本批修改，不是已发布的播放器。

本阶段不改原游戏的启动路径、公式、渲染和存档。对象是**能真实执行包的无界面宿主**，不是游戏内战斗。`pal4.base` 是可编辑的最小基础包，未迁移仙四完整玩法；不包含付费素材。独立管理器与编辑器现在有只读命令入口，尚无图形管理页、MCP 或跨帧热更。

**构建归属复核：** 除上述三套独立构建外，另从 `game/core` 启用 `PAL4_MOD_HOST`，两个 CTest 也均通过。`tools/reconstruction/audit_target_sources.py` 对四套 `pal4_mod` 目标都查到相同的 7 个工程编译单元（5 个核心、1 个语言适配、1 个入口）。这不是正式播放器的目标清单。

## 本次验证了什么

| 卡片 | 实现 | 本轮验收 |
| --- | --- | --- |
| S1.1 | [包读取](../../game/core/mods/package.cpp)、[清单](../../game/core/mods/manifest.cpp)、[TS 前端](compile.cjs)、[C → Wasm](wasm.py) | 同一发现器处理基础包、脚本扩展、纯资源和替换世界。生成 `.d.ts`、`pal4.h`、函数目录与 TS source map。缺入口、重复 ID、越界、大小写别名和缺失资源均拒绝。 |
| S1.2 | [无 UI 解析器](../../game/core/mods/resolver.cpp)、[版本约束](../../game/core/mods/resolver_version.cpp)、[排序](../../game/core/mods/resolver_hooks.h) | 硬/软依赖、能力要求与降级、独占/多提供者、玩家选择、资源覆盖、函数签名和指纹校验。改变发现顺序和启用数组顺序，锁和冲突解释相同。 |
| S1.3 | [运行时](../../game/core/mods/runtime.cpp)、[JS / Wasm 适配器](../../game/app/mods/guest.cpp) | 先准备完整候选，成功后同步交换代次。13 次故障后旧实例的计数从 2 继续增长到 15，旧资源可读；修正后只增加一代。重复请求不重复注册；已过期的资源句柄被拒。冷启动按锁重放，初始化失败不覆盖磁盘锁。 |
| S1.4 | [打包器](build.py)、[CLI](../../game/app/mods/main.cpp)、[跨系统对照](verify.py) | 从另一路径和逆序 JSON 键重新构建 A，签名字节一致。管理器的提供者和资源差异、编辑器的两个 Hook 对应源码行与实际运行锁相符；两端给出相同冲突诊断。纯资源基础包实例数为 0。 |

本次留样锁 SHA-256：`eff449476d3c18a2b9c2c0a2122ce1d6fa293c6d5ed4d4f5077d4deed0d42766`。换签名密钥、修改输入源码字节或改配置会产生新锁；复现时比较**同一批签名包**，不要硬套该摘要。

### 读懂一次调用

[demo.c](examples/demo.c/src/main.ts) 只依赖接口 `demo.rules`。给 `query` 输入 10：

1. [A 的 TS](examples/demo.a/src/main.ts) 通过函数引用调用私有闭包 `adjusted`，得到 11。[D](examples/demo.d/mod.json) 的 `boost` 把 11 改成 14。
2. A 通过同包 Wasm 调用 [scale](examples/demo.a/src/math.c)，得到 28。D 的 `extra` 再改成 **33**。在优化前给内部函数插桩，宿主没有按包名编写分支。
3. 将 D 的 bonus 改为 4，结果为 **35**；移除 D 后为 **22**。同时拔掉 [demo.art](examples/demo.art/mod.json)，`ui/title` 的读取来源从扩展恢复到 [pal4.base](examples/pal4.base/mod.json)，实际字节也改变。
4. 将 A 换成纯 Wasm 的 [B](examples/demo.b/src/alternate.c)，不改 C 就得到 **30**。仍依赖 A 的 D 会明确不兼容，不把它的私有目标自动映射到 B。多实现测试另将两者注册到同一接口，模糊调用被拒，分别点名调用得到 22 + 30 = **52**。

## 在本机从零复跑

以下为仓库根的 PowerShell，目录可改。使用新建树外目录，按顺序执行，非零即停止。Windows 实测使用 MinGW-w64 GCC、CMake、Ninja、Python 3.14（工具最低 3.12）、Node 24/npm、NDK 的 Clang/wasm-ld。宿主不需要 Node 或 Clang；它们只在作者构建时使用。

~~~powershell
$s = 'I:\PAL4\objs\mod-s1'
$cc = (Get-Item (Get-Command mingw32-make.exe).Source).Directory.FullName
$clang = 'H:\PAL4\Tools\android\sdk\ndk\27.2.12479018\toolchains\llvm\prebuilt\windows-x86_64\bin\clang.exe'
$env:PATH = "$cc;$env:PATH"
New-Item -ItemType Directory -Force -Path "$s\temp","$s\tooling" | Out-Null
$env:TEMP = "$s\temp"
$env:TMP = $env:TEMP
$env:PYTHONUTF8 = '1'
python -B tools/mods/prepare.py "$s\deps"
Copy-Item -LiteralPath tools/mods/package.json,tools/mods/package-lock.json -Destination "$s\tooling"
npm.cmd ci --ignore-scripts --no-audit --no-fund --prefix "$s\tooling"
$env:NODE_PATH = "$s\tooling\node_modules"
cmake -S game/core/mods -B "$s\win" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DPAL4_MOD_DEPS=$s\deps" "-DCMAKE_C_COMPILER=$cc\gcc.exe" "-DCMAKE_CXX_COMPILER=$cc\g++.exe"
cmake --build "$s\win" -j4
$exe = "$s\win\pal4_mod.exe"
$root = "$s\release"
python -B game/tests/mods/fixtures.py $exe $root --clang $clang
$env:PAL4_MOD_FIXTURES = $root
ctest --test-dir "$s\win" --output-on-failure --no-tests=error -j1
~~~

`prepare.py` 校验固定源码摘要：QuickJS 2025-09-13、wasm3 0.5.0、nlohmann/json 3.12.0、Monocypher 4.0.2；TypeScript 5.9.3 由 npm 锁定。可预置对应归档离线准备。`fixtures.py` 要求全新输出目录，只在本地生成临时测试密钥（或显式 `--key`），变体位于单独目录，不能把它们混装到库里。未指定 `PAL4_MOD_FIXTURES` 时，原生 CTest 会在私有目录现场生成样例，需要同一作者环境并可设置 `PAL4_MOD_CLANG`。

也可在 `game/core` 的 CMake 配置中启用 `-DPAL4_MOD_HOST=ON -DPAL4_MOD_DEPS=... -DBUILD_TESTING=ON`，单独构建 `--target pal4_mod pal4_mod_tests -j4`，测试用 `ctest --test-dir 构建目录 -R '^pal4_mod_' --no-tests=error -j1`。默认关闭，不把新依赖加入现有播放器。

### 上手使用

~~~powershell
$lib = "$root\library"
$trust = "$root\trust.json"
$profile = "$root\profile.json"
$lock = "$s\profile.lock"
& $exe catalog $lib $trust
& $exe inspect "$lib\demo.a.p4mod" $trust
& $exe plan $lib $trust $profile
& $exe apply $lib $trust $profile $lock
& $exe replay $lib $trust $profile $lock
python -B launcher/tools/mod_preview.py $exe $lib $trust $profile $lock
python -B I:/PAL4/projects/pal4_editor/tools/vk_mod_inspect.py $exe $lib $trust $profile $lock
~~~

- `catalog`、`inspect`、`plan` 不启动 VM。`plan` 的可选最后参数为旧锁提示；返回 `functions`、`capabilityTable`、`lock`、`lockSha256`。`profile.capabilities` 是宿主输入，不是 MOD 自己授予的权限。
- `apply` 首先准备实例，成功后同目录替换锁，已有锁仅作为偏好。`replay` 重新发现、校验并要求严格复现，不落盘。二者均为单次冷启动，用于验证配置；持久进程使用 `session`。成功 `{ok:true,data:...}`，失败 `{ok:false,error:{code,package,field,message,details}}`。
- 例：同一进程依次启用、调用、定位资源和停用，第一行为协议握手。每条请求一行，单条失败不结束会话。可把前次 `resource` 返回的完整对象作为 `read` 请求的 `handle`，获取实际大小和摘要。`activate` 也接受 `lock` 做严格复现。`status` 返回当前代、锁及实际加载模块。

~~~powershell
@(
  '{"op":"activate","request":"r1","profile":{"base":"pal4.base","enabled":["demo.a","demo.art","demo.c","demo.d"]}}'
  '{"op":"call","id":"demo.c","function":"query","value":10}'
  '{"op":"resource","key":"ui/title"}'
  '{"op":"stop"}'
) | & $exe session $lib $trust
~~~

更完整的[连续演示](examples/session.jsonl)：`Get-Content tools/mods/examples/session.jsonl | & $exe session $lib $trust`。第 4 条请求故意在保留 D 时撤掉 A，应看到一次 `dependency.missing`；旧代仍返回 33。移除 D 后 B 成功接管、返回 30，标题来源恢复成基础包。会话可在单条错误后继续，调用方须逐行检查 `ok`，不能只看进程退出码。

### 单独制作一份包

~~~powershell
node tools/mods/sign.cjs keygen "$s\dev.pem"
python -B tools/mods/build.py tools/mods/examples/demo.a "$s\demo.a.p4mod" --host $exe --key "$s\dev.pem" --sdk "$s\hints-a" --clang $clang
~~~

`keygen` 只做一次，拒绝覆盖。输出公钥，私钥不进包。测试信任表是由宿主提供的 `{"包ID":"32字节公钥的小写十六进制"}`，按已确认来源录入；不能自动信任包自报的密钥。运行时把验证过的文件留在内存，不再次打开路径取脚本。`.p4mod` 是无压缩单文件：`P4MOD1\r\n`、小端 u32 项数、按 ASCII 路径升序的成员（两个小端 u32 长度、相对路径、内容）、末尾 64 字节 Ed25519 签名覆盖前面所有字节。锁的包摘要覆盖包含签名在内的整个文件。发布只收明确引用的源码、编译产物、来源映射、SDK 与资源，不遍历整个作者工程。

格式 1 限单包 64 MiB、4096 项、目录最多 512 包且总量 256 MiB，路径使用可移植 ASCII 子集，文本内容可为 UTF-8。逻辑资源键小写，指向 `content/` 或 `shaders/`。同目录同一 ID 仅一份，版本约束见解析说明。S1 只对可信本地作者启用，签名不代表运行安全；Wasm 纯循环尚无硬指令预算。大资源分发、权限与作者信任 UI 属于后续阶段。

### 第二个系统和 ARM64

WSL Ubuntu 的 bash，沿用上述目录；**不重跑作者编译器**。ARM64 为附加验证，需交叉 GCC/G++ 及 qemu-user-static。

~~~bash
cd /mnt/i/PAL4/objs/mod-s1
src=/mnt/h/PAL4/pal4_rewrite/game/core/mods
export PAL4_MOD_FIXTURES="$PWD/release"
cmake -S "$src" -B linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DPAL4_MOD_DEPS="$PWD/deps"
cmake --build linux -j4
ctest --test-dir linux -j1 --no-tests=error --output-on-failure
cmake -S "$src" -B arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release -DPAL4_MOD_DEPS="$PWD/deps" \
  -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
  -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc -DCMAKE_CXX_COMPILER=aarch64-linux-gnu-g++ \
  '-DCMAKE_CROSSCOMPILING_EMULATOR=qemu-aarch64-static;-L;/usr/aarch64-linux-gnu'
cmake --build arm64 -j4
PAL4_MOD_QEMU=aarch64 ctest --test-dir arm64 -j1 --no-tests=error --output-on-failure
~~~

在 PowerShell 执行对照，`--output` 必须不存在。未执行 ARM64 时可省最后一个目录。每个 session 目录保留独立安装和每次完整回执，`latest.json` 指向最近成功的一次；确保本轮三次 CTest 都先通过。

~~~powershell
python -B tools/mods/verify.py --host $exe --fixtures $root --editor I:/PAL4/projects/pal4_editor/tools/vk_mod_inspect.py --output "$s\verified" "$s\win\session" "$s\linux\session" "$s\arm64\session"
~~~

## 不可越过的验收边界

- S1 的稳定函数键是包名、模块、词法作用域和签名；实现指纹另锁。旧的 `modAfter` 调用点只覆盖同步 After。S2 作者前端会对支持的函数生成包含原函数体的调用点；不把旧产物当作支持完整四阶段的包。
- 一代只在同步操作间切换。失败保留旧实例和资源；成功切换后旧句柄失效，不跨会话复用。尚无跨帧迁移、原版战果事务或多人写锁保障。
- S2 在独立 VK 构建中对照 [S0 的 M01 留样](../mod_s0/combat/m01.json)。S3 才接编辑器实时预览和 MCP。本次没有移动端、Switch 或 iOS 真机结论。
