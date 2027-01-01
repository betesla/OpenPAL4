# P2 原生函数语义侧车与能力审计

该工具只解析，不生成目标代码，不写入 game 或 functions.json。功能分三段：采集翻译单元、按源位置关联 SDK、离线查询/校验。使用仓库当前分支生成的 selection.json、functions.json 和同目录 inputs.json。Windows 端须有 MSVC SDK/Ninja 配置；Android 端须有 NDK 及 compile_commands.json。Python 环境安装与 Python 版本兼容的 libclang（含 clang.cindex）。使用已有的 clang_commands.py 把镜像树还原到插桩前源码：Windows 根据 CMake/Ninja 的编译参数和头文件用 Clang MSVC 兼容模式解析，并非调用 cl.exe；Android 使用 NDK 目标和 sysroot。平台标识不代表实际设备运行或 ABI 实测。

```powershell
# 由外层传入 $sdk、$pc、$android、$out；任务总数服从构建调度。
$w = 'tools/mods/weave'
python -B "$w/semantic_scan.py" --selection "$sdk/selection.json" --catalog "$sdk/functions.json" --pc $pc --android $android --out "$out/semantic.json" --jobs 4
python -B "$w/semantic_build.py" --selection "$sdk/selection.json" --catalog "$sdk/functions.json" --out "$out/semantic.json"
python -B "$w/semantic_sdk.py" "$out/semantic.json" --check --catalog "$sdk/functions.json" --report "$out/coverage.json"
# 可选：核对迁移保留全部旧 ID，并列出 gainedReplace/lostReplace 和显式退役；不替代 ABI 门禁。
python -B "$w/semantic_sdk.py" "$out/semantic.json" --check --baseline "$oldSdk/functions.json" --report "$out/migration.json"
python -B "$w/semantic_sdk.py" "$out/semantic.json" 5cb789ace7157699
python -B "$w/semantic_sdk.py" "$out/semantic.json" --capability retired
python -B "$w/semantic_sdk.py" "$out/semantic.json" --platform android --capability unresolved --limit 3
python -B "$w/semantic_tests.py"
```

- scan 写入同名 .parts 目录，每个被选择的 .cpp/.cc 每个平台一项，文件名基于源码相对路径的 SHA-256 前缀。--limit 可指向仅含非负整数的 ASCII 文件：每次任务完成后重新限制并发；0 暂停派发，不强杀已提交任务。--only 接收形如 ["game/app/xxx.cpp"] 的 JSON 列表，指定刷新哪些 TU；仍按 selection 过滤。--resume 可在同一份源码、工具及配置下从中断恢复；会重试错误并比较命令、主文件和已采集的定义文件哈希，但不是完整 include 依赖追踪。改公共头、工具、编译器或宏配置后应使用新目录完整重采。
- build 默认遇到失败、缺失、内容过期即拒绝生成；--partial 仅供诊断，--parts 可指定另一目录作为输入。--check 拒绝不完整库、丢 TU、失效引用和错误的 replace 合集；额外传 --catalog 时核对完整字节哈希并从该目录逐 ID 重算映射。只改变 SDK 的 Hook 策略、未改源码及选择集时，可复用 .parts 重新 build。
- 若目标含未由被插桩 TU 引入的内联头，在 scan 与 build 两步同时加 --consumers，将额外读取真实的 chapter_extensions.cpp、render_session.cpp 和 Android launcher_mod_jni.cpp 命令；仅提取选中头内的声明，不将宿主自身的定义添入目录。需已配置对应目标。报告中 consumers 与选中 translationUnits 分开计数。
- 增量到独立输出时，可给 scan 加 --reuse 旧目录/semantic.json。旧目录还必须有同名 semantic.parts，新输出必须在不同目录。工具对比旧库的全量源哈希，按显式 include 的末级文件名反向闭包保守剔除缓存；每份 TU 再检查平台、编译参数、主文件和头见证。合格记录写为独立副本，不修改旧库。不要用 --only 限制首次增量。该方式不感知宏拼出的 include、未选中的间接依赖、编译器二进制或 SDK 系统头变化；这些情况下须完整重采。若同一份输入中断，只用 --resume 续跑。
- 详见 [P3 生成门禁与无损投影](semantic_frames.md)。
- files 以 game/ 开头的相对路径为键。sourceHash 校验当前源码，observed 记录实际解析到声明的平台。definitions 的 start/body/close 为源文件字节下标；literal 表示花括号是否直接出现；result 和 parameters 同时给出 spelling、canonical、kind、const、volatile、按需 pointee、underlying 及已知字节数 size（未知为 null，不强行实例化记录类型）。同一位置在两端的 canonical 不同会独立列出，不能跨平台按短名合并 typedef。aliases 仅供检索；以目标 definition 的平台化实际参数类型为准。为限制重复开销，头文件按每个 worker 各平台首次遇到的消费者采样，不声称覆盖所有预处理组合。未观察到声明的空文件/条件分支仍在 files 中。
- sites 按稳定 ID 索引，definitionIndices 链接对应文件 definitions；按方法名、当前签名声明行到左花括号区间、variants、所有者、const、重载参数去歧义，无法证明不猜测。relocated-hint 是相对旧 inputs.json 移动的同签名候选，不计入 witnessed；ambiguous/no-ast-match 可按路径查证宏、非目标平台或签名变化。changed 标出相对 SDK 哈希偏移的选源。
- sdk.active 排除退役记录。旧 main.cpp 两个 catch 是异常处理语法，不是函数，保留迁移 ID，不计有效 Hook；旧 OpenAL Fill 的真实返回值是 ALsizei。不改旧契约。replace 是 V1 和 frame 的并集，不能相加；noReplacement 为生命周期、宏、未观测或结果种类分组，并非断言某类型在技术上绝不能替换。各平台 advertised 是 SDK 宣称，witnessed 仅计该平台命中的 Clang 定义。两者都不是运行、回放或设备证据。
