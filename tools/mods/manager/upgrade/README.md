# 官方基础包升级与回退的界面复验

这组驱动验证**已安装包、预演、应用、回退**四种状态是否分离。只使用新建的私有输出目录；不连接手机、不上传崩溃记录、不用真实玩家仓库。`$old`、`$new` 是有 `library/pal4.base.p4mod`、`profile.lock` 和 `trust.json` 的两个原版配置，使用相同的测试签名；`$oldSeal` 和 `$seal` 是配套 [封存](../../ports/p8/README.md) 目录。

~~~powershell
$u = 'tools/mods/manager/upgrade'
python -B "$u/test_guards.py"
python -B "$u/windows.py" --seal $seal --old $old --new $new --out "$lab/desktop-upgrade"
~~~

Windows 使用 3840×2160 测试屏幕、真实 Tk 控件和封存 CLI，默认由新签名包组成单包本地目录，亦可传 `--catalog` 指定同版目录。文件选择与确认对话由脚本回答。验证一次性签名 PE 的试启取消、健康确认、旧配置绑定、检查新版、取消、预演、应用及完整回退。分支测试只有私有测试字节，并非真实游戏存档；不以此代替定制引擎渲染或游戏内容验证。

### Android 私有模拟器

使用已部署回放标记的 x86_64 专用模拟器和实验包 `org.pal4.port.vkmods.library`，要求初始启用官方提供者，无第三方替换这些提供者。首次读取前旧版已经实际运行过，测试开始时应用停止。驱动只检查指定模拟器，不负责安装 APK。

~~~powershell
$deviceArgs = @('--adb',$adb,'--avd',$avd,'--serial',$serial)
python -B "$u/baseline.py" @deviceArgs --seal $oldSeal --old $old --out "$lab/before-update"
~~~

核对 `old.json` 后，在**同一测试实例**上用较高版本号、同签名的新测试 APK 覆盖安装。不卸载、不清数据，不先启动其他回放；先校验安装后 APK 摘要，再执行：

~~~powershell
python -B "$u/android.py" @deviceArgs --before "$lab/before-update/old.json" --old $old --new $new --seal $seal --out "$lab/launcher-upgrade"
~~~

驱动校验实际 APK 内置索引与旧仓库，打开 Launcher，检查定制引擎选项并取消。进入已安装基础包，先取消更新，再验签、确认、检查新提供者，最后回退。检查旧库其他包、签名者、启用配置和已有启动快照，回退后整份活动锁必须还原。只比对实际存在的编号根存档摘要；没有文件时报告 0，不宣称验证旧存档可玩。保留截图、控件树、各阶段仓库摘要和 `PASS.json` 或失败现场。不得把事后重建的仓库当成升级前的原始快照。
