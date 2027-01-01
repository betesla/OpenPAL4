# P1.1 · 用 Clang 复核原生 v1 漏项

这是引擎维护工具。作者不需要 Python、Clang、NDK 或自行构建游戏。原有
[源码插桩](README.md)仍然先运行，只有 tree-sitter 已明确跳过且不是
`default/delete` 的条目进入语义复查。正常条目不改 ID 或 ABI；现场帧扩展与本复查独立。

## 在同一次检出生成

使用 Windows、Python 3.11+、NDK r27、已有 MSVC CMake/Ninja 和 Android ARM64 的编译记录。
`$old` 是**首次运行原始生成器**的 functions.json（含 skipped），`$surface` 为独立输出，
`$report` 指向另一个构建目录的 clang.json。两个构建目录必须对应同一检出。分析只读源文件，
不在生产树编辑 C++，不生成目标文件。只使用受信任的本机编译数据库、报告与缓存，不能拿 MOD 包里的文件代替。

```powershell
py -3.14 -m pip install --target "$lab/analysis-deps" libclang==18.1.1 tree-sitter==0.25.2 tree-sitter-cpp==0.23.4
$env:PYTHONPATH="$lab/analysis-deps"
py -3.14 -B tools/mods/weave/clang_audit.py --baseline $old --pc $vk --android $android --jobs 2 --out $report
py -3.14 -B tools/mods/native_surface.py --selection $selection --out $surface --baseline $old --clang-report $report
py -3.14 -B tools/mods/weave/clang_diff.py --baseline $old --current "$surface/functions.json" --report $report --out "$lab/coverage.json"
py -3.14 -B tools/mods/weave/test_clang.py
```

- Android 重用 `compile_commands.json` 的 target、sysroot、宏、NDK Clang 内建头及真实
  游戏依赖；Windows 从 `build.ninja` 的 CXX 编译边提取宏、标准和包含目录，读取 CMake 指定的 MSVC
  头及 Windows SDK，在 Clang 的 MSVC 兼容模式进行语义分析，不冒充 cl.exe。Clang 18 解析新版
  STL 需允许前端版本差、使用 UCRT 内建 offsetof，并采用与 MSVC 相同的窄化容忍。两端把旧插桩树
  重定向到原始源码，着色器生成头等仍取自构建目录。头文件用真实消费者，见 clang_scan.py 的 WITNESS。
- 默认重新分析，最多两个进程。已有同轮缓存时，可追加 `--source game/path/file.cpp` 重扫指定
  消费者或 `--assemble-only` 仅重新核对缓存。目标源码、消费者、平台或命令指纹不符就拒绝。
  **依赖头、工具链、宏、选源图变动后需全量重跑**；缓存不追踪所有传递依赖。若漏项数目或原因变化，
  先另建一份不含补充的原始目录用于枚举，并在最终发布步骤用上一正式版本做兼容基线。
- 复核使用 AST 里的 FunctionDecl、方法、模板、构造和析构定义及实际花括号字节位置，
  包括函数 try 块内的主块，不在 catch 中再建帧。局部类取语义父链，相同签名回调按命名赋值槽区分；
  碰撞、编译诊断、无法证明的候选和失效位置不自动放行。未找到定义**不等于**非函数，
  排除数组、聚合初始化、catch、纯声明必须有正面 AST 证据。失败写 .incomplete.json；不要使用旧成功报告继续发布。
- 每一项都保留来源与 SHA-256、消费者、命令摘要、平台证据。稳定 ID 沿用 v1 的路径、限定签名、
  返回声明哈希，不用行号、编译器地址或参数名。条件签名共用一段函数体时，记录两种签名，仅用相同位置、
  同类型、同名的共同参数前缀做变换。无法安全枚举返回式时不开放返回重写。构造/析构仅覆盖函数体，
  不覆盖成员初始化、基类销毁；异常离开主块与函数 try 的 catch 最终结果不是一回事。
- 生成镜像后再以 clang_diff.py 对比真实目录与每个新增站点标记，并拒绝删除、通道改变、平台收缩、
  未落地或残留跳过。该报告不是链接时追踪或实际调用命中；SDK 的 platforms 仍是**文件输入图**。
  可用 `--typed` 运行独立扩展，但复核新增站点只承诺 v1。确认编译、宿主绑定和游戏调用应另测。

## 339 项复核快照

| 分类 | 项数 | 含义 |
|---|---:|---|
| Android 与 Windows 均见定义 | 295 | 同一源码共享一个 ID |
| 仅 Android 见定义 | 19 | 包括 Android JNI 入口 |
| 仅 Windows 见定义 | 7 | 包括 PC 条件分支 |
| 仅独立条件见证 | 5 | 当前两套 VK 配置不编译这些定义 |
| 非定义误识别 | 13 | 7 个 shader 数组、4 个聚合初始化解析节点、1 个 catch、1 个 extern 声明 |

独立条件见证包括旧 GL3 灯光构造、非 portable 摄像机构造及三个 Switch 专用准备方法。
前两者在附加的 Windows 语义任务中切换对应宏，后者仅在内存中对渲染 TU 和自身 API 头部
等宽切换 Switch 条件标记，不虚构系统头、不改函数体、不声称运行了 Switch 工具链。
本次对应旧 29,966 个 ID 全保留，326 个补充站点、26 个另行增加的常规站点，共 30,318；
2,561 个 default/delete 没有作者源码函数体。数字不是以后版本的固定通过线。
