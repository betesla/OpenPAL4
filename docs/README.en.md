# OpenPAL4 · A PAL4 engine reconstruction

[![Android VK](https://github.com/betesla/OpenPAL4/actions/workflows/vk-android.yml/badge.svg?branch=main)](https://github.com/betesla/OpenPAL4/actions/workflows/vk-android.yml?query=branch%3Amain)
[![Windows VK](https://github.com/betesla/OpenPAL4/actions/workflows/vk-windows.yml/badge.svg?branch=main)](https://github.com/betesla/OpenPAL4/actions/workflows/vk-windows.yml?query=branch%3Amain)
[![Linux VK](https://github.com/betesla/OpenPAL4/actions/workflows/vk-linux.yml/badge.svg?branch=main)](https://github.com/betesla/OpenPAL4/actions/workflows/vk-linux.yml?query=branch%3Amain)
[![Switch VK](https://github.com/betesla/OpenPAL4/actions/workflows/vk-switch.yml/badge.svg?branch=main)](https://github.com/betesla/OpenPAL4/actions/workflows/vk-switch.yml?query=branch%3Amain)

[简体中文](../README.md) · **English**

OpenPAL4 reconstructs the program behavior of *Chinese Paladin 4* in C++20. The project covers scene loading, movement, story scripting, combat, saved games, and the game interface. **Vulkan** is the graphics backend for cross-platform development. Windows, Switch, and Android share the game logic, SDL game loop, and RmlUi interface.

[Architecture](ARCHITECTURE.md) · [Vulkan system diagram](architecture/vulkan-system.svg) · [Development build reference](BUILDING.md) · [Release notes](release/STATUS.md)

## Platform status

| Platform | Development status |
| --- | --- |
| Windows | Vulkan build target available. A separate native RenderWare build helps compare behavior against the original game and diagnose logic or rendering differences. |
| Switch | [VK installation and updates](../game/ports/switch/README.md) |
| Android | Vulkan build target available. |
| Linux | [Desktop Linux VK](../game/ports/linux/README.md) and [R36S experimental VK](../game/ports/linux/r36s/README.md). |

The table describes the full development project. Full-game and platform playability testing is ongoing. This public repository provides shared game code, Vulkan rendering, Android, Windows VK and Switch application sources, and regression tests. A complete game build also requires platform SDKs, external dependencies, and user-supplied original game data.

## Source and tests

- [`game/core`](../game/core/) contains game rules, scene state, scripts, combat, inventory, and save handling.
- [`game/media`](../game/media/), [`game/render/librw`](../game/render/librw/), and [`game/ui/game`](../game/ui/game/) cover media services, RenderWare scene and model integration, and interface state.
- [`game/tests`](../game/tests/) contains contract tests, regression routes, and fixtures.

The [root README](../README.md) gives commands for the standalone Windows save archive test, the Python route helper tests, and the artifact audit tool tests. The [source manifest](../SOURCE_MANIFEST.json) records the snapshot scope, development commit `88dff6759`, and file hashes.

## Original-game comparison and licensing

Changes to game behavior should cite evidence from the original executable, use matching resources, initial state and inputs, and include reproducible results. Visual and UI changes should include matching screenshots and an image diff. Sample filenames, versions, and hashes appear in the [PAL4Source manifest](https://github.com/betesla/PAL4Source/blob/main/manifest.json).

Project-owned code is available under **GPL-3.0-or-later**. Third-party components keep their own terms. Users supply the original game files. [License text](../LICENSE) · [License scope](LICENSING.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

## Acknowledgements

### Special thanks

- **杨东** (QQ: 452129377) played through the entire game and contributed numerous bug fixes.
- **我的意中人是个盖世英雄** (QQ: 872908222) tested the game from start to finish and reported numerous bugs.

### Playtesters and community

Thank you to the players who submitted screenshots, annotations and reproduction steps through in-game feedback, and to everyone who helped retest fixes in the community.

| Contributor | Reports |
| --- | ---: |
| 北风 | 32 |
| 止血草 | 29 |
| 慕容 | 25 |
| OpenPAL4-QA | 2 |
| aither | 2 |
| rick | 1 |
| qingshang8 | 1 |
| Anonymous | 21 |

As of December 22, 2026, 15 distinct device IDs accounted for **113 in-game reports** (112 from 14 Android devices and one from Windows). Automatic crash reports are excluded. All reports from a device with a valid nickname are credited to that name. Identical names are grouped; devices without a valid name are counted as anonymous. Device counts do not represent individual people.
