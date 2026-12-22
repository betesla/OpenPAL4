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
| Switch | Vulkan build target available. |
| Android | Vulkan build target available. |
| Linux | Vulkan builds for desktop Linux and R36S (ArkOS) are pending. |

The table describes the full development project. Full-game and platform playability testing is ongoing. This public repository provides shared game code, Vulkan rendering, Android, Windows VK and Switch application sources, and regression tests. A complete game build also requires platform SDKs, external dependencies, and user-supplied original game data.

## Source and tests

- [`game/core`](../game/core/) contains game rules, scene state, scripts, combat, inventory, and save handling.
- [`game/media`](../game/media/), [`game/render/librw`](../game/render/librw/), and [`game/ui/game`](../game/ui/game/) cover media services, RenderWare scene and model integration, and interface state.
- [`game/tests`](../game/tests/) contains contract tests, regression routes, and fixtures.

The [root README](../README.md) gives commands for the standalone Windows save archive test, the Python route helper tests, and the artifact audit tool tests. The [source manifest](../SOURCE_MANIFEST.json) records the snapshot scope, development commit `492dedb7e`, and file hashes.

## Original-game comparison and licensing

Changes to game behavior should cite evidence from the original executable, use matching resources, initial state and inputs, and include reproducible results. Visual and UI changes should include matching screenshots and an image diff. Sample filenames, versions, and hashes appear in the [PAL4Source manifest](https://github.com/betesla/PAL4Source/blob/main/manifest.json).

Project-owned code is available under **GPL-3.0-or-later**. Third-party components keep their own terms. Users supply the original game files. [License text](../LICENSE) · [License scope](LICENSING.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

## Acknowledgements

Thank you to the players who submitted screenshots, annotations and reproduction steps through in-game feedback, and to everyone who helped retest fixes in the community.

| Testers | Distinct devices | Feedback reports |
| --- | ---: | ---: |
| Android players | 14 | 111 |
| Windows players | 1 | 1 |
| **Total** | **15** | **112** |

As of December 22, 2026. Counts use anonymous device IDs, not individual people, and exclude automatic crash reports.
