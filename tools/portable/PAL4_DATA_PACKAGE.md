# OpenPAL4 自制数据包 v1

仅更新界面时参见[高清 UI 升级](HD_UI_UPGRADE.md)，不需要重新打包所有 CPK。

**制作器 1.2.0 的游戏资源打包仅支持正版 Steam / 方块游戏《仙剑奇侠传四》的原始资源；单独打包存档不需要游戏资源。** 创建数据包时，对照内置的 [SHA-256 清单](pal4_original_cpks.py) 校验 `gamedata` 下全部 85 个 CPK（根目录 12 个、PALWorld 34 个、CombatWorld 39 个）。缺失、多出或内容不符都会拒绝打包，提示问题路径。请先移出额外的 CPK，再在 Steam 或方块游戏中修复游戏文件后重试。

校验离线完成，只比对原始文件，不验证平台账号或购买记录。首次扫描通过才创建临时包，写入时再次校验，失败不发布输出。以后平台更新资源时，须重新比对两端原始安装后再更新内置清单。此限制作用于制作流程，不改变已有 v1 包的校验、解包和导入格式。

Windows 玩家将 `OpenPAL4DataMaker.exe` 与自己的原版游戏根目录中的 `gamedata` 放在同一级，双击启动。默认不含存档；勾选「包含游戏存档」后可使用原版 `save` 或手动选择存档文件夹。制作器内置高清母图和布局。它在临时目录读取玩家自己的 UI.CPK，生成高清图集和界面，校验通过后自动写入 `PAL4.pal4data`。原安装目录保持不变。生成的数据包含原游戏资源，仅供本人迁移。

默认版制作器不内嵌字体。制作游戏数据包时，会依次在游戏目录下的 `Fonts`、游戏根目录、Windows 系统及用户字体目录查找方正隶变简体、隶书、黑体和华文行楷。缺少时，独立 EXE 使用玩家 UI.CPK 中的楷体或粗体作为替代，不影响打包。字形与作者原稿可能不同。若文件损坏，请按提示替换已获授权的[字体文件](../../hd-fonts/README.md)。生成的游戏数据包包含所用字体。

只迁移存档时，在「单独打包存档」选择原版游戏根目录或任意包含编号存档的目录，生成 `.pal4save`，无需选择或验证游戏资源及字体。包只含存档和对应预览图；存档可能包含玩家信息，请勿公开分享。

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

解包目标目录必须不存在。资源包默认不提取存档，存档包直接提取存档。

Windows 构建需 Python 3.11+、Tk、Pillow、PyInstaller 6，以及由项目构建的 `pal4-rmlui-export.exe`。在仓库根目录执行以下命令，将 PATH_TO_EXPORTER 替换为构建出的程序路径。

```powershell
cmake -S game/ui/rmlui -B BUILD_DIR -DPAL4_RMLUI_EXPORT_ONLY=ON
cmake --build BUILD_DIR --target pal4-rmlui-export --config Release
./tools/portable/build_pal4_data_maker.ps1 -OutputDirectory MAKER_DIR -UiExporter PATH_TO_EXPORTER
```

制作器使用 [高清母图和布局](../../assets/rmlui/hd) 生成多比例 UI。命令行 `create` 默认走同一流程，请用 `--ui-exporter` 指定导出器或将其放在仓库根目录。维护者可用 `--prepared-ui` 复用部署目录：支持旧版高清资源、新版单图、图集以及图集与单图混合部署。打包时核对部署清单与哈希；新版还核对图像清单、精灵索引、TGA 格式及图集裁切范围。列入 `custom-fonts.txt` 的字体必须存在且可加载。

直接运行源码的 `create` 命令时优先读取仓库的 [hd-fonts](../../hd-fonts/README.md)。这四款字体标注为仅限非商用，不代表已核实嵌入或再分发许可。制作器只检测字体能否加载，不核验授权。

仅在逐项核实相应授权后，才应在构建时显式传入 `-FontDirectory DIR`，将指定目录内与仓库同名的四个字体嵌入 EXE。构建前会尝试加载每个文件。为兼容旧构建命令保留 `-WithoutBundledFonts`，它与默认行为相同，不能与 `-FontDirectory` 同时使用。

## 分层存档迁移（S4 开发版，未发布）

