# OpenPAL4 · 仙剑奇侠传四程序重建

[![Android VK](https://github.com/betesla/OpenPAL4/actions/workflows/vk-android.yml/badge.svg?branch=main)](https://github.com/betesla/OpenPAL4/actions/workflows/vk-android.yml?query=branch%3Amain)
[![Windows VK](https://github.com/betesla/OpenPAL4/actions/workflows/vk-windows.yml/badge.svg?branch=main)](https://github.com/betesla/OpenPAL4/actions/workflows/vk-windows.yml?query=branch%3Amain)
[![Linux VK](https://github.com/betesla/OpenPAL4/actions/workflows/vk-linux.yml/badge.svg?branch=main)](https://github.com/betesla/OpenPAL4/actions/workflows/vk-linux.yml?query=branch%3Amain)
[![Switch VK](https://github.com/betesla/OpenPAL4/actions/workflows/vk-switch.yml/badge.svg?branch=main)](https://github.com/betesla/OpenPAL4/actions/workflows/vk-switch.yml?query=branch%3Amain)

**简体中文** · [English](docs/README.en.md)

OpenPAL4 使用 C++20 重建《仙剑奇侠传四》的程序行为。项目涵盖场景加载、角色移动、剧情脚本、战斗、存读档和游戏界面。跨平台开发以 **Vulkan 为图形后端**，Windows、Switch、Android 和桌面 Linux 共用游戏逻辑、SDL 游戏循环和 RmlUi 界面。

[项目架构](docs/ARCHITECTURE.md) · [Vulkan 架构图](docs/architecture/vulkan-system.svg) · [开发构建参考](docs/BUILDING.md) · [发布记录](docs/release/STATUS.md)

## 平台路线

| 平台 | 开发状态 |
| --- | --- |
| Windows | 已有 Vulkan 构建入口。另有原生 RenderWare（RW）版，用于与原版对照并定位逻辑或渲染差异。 |
| Switch | 已有 Vulkan 构建入口。 |
| Android | 已有 Vulkan 构建入口。 |
| Linux | [桌面 Linux](game/ports/linux/README.md) 已有 Vulkan 构建入口，R36S（ArkOS）待实现。 |

项目仍在开发中。剧情与交互按场景回归，完整流程和各平台的可玩性仍在验证。上表描述完整开发工程。本仓库公开共享游戏代码、[VK 渲染器](game/render/vulkan)、[安卓](game/ports/android)、[Windows VK](game/ports/windows_vulkan)、[Switch](game/ports/switch) 和回归测试源码。构建和运行仍需相应 SDK、外部依赖和用户自行提供的原版游戏资源。

## 源码导航

| 路径 | 内容 |
| --- | --- |
| [`game/core`](game/core/) | 剧情脚本、战斗、场景、人物、物品、存档与游戏流程 |
| [`game/media`](game/media/) | 音频和视频服务 |
| [`game/render/librw`](game/render/librw/) | RenderWare 场景和模型的渲染接线 |
| [`game/ui/game`](game/ui/game/) | 界面逻辑与状态 |
| [`game/tests`](game/tests/) | 模块合同测试、回归路线和测试夹具 |

[源码清单](SOURCE_MANIFEST.json)记录导出范围、开发提交 `06d70501b` 和逐文件 SHA-256。

## 在 Windows 上运行测试

独立存档测试需要 CMake 3.22 或更新版本，以及 Visual Studio 2022 的 C++ 桌面工具链。它可在没有原版资源或专有 SDK 的环境中运行。

```powershell
$Pal4Build = Join-Path $env:TEMP 'openpal4-save-archive'
cmake -S game/tests/save_archive -B $Pal4Build -G 'Visual Studio 17 2022' -A x64 -DBUILD_TESTING=ON
cmake --build $Pal4Build --config Debug --parallel 4
ctest --test-dir $Pal4Build -C Debug --output-on-failure
```

安装 Python 3 后，也可运行路线助手和发行产物审计工具的单元测试。

```powershell
python -B -m unittest discover -s game/tests/routes -p 'test_*.py'
python -B tools/portable/test_audit_release.py
```

## 原版对照与贡献

游戏行为以原始程序的反汇编和实测为准。影响行为的改动应附原版证据，用相同资源、初始状态和输入核对结果，并记录样本哈希、复现步骤和实际差异。图形及界面改动还应保留同机位截图和差异图。原版样本的文件名、版本和 SHA-256 见 [PAL4Source 来源清单](https://github.com/betesla/PAL4Source/blob/main/manifest.json)。

## 许可与游戏资源

项目自有代码采用 **GPL-3.0-or-later**，第三方组件适用各自的许可。运行游戏需要自行提供原版游戏数据。公开源码预览的范围为可审阅源码与测试，原版资源、专有 SDK、可执行程序和开发仓库完整历史均在范围之外。[许可证全文](LICENSE) · [许可范围](docs/LICENSING.md) · [第三方许可](docs/THIRD_PARTY_NOTICES.md)

## 鸣谢

### 特别鸣谢

- **杨东**（QQ：452129377）：跑通游戏全流程，并提交了大量 Bug 修复。
- **我的意中人是个盖世英雄**（QQ：872908222）：完成全流程测试，并反馈了大量 Bug。

### 测试玩家与社区

感谢通过游戏内「问题反馈」提交截图、标注和复现步骤的测试玩家，也感谢在社区里协助复测的朋友。

**反馈署名**（按首次出现顺序，数字为署名次数）

OpenPAL4-QA × 2　·　rick × 1　·　北风 × 31　·　止血草 × 1　·　aither × 2　·　慕容 × 22　·　qingshang8 × 1

<details>
<summary>展开全部 60 次署名（按提交顺序，保留重复昵称）</summary>

| 序号 | 昵称 |
| --- | --- |
| 1–6 | OpenPAL4-QA · OpenPAL4-QA · rick · 北风 · 北风 · 北风 |
| 7–12 | 北风 · 北风 · 北风 · 止血草 · 北风 · aither |
| 13–18 | aither · 北风 · 北风 · 北风 · 北风 · 慕容 |
| 19–24 | 慕容 · 慕容 · 慕容 · 慕容 · 慕容 · 慕容 |
| 25–30 | 慕容 · 慕容 · 慕容 · 慕容 · 北风 · 慕容 |
| 31–36 | 慕容 · 慕容 · 慕容 · 慕容 · 慕容 · 慕容 |
| 37–42 | 慕容 · 北风 · 慕容 · 慕容 · 北风 · 北风 |
| 43–48 | 北风 · 慕容 · 北风 · 北风 · 北风 · 北风 |
| 49–54 | 北风 · 北风 · 北风 · 北风 · 北风 · 北风 |
| 55–60 | 北风 · 北风 · 北风 · 北风 · 北风 · qingshang8 |

</details>

也感谢另外 52 条没有填写昵称或在昵称栏填写了问题描述的反馈。

| 测试玩家 | 参与反馈的设备数 | 反馈条数 |
| --- | ---: | ---: |
| Android 版测试玩家 | 14 | 111 |
| Windows 版测试玩家 | 1 | 1 |
| **合计** | **15** | **112** |

截至 2026 年 12 月 22 日，按匿名设备标识去重，不含自动崩溃报告。设备数不等于实际人数。
