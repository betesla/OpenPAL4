# 本机 nxlink 更新器

当后台 FTP 无法可靠传资源时，将本机已核验的 Q01 环境缓存和运行时装入一个临时 NRO，通过 hbmenu netloader 一次发送。此 NRO 含用户游戏缓存，只供本机设备更新，不能放进运行时发布 ZIP。公开 ZIP 仍只含游戏运行时及说明。

`prepare.py CACHE_Q01_ROOT SOURCE_PROOF RUNTIME_NRO NEW_OUTPUT` 在写输出前校验匹配的原 CPK 证明、四份缓存尺寸/SHA256、NRO 魔数及场景身份，生成 `romfs/files.txt` 和 payload。输出目录不得已存在。

用 Switch toolchain 配置本目录，传 `-DPAL4_LOCAL_PAYLOAD=.../NEW_OUTPUT/romfs`，并导出 `DEVKITPRO=/opt/devkitpro`。elf2nro 必须同时传 NACP 和 `--romfsdir`：当前 Switch 工具链在仅提供 romfsdir 时不追加 ASET。发送前应验证最终 NRO 的 ASET 及五份实际 payload 字节存在，不能仅依据构建退出码。

设备端先验证全部内嵌 payload，再逐文件校验 SD 上的 SHA256。不同文件先写临时文件、flush/fsync、读回核验，再保留旧文件并重命名。发生替换失败时恢复原路径；已有备份且目标不符时拒绝覆盖。先处理三份模型及程序，场景描述最后更新。日志在 `sdmc:/switch/pal4-test/debug/update-028.log`；全部通过后调用 libnx `envSetNextLoad` 自动启动已安装运行时。失败时显示具体错误，按 Plus 返回 hbmenu。

此工具限定 Q01/Q01、版本 0.2.8；不修改游戏原始 CPK，不自动恢复不相关历史文件。
