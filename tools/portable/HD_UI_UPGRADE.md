# mods 分支：高清 UI 2.0.0

游戏版本和界面资源版本相互独立。本分支的播放器能读取旧单图和新版图集。旧播放器不能直接使用图集，不要把新 UI 覆盖到旧版目录。

## 玩家升级

- **Android**：含 Steam 数据支持的版本在开始 / 继续游戏前自动检查原版 1.0.0。先检查旧版部署清单和所有成员，再解压新包并逐个验证。新增文件、手工改图或符号链接均阻止自动迁移；手动选择 Steam 游戏数据可以修复受管文件。备份在游戏目录旁的 `OpenPAL4-UI-backup-*/ui`。异常退出时下次启动先恢复中断的目录切换。没有内置包的版本才从 CNB、GitHub 下载。详见 [Android 说明](../../game/ports/android/README.md)。
- **使用默认 UI 路径的原生 VK 播放器**：把配套的 `OpenPAL4-HD-UI-2.0.0.zip` 放在游戏根目录，和 `gamedata` 同级。启动游戏时自动识别旧版并安装，不必重做整个游戏数据包。新版目录为旧目录旁的 `ui-hd-2.0.0`，原目录、CPK 和存档不动。首次迁移需要约 490 MiB 额外空间，成功后可移走 ZIP；要回退，先退出游戏，再移走 ZIP 和新版目录。明确指定了 `--rmlui-data` 的路径优先，不自动升级。
- **新装或自定义 UI**：没有官方旧版的用户用[制作器](PAL4_DATA_PACKAGE.md)从自己的原版数据生成新包。自行改图请保留单独的目录；原生播放器可以用 `--rmlui-data` 选它。无需下载 UI 也能继续使用已有单图。

## 生成与验证

在仓库根目录使用 Python 3.11+ 和 Pillow（本次使用 3.14 / 12.1.1）。先构建 `game/ui/rmlui` 的 `pal4-rmlui-export`（可设 `-DPAL4_RMLUI_EXPORT_ONLY=ON`）。以下命令只读取自己安装的原版游戏中的 `gamedata/ui.cpk`，检查其原版摘要后生成全新的 prepared 目录；输出不要放在游戏目录或仓库里。

```text
python -B tools/portable/stage_android_steam.py OUT/prepared OUT/index --game-root GAME_ROOT --exporter PATH/TO/pal4-rmlui-export.exe --release-dir OUT/release
```

- 已有 prepared 时省略 `--game-root` 和 `--exporter`。Gradle 的 `-Ppal4SteamUi=OUT/prepared` 使用同一份结果。资源变更时先在 `launcher/versions/hd-ui.json` 提升资源版本，核对输出的归档和索引摘要后再更新固定值。压缩工具版本、母图、字体改变都会影响归档身份；不替换旧标签。
- ZIP 使用无扩展字段、无数据描述符的 DEFLATE 本地头和按路径排序的 ASCII 文件名，原生预览播放器只接收完整哈希匹配的指定 ZIP。索引每行为字节数、SHA-256、十进制 CRC32 和路径（制表符分隔，LF 结尾）。原生端另存该索引，后续校验索引摘要及文件大小，不在每次启动时读完所有贴图。
- 独立 UI ZIP 和内置该 ZIP 的 APK **包含作者提供的四款字体**。与不内嵌字体的制作器 EXE 不同，在外部分发前应单独确认[字体及素材许可](../../hd-fonts/README.md)。生成资源不等于发布，也不含原版 CPK、存档或密钥。
- 本次转换的 64 个布局、2,357 张切片、46 页图集均在制作时逐图回读。最大单页 2048×2048 RGBA（16 MiB，不含驱动开销）。这是本次素材的统计，不代表总显存。原图超宽时可单独成页，不缩小原图。

## Vulkan 上传

图集按内容裁边，行宽不保证对齐。支持最优平铺时，UI 通过暂存缓冲区上传，单张分配达到 4 MiB 时等待该次上传完成并及时释放暂存。仅支持线性平铺时，写入前检查行距、偏移和末行边界，防止超出映射区域。

## 回归

1. `python -B tools/portable/test_pal4_data_package.py`；`python -B tools/ui/rmlui/test_atlas_packing.py`；`python -B game/tests/rmlui/test_deploy_runtime_assets.py`；`python -B game/tests/rmlui/test_converter.py`。
2. 在独立的 `game/ui/rmlui` CMake 构建中设 `PAL4_TEST_HD_OLD` 为官方旧版 UI 目录、`PAL4_TEST_HD_ZIP` 为新 ZIP 的绝对路径，构建 `pal4-hd-ui-upgrade-test`，运行 `ctest -C Release -R pal4-hd-ui-upgrade --output-on-failure`。
3. Android 使用同名的两个环境变量，再设置 `PAL4_TEST_HD_INDEX=OUT/index/ui.tsv`，运行 `:app:testPublicReleaseUnitTest`。测试在临时目录中复制旧版，检查升级、复用、备份和存档隔离。网络和 Steam 实际下载验证独立进行。
4. Android Vulkan 回归：在隔离的设备目录准备未修改的 1.0.0，冷启动并进入游戏，核对备份清单、原版 ui.cpk 摘要和新版图集数量。确认主菜单和设置页能打开，重新启动不重复迁移。仅检查解压结果无法覆盖非对齐宽度（如 1997 像素）图集首次上传时的崩溃。
