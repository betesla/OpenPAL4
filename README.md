# OpenPAL4 源码预览

[English](docs/README.en.md) · [许可范围](docs/LICENSING.md) · [第三方许可](docs/THIRD_PARTY_NOTICES.md)

这份评审快照来自开发提交 `f11b50d55`，包含共享游戏代码与主机测试源码。可独立运行的验证范围为存档合同测试、路线脚本助手测试和发行包审计工具测试。完整游戏构建需要另外提供平台应用、游戏资源和相应 SDK。

## Windows 存档测试

需要 CMake 3.22 或更高版本和 Visual Studio 2022 C++ 工具链。

```powershell
cmake -S game/tests/save_archive -B out -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON
cmake --build out --config Debug --parallel 4
ctest --test-dir out -C Debug --output-on-failure
```

`SOURCE_MANIFEST.json` 记录源提交、导出范围和文件校验值。项目自有代码按 GPL-3.0-or-later 许可发布。原版游戏文件须自行提供。
