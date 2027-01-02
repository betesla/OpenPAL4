# OpenPAL4 多语言与共用 Crowdin 仓库协作指南

OpenPAL4 **不单独建立第二个 Crowdin 项目**，而是与《仙剑奇侠传四》多语言协作仓库**共用同一个 Crowdin 项目与本地化真源仓**：

- **Crowdin 项目**：<https://crowdin.com/project/pal4-multi-lang>
- **共用本地化仓库**：`DodgeHo/pal4-multilang-localization`
- **共用术语表**：`pal4-multilang-localization/glossary/pal4_glossary.csv`（455 条总术语库）
- **OpenPAL4 在共用仓中的目录**：
  - 源语言（Chrome JSON）：`source/zh-CN/openpal4/{launcher,game_ui,tools}.json`
  - 目标语言（Chrome JSON）：`locales/{zh-TW,en,ja,it}/openpal4/{launcher,game_ui,tools}.json`

## 1. 支持的五种语言与映射关系

| OpenPAL4（BCP-47） | 共用仓 / Crowdin 目录 | 语言 | 推荐 SIL OFL 字体 |
| --- | --- | --- | --- |
| `zh-CN` | `source/zh-CN` | 简体中文（源语言/默认回退） | Noto Serif SC（备用：霞鹜文楷 GB） |
| `zh-TW` | `locales/zh-TW` | 繁體中文 | Noto Serif TC（备用：霞鹜文楷） |
| `en-US` | `locales/en` | English | Source Serif 4（备用：Noto Serif） |
| `ja-JP` | `locales/ja` | 日本語（已启用避头尾禁则） | Noto Serif JP（备用：Klee One） |
| `it-IT` | `locales/it` | Italiano（长词排版基准） | Source Serif 4（备用：Noto Serif） |

## 2. 本仓库词表与代码生成映射

| 层次 | OpenPAL4 扁平 JSON | 共用仓 Chrome JSON | 键数 | 运行机制 |
| --- | --- | --- | ---: | --- |
| **宿主启动器壳层** | `launcher/i18n/<bcp47>.json` | `openpal4/launcher.json` | 815 | `launcher/ui/generate.py` 生成 C++ / Java / Python 常量 |
| **游戏运行时 UI** | `assets/i18n/<bcp47>/ui.json` | `openpal4/game_ui.json` | 645 | `tools/i18n/generate_game_i18n.py` 生成内置表；启用 MOD 运行时的构建可加载签名语言包 |
| **配套桌面工具** | `tools/i18n/<bcp47>.json` | `openpal4/tools.json` | 27 | `tools/i18n/loader.py` 运行时读取 |

Android 系统桌面图标名属于系统级资源，独立保留在 `launcher/ports/android/res/values-{zh-rTW,en,ja,it}/launcher_strings.xml`。

## 3. 双向同步工作流

在 OpenPAL4 根目录打开 PowerShell，先设置两个仓库的路径。默认两个仓库位于同一父目录；如果共用仓放在其他位置，请将第二行改为它的绝对路径。仅做本仓库检查不需要共用仓。

```powershell
$openpal4 = (Get-Location).Path
$env:PAL4_CROWDIN_REPO = (Resolve-Path ../pal4-multilang-localization).Path
```

### A. OpenPAL4 → 共用 Crowdin 仓（新增或修改源文案后）

```powershell
# 1. 把 OpenPAL4 的 15 份扁平 JSON 同步为 Chrome JSON（自动生成上下文与 ui_labels 交叉提示）
python -B "$env:PAL4_CROWDIN_REPO/tools/sync_openpal4.py" --to-crowdin --openpal4-root "$openpal4"

# 2. 在共用仓校验并提交/推送；首次上传四语初稿时可在共用仓执行：
Push-Location $env:PAL4_CROWDIN_REPO
python -B tools/validate_l10n.py
# （配置好 CROWDIN_PROJECT_ID / CROWDIN_PERSONAL_TOKEN 后）
crowdin upload sources
crowdin upload translations --no-auto-approve-imported
Pop-Location
```

### B. 共用 Crowdin 仓 → OpenPAL4（Crowdin 审校 PR 合并后）

```powershell
# 一键回写 OpenPAL4 的 15 份扁平 JSON 并重新生成 C++ / Java / Python 代码
python -B "$env:PAL4_CROWDIN_REPO/tools/sync_openpal4.py" --to-openpal4 --codegen --openpal4-root "$openpal4"

# 校验 OpenPAL4 本地词表与代码生成完全一致
python -B "$openpal4/tools/i18n/check_i18n.py"
```

## 4. 翻译与排版约定

- **占位符不可修改**：`{0}`、`{1}`、`{2}`、`%d`、`%s` 必须原样保留（允许按目标语序调整位置）。
- **按钮与圆框长度**：拉丁语系建议尽量精炼（以意语 `it-IT` 为长度基准）。
- **特殊界面组件**：
  - `rml.poetry0.line1..4` / `rml.poetry1.line1..4`：繁中 1:1 逐字替换保留动画；英/日/意自动改为整句渲染与平滑淡入。
  - `rml.role.level_fmt`：中/日保留汉字数字，`en-US` / `it-IT` 切为阿拉伯数字。
  - 侧边竖排标签：仅 CJK 语言保留逐字竖排换行，`en-US` / `it-IT` 自动切横排。
- **切换语言**：Windows 首次启动按系统显示语言预选；游戏设置顶部的 **Language** 可即时切换并保存。调试时传 `--lang <code>` 或设置环境变量 `PAL4_LANG=<code>`；Windows 启动器 `Ctrl+L` 循环切换，Switch 启动器 `L` 键循环切换。
- **范围边界**：原版剧情对白（`dialogue/`，9,532 条）、数据库（`database/`，4,875 条）与原版贴图标签（`ui/ui_labels.json`，131 条）已在共用仓直接维护；本目录仅承接 OpenPAL4 引擎、RmlUi 界面、跨平台启动器与配套工具文案。
