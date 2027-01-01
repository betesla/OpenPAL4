# VK 源码函数 Hook：发布契约与重编

普通 MOD 只交付一次签名的 TS / Wasm 包。编译器地址、函数 RVA、调试符号、行号、绝对检出目录、
优化选项、函数体与形参名称都不进目标键。引擎在编译前把带 ID 的调用点写进**隔离副本**。
不加载作者的 DLL/SO，不在运行时扫描机器码。适合在官方语义接口尚不够用时选定具体实现。

## 作者：查一次，随包锁定

从目标引擎 SDK 获取 `functions.json`。先按函数名查，再选精确的重载和通道：

```powershell
python -B tools/mods/weave/find_site.py $catalog PackageMemberStream::Seek --shared
python -B tools/mods/weave/find_site.py $catalog 7fb20c031a359fe7 --channel arg0 --handler seekOffset
& $hostcli engine-describe '@engine/native::7fb20c031a359fe7.arg0(i32)->i32'
```

将第二条输出的对象加入 `mod.json` 的 `hooks` 数组；第三条可向实际宿主核对指纹。示例仅为探针：

```json
{"target":"@engine/native::7fb20c031a359fe7.arg0(i32)->i32","phase":"before","handler":"seekOffset",
 "fingerprint":"20a55046c5272db2e7efd1a098463826be60f498b9f24d83ea486ca672853eb2"}
```

```ts
function seekOffset(position: number): number { return position === 71337 ? position + 11 : position; }
```

构建、验签、选择冲突和停用沿用 [P0](../engine-hooks.md)。`engine-list` 只列常驻语义入口；
`plan.engineFunctions` 另列本次选中的原生通道，避免每次打开管理器都加载整个 SDK。
`--shared` 表示两套输入图都含这个文件，不保证条件编译分支被选中、模板被实例化或调用实际发生。
应用后查 `status.engineHits` 和 `engineFailures`，并以实际行为验收，不要把目录数量当作命中数量。

| 通道 | 参数及返回约定 |
|---|---|
| enter / exit | 观察进入、退出。进入传 0；退出传异常展开标志，返回值丢弃。构造/析构仅覆盖函数体，不改变对象生命周期。 |
| argN | 原始形参顺序，0 起。变换可写的算术值参数；不暴露地址、指针、引用或对象内存。 |
| replace | 必须选 `phase: replace`。输入 0；成功才跳过原体，数值函数采用返回值，void 忽略返回值。多替换由玩家选择，VM 抛错不跳过原体。 |
| result | 对正常返回或替换后的返回值做变换；异常展开时不伪造结果。 |

每条通道独立使用旧版 before/around/replace/after 组合器。`modNext` 继续的是**该通道**
的数值链，不是持有原 C++ 栈的任意 continuation。i32 传有符号数，u32 传字位，f32 传 IEEE 位；
更宽整数仅处理单槽可无损表示的值，double 仅处理能精确往返 f32 的有限值。不能表示的入参/结果原样保留，
越界、非法布尔或非有限输出不写回。返回宽类型的替换只可生成一个槽能表达的值。
处理器运行在已绑定宿主的游戏线程；未绑定线程、VM 回调内部重入和常量求值走原路径。
不要在每顶点、每像素或实时音频循环中调用脚本。对必须改变 C++ 类型布局、复杂返回、
宏生成函数、线程模型或图形后端的需求使用[可信定制引擎](engine_patch.md)，这种引擎仍须分平台编译。

## 引擎：同一份目录、两套独立构建

需要补齐原始解析器跳过的定义时，先看 [P1.1 Clang 语义复查与覆盖差异](clang.md)。
已经发布这些站点的引擎重编时需继续传入同版源码的 `--clang-report`，否则基线会报告站点丢失。

1. Python 3.11+ 安装 `tree-sitter==0.25.2` 与 `tree-sitter-cpp==0.23.4`。
   按 [P0](../p0.md) 首先构建 PC 和 Android 的 MOD 目标，获得真实 Ninja 输入和依赖文件。
   `$vk`、`$r` 分别是含 `build.ninja` 的 PC VK、Android ABI 构建目录，不是 APK 路径。
2. 使用独立、空的 `$surface`，在同一源码版本合并输入。每次新增/移除文件、切换平台条件后重新采集。
   工具限定第一方游戏源文件；测试、第三方、脚本宿主和 MOD 桥不做递归插桩。
