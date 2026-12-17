# OpenPAL4 自制数据包 v1

**制作器 1.2.0 的游戏资源打包仅支持正版 Steam / 方块游戏《仙剑奇侠传四》的原始资源；单独打包存档不需要游戏资源。** 创建数据包时，对照内置的 [SHA-256 清单](pal4_original_cpks.py) 校验 `gamedata` 下全部 85 个 CPK（根目录 12 个、PALWorld 34 个、CombatWorld 39 个）。缺失、多出或内容不符都会拒绝打包，提示问题路径。请先移出额外的 CPK，再在 Steam 或方块游戏中修复游戏文件后重试。

校验离线完成，只比对原始文件，不验证平台账号或购买记录。首次扫描通过才创建临时包，写入时再次校验，失败不发布输出。以后平台更新资源时，须重新比对两端原始安装后再更新内置清单。此限制作用于制作流程，不改变已有 v1 包的校验、解包和导入格式。

Windows 玩家将 `OpenPAL4DataMaker.exe` 与自己的原版游戏根目录中的 `gamedata` 放在同一级，双击启动。默认不含存档；勾选「包含游戏存档」后可使用原版 `save` 或手动选择存档文件夹。制作器内置发布者预处理的高清 UI，按原样写入 `PAL4.pal4data`，不现场转换原版 UI。原版 CPK 和剧情资源仍由玩家自行提供。

只迁移存档时，在「单独打包存档」选择原版游戏根目录或任意包含编号存档的目录，生成 `.pal4save`，无需选择或验证游戏资源。包只含存档和对应预览图；存档可能包含玩家信息，请勿公开分享。

- Android：使用发布者签名的 APK，首次在启动器导入。后续使用同包名、同签名、升高版本号的小 APK 覆盖更新；资源和存档不放在 APK。即使包里含存档，导入时也要再明确选择，默认不导入和不覆盖现有槽位。
- Switch：启动器可直接导入 `.pal4data` 和 `.pal4save`。
- PC VK：支持导入 `.pal4save` 存档包；游戏资源需按该平台说明准备。
- 桌面 Linux：在[Linux VK 安装目录](../../game/ports/linux/README.md)运行 `./OpenPAL4 /path/to/PAL4.pal4data`，使用带 UI 的 v1 包。首次校验并解到独立资源目录，不导入存档；以后直接运行 `./OpenPAL4`。也可指定解包目录。
- macOS 及其他平台：同一格式，可以在有 Python 的机器使用下面的 `verify` / `extract`。未来原生导入复用此格式，不需要改包。数据格式通用不代表各端存档版本已经互验。
- FAT32 的单文件大小有限。包放不下时，可以先在电脑校验解包，再复制各资源文件；若单个资源文件也超出目标文件系统限制，应选用该设备支持的大文件存储或另行处理。

## 命令行与制作器构建

```text
python tools/portable/pal4_data_package.py create GAME_ROOT PAL4.pal4data --ui-exporter PATH_TO_EXPORTER
python tools/portable/pal4_data_package.py create GAME_ROOT PAL4.pal4data --ui-exporter PATH_TO_EXPORTER --include-saves
python tools/portable/pal4_data_package.py create-save SAVE_DIRECTORY PAL4.pal4save
python tools/portable/pal4_data_package.py verify PAL4.pal4data
python tools/portable/pal4_data_package.py extract PAL4.pal4data NEW_DIRECTORY [--include-saves]
```

`extract` 的目的目录必须不存在；资源包默认不提取存档，存档包则直接提取存档。Windows 构建用 `tools/portable/build_pal4_data_maker.ps1 -OutputDirectory BUILD_DIR -PreparedHdUi DEPLOYED_HD_UI`，需要带 Tk 和 PyInstaller 的 Python 3.11+；玩家运行 EXE 不必安装这些。发布 ZIP 只包含制作器（内置预处理高清 UI）和说明，不附原版 CPK、存档或签名密钥。

## 格式

- 一个标准 ZIP/ZIP64 文件，UTF-8 名称；所有成员为 ZIP STORED，局部头中包含最终长度和 CRC，不允许加密、目录条目、链接或压缩。
- 首个成员为 `manifest.tsv`，UTF-8 无 BOM，首行 `OPENPAL4-DATA-1`。后续每行是十进制长度、64 位小写十六进制 SHA-256、相对路径，使用 TAB 分隔，每行 LF 结束。清单顺序与后续 ZIP 成员一致；一对一，不接受额外成员。
- 单独存档包使用 `.pal4save`，清单首行为 `OPENPAL4-SAVE-1`，其余结构相同，仅允许编号存档及配对预览；每个文件大小为 1 字节至 64 MiB。同编号比较忽略前导零，同编号同扩展名不得重复。
- 游戏资源仅 `gamedata/` 下的 12 个标准原版顶层 CPK（小写）、`Common/`、`cursor/`、`Music/`、`PALWorld/`（含 73 个 CPK）及散装 `PALSound/`。旧包可用 `PALSound.cpk` 代替散装音效，不能同时包含两种；新版制作器不接受该额外 CPK。不包含平台程序、配置、模组、签名等（旧有开发用内置 APK 资源包格式不变）。
- 预制高清界面放在 `mods/openpal4/gamedatas/ui/`，随原版资源一并校验。发布构建须显式提供 `-PreparedHdUi` 并验证完整部署清单及哈希；不在制作器里附带 UI 转换器。Android 首次导入需要完整的运行时 UI。
- 存档为单独的 `save/<编号>.dat`，编号为 1–4 位数字（含 0），仅与同名档配对的 `.png/.bmp/.jpg/.jpeg` 缩略图可随档加入。不得包含其它目录或文件。
- 路径用 `/`，NFC，不允许绝对路径、父目录、控制字符、Windows 保留名和文件/目录同名或大小写冲突。最多 50,000 个有效载荷成员、32 GiB 总资源、8 MiB 清单；读取和验证使用分块 I/O 和 64 位大小。清单哈希用于完整性检查，不证明数据来源。
- 导入端须先校验清单和所有字节、使用新临时目录、成功后才使资源可见；失败或取消清理临时文件。旧有可用数据应继续使用，已有存档不可由数据导入覆盖。