外层仍为 v1 ZIP，不给旧版 DAT 追加私有尾部。新版编号档使用 [P4LAY001 单档容器](../../shared/saves/layer_archive.h)：基础 DAT、预览、恢复状态与扩展层同属一份提交。制作器和启动器只校验容器、基础档头和长度、整档及各层 CRC32，不解析缺失 MOD 的正文，不执行或安装代码。复制原始 DAT 字节，不根据接收端已装 MOD 重新打包。CRC32 和 ZIP 清单不能证明作者身份，游戏仍负责人物、章节、余额、版本及依赖兼容性判断。

制作器同时支持 `create-save` 和 `create --include-saves`。分层存档旁边的外置预览图只是缓存，不再随包输出；导入已有双存包时仍检查缓存的 ZIP 与清单完整性，但不安装该缓存。旧式编号档继续携带配对图片。仅传给不识别新容器的旧程序不能保证读档或续存；不要用旧工具修改分层 DAT。本流程仅迁移编号档，不捎带私有恢复目录。

导入 `.pal4data` 需选择携带存档，不覆盖已有同编号槽；独立存档导入默认跳过，显式覆盖时将旧 DAT 和所有预览别名备份到 `save/.openpal4-save-backups/<批次>/`，发布失败时从已核验的回滚副本恢复。校验、暂存及备份准备期间可取消；开始发布后不再中途取消。层损坏、同槽重复或取消均不会以空层替换旧进度。

**私有验收**：以下是测试目标的独立进程入口，不是发布版启动器参数。目标目录必须尚不存在，父目录须存在。使用自有数据；不要公开含角色进度的包。

```text
python -B tools/portable/pal4_data_package.py create-save NUMBERED_SAVE_DIR transfer.pal4save
python -B tools/portable/pal4_data_package.py verify transfer.pal4save
pal4_data_import_contract --import-save transfer.pal4save NEW_SAVE_DIRECTORY
pal4_data_import_contract --import-data transfer.pal4data NEW_INSTALL_DIRECTORY
```

第一个原生导入命令直接生成 `NEW_SAVE_DIRECTORY/<编号>.dat`，第二个验证游戏资源和界面并将随包存档导入 `NEW_INSTALL_DIRECTORY/save/`。两者均用数字槽号去除前导零；Python `extract` 则按原始包内文件名提取。接收后先比对整个 DAT 的 SHA-256；游戏另存后整体摘要可以改变，应按包 ID 和作者身份比对缺失层的原始载荷。

## 格式

- 一个标准 ZIP/ZIP64 文件，UTF-8 名称；所有成员为 ZIP STORED，局部头中包含最终长度和 CRC，不允许加密、目录条目、链接或压缩。
- 首个成员为 `manifest.tsv`，UTF-8 无 BOM，首行 `OPENPAL4-DATA-1`。后续每行是十进制长度、64 位小写十六进制 SHA-256、相对路径，使用 TAB 分隔，每行 LF 结束。清单顺序与后续 ZIP 成员一致；一对一，不接受额外成员。
- 单独存档包使用 `.pal4save`，清单首行为 `OPENPAL4-SAVE-1`，其余结构相同，仅允许编号存档及配对预览；每个文件大小为 1 字节至 64 MiB。同编号比较忽略前导零，同编号同扩展名不得重复。
- 游戏资源仅 `gamedata/` 下的 12 个标准原版顶层 CPK（小写）、`Common/`、`cursor/`、`Music/`、`PALWorld/`（含 73 个 CPK）及散装 `PALSound/`。旧包可用 `PALSound.cpk` 代替散装音效，不能同时包含两种；新版制作器不接受该额外 CPK。不包含平台程序、配置、模组、签名等（旧有开发用内置 APK 资源包格式不变）。
- 高清界面放在 `mods/openpal4/gamedatas/ui/`，打包时校验完整部署清单、图集索引和文件哈希。Android 首次导入需要完整的运行时 UI。
- 存档为单独的 `save/<编号>.dat`，编号为 1–4 位数字（含 0），仅与同编号档配对的 `.png/.bmp/.jpg/.jpeg` 缩略图可随档加入。两种包都按数值比较编号并拒绝同槽同后缀重名，每个存档成员为 1 字节至 64 MiB。不得包含其它目录或文件。
- 路径用 `/`，NFC，不允许绝对路径、父目录、控制字符、Windows 保留名和文件/目录同名或大小写冲突。最多 50,000 个有效载荷成员、32 GiB 总资源、8 MiB 清单；读取和验证使用分块 I/O 和 64 位大小。清单哈希用于完整性检查，不证明数据来源。
- 导入端须先校验清单和所有字节、使用新临时目录、成功后才使资源可见；失败或取消清理临时文件。旧有可用数据应继续使用，已有存档不可由数据导入覆盖。
