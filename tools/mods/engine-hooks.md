# 引擎数值 Hook（ABI v1）

作者先运行 `pal4_mod engine-list`，从 `data` 按完整键复制指纹。
会话的 `{"op":"engine.list"}` 返回同一张常驻表。`plan.engineFunctions` 还包含已选中的
[自动插桩通道](weave/README.md)，可用 `pal4_mod engine-describe KEY` 查单个目标；
原有 `functions` 仍只列包内函数。这里枚举的是宿主明确暴露的参数变换点，
不是 DLL 符号、地址、指针、内存写入或任意 C++ 调用。PC VK 和 Android 使用同一注册表。

| 键 | 输入与生效位置 |
|---|---|
| `@engine/player::moveSpeed(i32)->i32` | 玩家自由移动主速度，世界单位/秒乘 1000，0–10000000。向量移动和前后离散移动，保留原碰撞、转向和外力处理。 |
| `@engine/script::waitMs(i32)->i32` | 剧情脚本 `giWait`（系统调用 239）入队时取一次，毫秒，0–3600000。不会绕过挂起或重写已在等待的令牌。 |
| `@engine/ui::action(i32)->i32` | 已验证界面回调的有符号 32 位参数；不修改回调的来源、方法名或权限。 |

原始值不在定义域时游戏保留原值；未接宿主、未指定 Hook 或转换结果等于输入时，
不会把原速度和时长量化到千分位。独立世界必须显式接入对应调用点才会产生这些事件。

## 写一个包

`mod.json`：

```json
{
  "format": 1, "id": "sample.pace", "role": "extension",
  "version": "1.0.0", "hostApi": "^1.0.0", "entry": "src/main.ts",
  "provides": {"ui.actions":{"version":"1.0.0","multi":true,"methods":["click"]}},
  "hooks": [
    {"target":"@engine/player::moveSpeed(i32)->i32","phase":"after","handler":"fast",
     "fingerprint":"f5d9cf72c716844291459918745ce205b25667960b5f326678fd4252df56999c"},
    {"target":"@engine/script::waitMs(i32)->i32","phase":"before","handler":"shortWait",
     "fingerprint":"615b8d052e67d3b2a447f7f05c27334faeb6e2bf3e3e328c2e9ace58566e9727"}
  ]
}
```

`src/main.ts`：

```ts
function init(): number { return 0; }
function fast(x: number): number { return x * 2; }
function shortWait(x: number): number { return x >> 1; }
function click(x: number): number { return x + 1; }
```

使用现有 [构建器](build.py) 编译、签名，将作者公钥加入测试信任库，启用该包。
不要手填 `functions`。TypeScript 处理器用顶层具名函数，参数和返回值均标注
`number`，不要使用 `@pal4-f32`；Wasm 可用同名 `int fast(int x)` 等导出
（独立模块还需 `int init(void)`），共用 QuickJS/wasm3 宿主和已有调用预算。
自定义 UI 的 `owner` 应由签名资源的胜出包确定，不得由控件选择另一作者。
声明 `ui.actions` 只是发布回调，不会自行创建面板。多个包均声明 `multi:true`。

## 验证与排错

在已激活的 `pal4_mod session` 或游戏开发通道中逐行发送：

```json
{"op":"engine.call","key":"@engine/player::moveSpeed(i32)->i32","value":2500}
{"op":"engine.call","key":"@engine/script::waitMs(i32)->i32","value":501}
{"op":"ui.action","owner":"sample.pace","handler":"click","value":7}
```

单独启用示例和基础包时，预期 `result` 依次为 5000、250、8。请求使用当前 VM，
有状态脚本应在私有测试会话中探测。`trace` 给出变换顺序；游戏 `status.engineHits`
仅记录当前代原生移动/等待等数值分派的次数和首个输入、输出，探测不计入。

* 原始数值操作是恒等函数。先依次执行 `before`，再由 `around` 包裹原值或选定的
  `replace`，最后执行 `after`。每层最多调用一次 `modNext(x)`。执行的是数值变换，
  不会替换移动的碰撞判定或脚本执行器本身。
* 沿用 `before`/`after` 同阶段约束、`profile.hookOrder[目标][阶段]` 完整排列和
  `profile.replacements[目标]` 唯一替换选择，名称为 `包名/处理器`。排序环、无效类型、
  缺失或错误指纹、未知目标在候选校验时拒绝。引擎不需要虚构包依赖。
* 输出越界、非整数或 VM 异常时整条数值链退回原始输入，当前代该点停用，
  通过 `fallback` 和 `status.engineFailures` 排查。已运行的脚本内部副作用不回滚。
  未发布的 UI 方法或回调自身出错返回错误，不会尝试执行其他包的函数。
* 禁用包后重新激活即移除注册；战斗动作中的候选只在成功提交后切换。
  引擎开发者在 `game/core/mods/engine_hooks.h` 增加编译期站点和实际调用，
  若改变单位或语义须同步更换 ABI 指纹版本。指纹绑定契约，不是可执行文件哈希。
  单测见 `game/tests/mods/engine_hook_tests.cpp`、`game/tests/scripting/script_stack_tests.cpp`。
