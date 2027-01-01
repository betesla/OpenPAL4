# 作者前端与分文件构建

`node tools/mods/compile.cjs PROJECT NEW_STAGE` 读取工程 `mod.json`，生成 `sdk/pal4.d.ts`、`sdk/pal4.h`、`functions.json`；有 TypeScript 入口时另生成 `dist/main.js` 和含源码的相对路径 source map。目标目录必须不存在。无入口的资源包不启动 TS 编译。归档、资源复制和 Wasm 编译由外部流水线负责。

TypeScript 入口必须是 `src/` 下的全局脚本，包含顶层 `function init(): number`。显式单 `number` 参数、`number` 返回的具名函数以及变量绑定的箭头/函数表达式会记录，整个函数体经 `modInvoke(key, value, body)` 调用。Before/Around/Replace 由运行时处理，Around 使用 `modNext(value)`；旧 `modAfter` 保留。默认签名为 `(i32)->i32`，声明紧前行 `// @pal4-f32` 选 `(f32)->f32`，箭头标注放变量声明紧前行。目录键包含包 ID、相对模块路径和词法作用域名；指纹是 TypeScript printer 去注释、LF 换行的规范化函数字符串 SHA-256。匿名数值回调、重名键、无稳定绑定、可选/默认/rest 数值参数会报错；此版本不声称任意 TS 函数或 Wasm 内部调用均已接入 Hook。数值语义和范围由运行时负责校验。

`settings` 仅接受对象，字段 `type` 支持 `int`、`bool`、`string`，为各字面量键生成对应返回类型；`requires.interfaces` 与 `optional.interfaces` 的键生成 `modService` 的接口名联合类型。SDK TS 声明与 Wasm C 导入由同一接口描述生成。`pal4.h` 定义 `pal4.after`、`pal4.invoke`、`pal4.next` 导入和目录顺序对应的一基索引宏。构建失败返回 1，stderr 为单行 JSON，包括 `code`、`package`、`field`、`message` 和 `details`；不修改输入清单。

[build.py](build.py) 调用本前端，再由 [wasm.py](wasm.py) 用 Clang AST 定位 `wasmSource` 内部的单 return、`static int fn(int)` 纯整数叶函数。只能引用参数和整数字面量，拒绝全局状态、指针和其他调用。追加目录项和 `PAL4_WASM_函数名` 宏，在函数体前经 `pal4_invoke` 调度，原式作为保留导出 `__pal4_body_N` 在另一解释栈执行；Replace 和短路 Around 可以完全跳过原式。以 `-O3 -flto` 编为 Wasm。其他非 static 定义是公共导出。样例 A 的 `scale` 在两个 TS 目标之后，对应索引 3；旧示例 After 仍为 28 → 33。声明 `wasm` 时只接受预编译模块，不推断其私有目录；不能与 `wasmSource` 同时使用。仅支持单源文件，不是任意 C/C++ 工程前端。

当前入口不允许模块、三斜线引用、类、命名空间、动态导入、重载、生成器或异步函数；不支持的语法直接报错。目录扫描和插桩使用 TypeScript program 同一棵 AST。编译器不负责运行时数值范围、可用接口或权限检查。

## 用 scriptParts 拆分 TypeScript

将下列片段放进作者工程的 `mod.json`。这是 [官方基础包](combat/pal4.base/mod.json)
的组织方式：一个入口、两个额外脚本和一个独立 C 源。

```json
{
  "entry": "src/physical.ts",
  "scriptParts": ["src/damage.ts", "src/animation.ts"],
  "wasmSource": "src/f32.c"
}
```

必须通过 `python -B tools/mods/build.py PROJECT OUTPUT.p4mod --host HOST --key KEY --clang CLANG`
构建，单独运行 `compile.cjs` 不处理片段。没有 C 源时可省略 `--clang`。构建器先按
入口、列表顺序合成一个全局脚本，再统一类型检查和插桩。各文件共享名字和类型，
不是 ES 模块。可从入口调用后续文件里的函数声明；顶层初始化表达式仍遵循执行
顺序。没有额外文件时省略 `scriptParts`，不是空列表。

- 片段数为 1–128，必须是工程内 `src/` 下的 UTF-8 `.ts` 文件。不展开目录或
  通配符。拒绝越界路径、符号链接、目录联接、Windows 设备名、大小写别名、
  与入口重复及可识别的硬链接重复。文件名只用 ASCII 字母、数字、点、下划线、
  连字符，每段不超过 100 字符，完整路径不超过 240 字符。合并结果连同分隔符
  计入 64 MiB 上限，最终包仍受所有成员合计上限约束。
- 入口字节保持不变；各片段移除开头的 UTF-8 BOM、保留换行，前置换行、独立
  分号行、`// Source: 相对路径` 行，末尾补一行结束符。保留每个片段的独立
  源文件便于编辑，但签名包只包含一个合并后的入口，不打入作者侧的
  `scriptParts` 字段或额外副本。Wasm 编译仍使用原始 C 文件和同一份 SDK。
- 函数键、归档中的函数行号及 `dist/main.js.map` 均指向合并入口；source map
  的 `sourcesContent` 与已签名源码一致。移动同名函数到不同片段不改变入口
  路径或词法作用域时，函数键不变。重排片段可能改变行号和 Wasm 插桩索引，
  应重新构建整个包，不要单独替换 JavaScript。
- 构建失败时，`TS_DIAGNOSTIC` 的 `error.details[]` 给出片段原始 `source`、
  `line`，并在映射时保留 `mergedSource`、`mergedLine`，行号从 1 开始。定位按
  实际拼接区间计算，不相信作者自行写入的 `// Source:` 注释。自动插入的
  分隔行或文件末尾错误归到前一段末行。类型检查失败不会替换已有签名包。

## 回归

```text
python -B game/tests/mods/script_parts.py --official <参考的 pal4.base.p4mod>
python -B game/tests/mods/script_parts.py --official <参考的 pal4.base.p4mod> --host <pal4_mod> --clang <clang>
```

第一条只检查输入、坐标与参考包中的源码、资源及映射，不启动编译。第二条
使用临时工程和临时密钥，验证 TS → 片段 → Wasm 实际调用、编译诊断、失败
不覆盖及官方包重构字节一致性。默认比较除最后 64 字节签名外的全部内容；
另加 `--key <签署参考包的本地密钥>` 时比较整个文件。复现时使用生成参考包的
同版本 TypeScript、Clang 和作者输入。
