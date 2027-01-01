# P9.6 衣柜授权与跨端测试

管理器对已安装（可停用）的签名包列出 `actors/palactor/<RA_MODEL>/...` 资源，玩家选择精确键、填写部位并明确确认；不会启用包代码或修改存档。相同角色的不同部位可累积，但同一资源键不能被两项同时拥有。同一包升级或签名变更后，旧许可不自动转移。

PC 命令（运行根需有 profile.json 和 lock.json 或 profile.lock）：

```powershell
python -B tools/mods/manager/wardrobe.py --manager <管理器根> --host <pal4_mod.exe> --root <运行根> inspect --package <已安装包ID>
python -B tools/mods/manager/wardrobe.py --manager <管理器根> --host <pal4_mod.exe> --root <运行根> authorize --package <ID> --actor 107 --part body --key actors/palactor/107/107.dff --confirm
python -B tools/mods/manager/wardrobe.py --manager <管理器根> --host <pal4_mod.exe> --root <运行根> revoke
```

Android 在已安装包详情的「预览此包的衣柜资源」中检视签名来源、选择角色和资源、填写部位，确认后发布；另有撤销入口。管理器内的预览是资源清单。进游戏自由探索后，运行时按 revision 分离加载和构建同骨架替身，沿用原姿态；撤销后恢复原绘制。不会替换战斗模型或允许停用包执行代码。Android 将许可保存于私有 mods/wardrobe/selection.json，每次构造 live 快照重新验签并生成与 PC 相同的 `wardrobe/active.json`、`revisions/<id>/grant.json`、`trust.json`、`library`。在已有 live 运行根上授权时同样原子发布新 revision，供引擎在安全刷新点采用；不改 profile、lock、包启用状态或主档。安全启动不带衣柜。缺包、升级及无效授权不会自动继承或启用；安全启动快照遇到错误时丢弃该快照中的衣柜并记录诊断。跨 APK 引擎交接未涵盖此目录，需另行接线，不应认为已支持。

## 真签名夹具与验收

给 fixture.py 一份用户提供的真实 DFF、测试密钥及已有 host，输出必须是新目录（不复制游戏的其他原始素材）：

```powershell
python -B tools/mods/ports/p9/wardrobe/fixture.py --dff <用户提供的真实模型.dff> --host <pal4_mod.exe> --key <测试密钥.pem> --out <新夹具目录>
python -B tools/mods/ports/p9/wardrobe/check.py --root <PC运行根或从隔离Android测试拉取的live目录> --host <pal4_mod.exe>
```

生成器调用真实 build.py 与原生 inspect 校验签名；check.py 再校验包及快照的身份和资源映射。它们不验证模型可被渲染，也不能替代引擎命中与画面证据。实际将生成包安装到独立测试管理器、保持停用、按上述命令授权，再检查本脚本输出；随后实际画面和切换由主代理验证。

隔离 P9 模拟器测试入口（需先构建并安装独立 P9 APK，测试签名须与 APK 相同）：

```powershell
powershell -File tools/mods/ports/p9/wardrobe/test-android.ps1 -Serial emulator-5554 -BuildRoot <Android构建目录> -Scratch <不存在的目录> -Fixture <夹具目录> -Sdk <Android SDK> -KeyStore <测试keystore>
```

脚本仅在新测试 sandbox 执行真实签名包导入、停用状态、验签预览、拒绝过期确认、授权、生成 live 快照及撤销；不启动游戏、不触碰玩家档。输出应含 `PASS wardrobe signed disabled grant snapshot revoke`。加 `-Roster <签包测试根>` 还会在独立目录分别批量导入五人、六人及非法阵型，比较启动锁及拒绝后的旧锁。Android 35 测试 AVD 已跑通两项，不等于手机游戏内的 GPU 画面验证。PC Python 模拟宿主自测：`cd tools/mods/manager; python -B -m unittest test_wardrobe`。
