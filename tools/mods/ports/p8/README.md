# P8 内容库隔离验收

此脚本仅针对独立模拟器包 `org.pal4.port.vkmods.p8`；事先自行安装正确签名的 P8 测试 APK，确保旧 APK 及其游戏进程已经退出。绝不使用玩家安装。测试在应用私有缓存的新目录创建自己的数据，测试包名冲突时拒绝覆盖；不安装、卸载或替换目标 APK。P7 签名分支用例及 P8 租约用例分别生成回执；设备和文件系统可能不支持共享锁，这时应失败而不是跳过保护。

```powershell
powershell -File tools/mods/ports/p8/test-storage.ps1 -Serial emulator-5554 `
  -BuildRoot <P8-Android构建目录> -Scratch <全新测试目录> `
  -Fixture <P7签名夹具目录> -Sdk <Android-SDK目录> -KeyStore <测试签名keystore>
```

`Scratch` 必须不存在，fixture 含 fixture.pem、fixture.json，SDK 需 platforms/android-35 和 build-tools/35.0.0，使用构建该 P8 应用同一证书的测试 keystore（脚本使用默认 android 密码）。脚本创建并清除仅属于本次测试的 instrumentation APK，不清除私有 sandbox 或任何试玩存档。`storage-receipt.txt` 应含 `PASS p8 immutable=ok shared=ok crossprocess=ok gc=ok`；`branches/receipt.txt` 应含签名分支、升级回退及空间检查回执。`app_process` 被设备策略禁止时跨进程测试会明确失败，不能当作通过。未执行此测试前不得声称设备验收完成。

### 跨轮次的封存核对

本轮实测前后用 `python -B tools/mods/ports/p8/freeze.py verify --out $freeze` 同时核对构建目录和封存副本。记录该轮输出的 seal 摘要，不能在失败时用新摘要覆盖原记录。下一轮重建会有意替换构建目录的文件；这时要复核旧证据，可用 `python -B tools/mods/ports/p8/freeze.py audit-archive --out $oldFreeze --seal-sha256 $recordedSeal`。此命令只核对原摘要和旧副本，不替代当轮的双向校验，也不能证明新构建与旧版兼容。