3. **先**给 CLI、Windows 引擎配套的宿主 DLL 传入同一个 `-DPAL4_MOD_SURFACE`，**再**构建播放器。
   Android 的游戏、JNI 解析器和宿主也应使用同一个目录。不开选项的普通版不声明这些原生目标。
   设置环境变量仅用于初始化新 CMake 缓存；已有缓存应显式传 `-D`，不要把不同 SDK 的宿主混装。

```powershell
python -B tools/mods/native_surface.py --pc $vk --android $r --ninja $ninja --out $surface
cmake -S game/core/mods -B $vm "-DPAL4_MOD_SURFACE=$surface"
cmake --build $vm -j8 --target pal4_mod pal4_combat_host pal4_mod_p0_probe
cmake -S game/ports/windows_vulkan -B $vk "-DPAL4_MOD_SURFACE=$surface"
cmake --build $vk -j8 --target pal4-windows-vulkan
& $cmake -S game/ports/android/app/src/main/cpp -B $r "-DPAL4_MOD_SURFACE=$surface"
& $cmake --build $r -j8 --target pal4_android pal4_launcher pal4_combat_host
```

`check_surface.py` 在构建前检查原件、生成件与目录哈希。过期时不允许静默编译旧副本。不要编辑生成件。
不变的源码可以直接增量编译；只改了现有文件时重新生成：

```powershell
python -B tools/mods/native_surface.py --selection "$surface/selection.json" --out $surface
```

### 发版与迁移

- 每次发布把 `functions.json` 和输入图与引擎版本归档。在**新**输出目录构建时必须显式传入上次发布的
  `--baseline <旧 functions.json>`。已有输出目录默认用上次目录作基线。无基线的全新目录无法推断历史。
- 初始 ID 是相对源码路径、限定作用域、规范化参数和返回声明的 SHA-256 前 64 位。按 ID 绑定，
  另用 SHA-256 校验通道、参数/返回声明和 ABI 版本。碰撞被拒绝；同文件条件分支的同签名合并能力交集。
- 改名或移动：先在新临时目录预览；维护者核实行为等价后通过 `--ids aliases.json` 传
  `{"新autoId":"旧id"}`，与旧基线一起重新生成。后续目录继承这个映射，作者不用改包或重新签名。
- 删除、类型/通道不兼容或丢失平台：生成 `breaking.json` 并拒绝发布，不用最近函数名猜测。
  维护者保留兼容适配函数和旧 ID，或显式发行不兼容的新 ABI。语义变化（秒改毫秒、同类型参数对调、
  typedef 底层含义变化）不可能靠签名自动识别，必须用行为测试把关或更换 ID。不得仅为通过校验而覆写指纹。
- `skipped` 明列无用户定义函数体的 default/delete、无稳定外部作用域或解析不确定的位置。
  这不是完整的编译器 AST，也不承诺所有平台机器指令都能由脚本替换。新增 ABI 时按 [P1 验收](../p1.md)
  对旧签名包重编复测，不能重新打包后宣称兼容。

### V2 类型与帧兼容门禁

`--baseline` 和输出目录中已有的 `functions.json` 执行同一检查。已经发布过 V2 的版本重建时继续传
`--typed`。旧 V1 目录不含 `types`，允许首次新增反射；检查不改变站点 ID、指纹算法或目录结构。

| 原有接口 | 拒绝发布的变化 |
|---|---|
| V2 帧 | 帧消失、指纹/目标改变，或 owner、阶段、替换能力、位置参数类型/写权限、返回类型变动。即使 V1 契约相同也检查。 |
| 反射类型 | 删除、改限定名、撤销原有 factory。文件移动不算类型改名。 |
| 字段 | 删除、改名、类型或写权限变化。访问按字段名，单纯重排不影响兼容。 |
| 方法 | 删除、改名、const 性或返回类型改变，或参数数量、位置类型变化。仅改参数名不拦截。 |
| 按值对象 | 旧帧参数、返回值或容器元素需要整对象写入时，不可加字段：旧处理器传来的 JSON 不含新键，无法通过 `input->at(key)`。仅经借用句柄访问的类型可加字段。 |

检查仅针对已公布的类型拼写和反射元数据。优先按限定作用域匹配；无法从目录消歧的短名保守检查
所有可能匹配。类型别名的真实含义、同类型参数对换、默认值和方法语义仍需行为回归。
失败时查 `breaking.json` 中的 `type:<限定名>` 或原函数 ID，保留旧镜像和目录，不要重签作者包绕过。
运行 `python -B tools/mods/weave/test_surface.py` 可在临时目录验证这些规则，不构建游戏。
