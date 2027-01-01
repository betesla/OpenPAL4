# 安装本地移植目录

此入口读取 tools/mods/library/assemble.py 生成的扩展目录，不是 APK 的内置清单。先安装受信任的基础包；目录中应有 index.json 的 entries 映射、packages/<ID>.p4mod，流式资源另有同级 store/<小写 SHA-256>。整体保留该结构，不解包或移动单个内容块，不要放入签名私钥。

- Windows：MOD 管理器 → 离线移植目录；按 Ctrl 或 Shift 多选或全选，输入单独取得并确认归属的 64 位十六进制 Ed25519 **公钥**，检查前置并安装。
- Android：MOD → 导入 → 离线移植目录。用系统目录选择器选包含 index.json 的文件夹，不选 packages 或 store。多选、检查前置、粘贴经独立核对的公钥、验签后检查原作者及版本，再点确认安装。目录应由本机可用的文件提供器提供；不需要额外存储权限。
- “PAL4 VK 社区移植（本地测试签名）”是该入口的本地来源说明，并非声称原作者签署了 VK 版。索引不授信。双方都检查每份签名包、大小、摘要、原作者署名和来源、版本、所需包及接口。仅为本批确切 ID 保存公钥；不会从目录导入 trust 或授予前缀。已钉住的其他密钥或同版本不同内容直接拒绝。
- 目录内的包级前置随选中项目安装；其他签名者须先分批安装。目录外的基础包或前置须已安装。可选实现请明确选一个，或先单独安装。安装只入库，**不等于启用**。版本、冲突、接口胜者及顺序在管理器启用/应用配置时由原生解析器裁决。互斥版本可同时安装，先停旧再启新；也可用配置一次性切换。PC 更新当前启用版本后需重新预演并应用，旧活动代不自动改写。Android 使用原仓库提交及回退策略。
- 目录上限 8 MiB 索引、4096 条，按本次含前置的选择限制 160 个、512 MiB，每包仍限 64 MiB。大体积流式块不计入压缩包预算，按签名描述符去重校验。资料包以原有签名资源和块安装，不会执行附件。本入口不增加文档阅读器。失败或取消可能保留已验摘要的缓存块，但不会提交部分安装、临时信任或自动改动存档。普通文件多选及实际激活限制不变。

## 验收

在本目录执行 python -B test_offline_collection.py。该组仅模拟原生 inspect / stream-plan；密码学、实际签名包和 Android 需另验。

Windows 可用 check_collection.py 验签入库、两次切换并停用；--out 必须是不存在的新目录。BASE_KEY 和 PORT_KEY 分别为已核验的基础包和移植者公钥。单批可将 --all 换成多个 --pick。此驱动不会启动游戏：

    python -B check_collection.py --host PAL4_MOD_EXE --base OFFICIAL/library/pal4.base.p4mod --base-key BASE_KEY --directory DIST --key PORT_KEY --out NEW_PRIVATE_ROOT --all --enable aither.sword_flight --enable aither.enemy_hud

Android 仪器入口 AndroidModsContract.runOffline(application, treeUri, signer, null, "aither.sword_flight", "aither.enemy_hud")，要求真实本地目录的 SAF 读取授权。null 代表全选；指定 ID 集表示分批。使用新建沙箱及 APK 内置 base，检查错误公钥和预检未写仓库，真实验签、内容块、安装回读、切换、准备启动目录和停用，最后清除自建沙箱。不调用游戏。既有 run 入口包含数量限制、自动前置、不得静默选择替代提供者和伪造作者的轻量负例。

## 安装包附带的资料

作者可把 `docs/<本包 ID>/index.json` 和文档声明为本包的内联资源。索引是 UTF-8 JSON，示例：

~~~json
{"schema":1,"id":"demo.guide","files":[
  {"path":"说明/入门.txt","resource":"docs/demo.guide/0001.txt","size":3,
   "sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}
]}
~~~

上例正文为三个字节 `abc`。资源键和包内文件应使用相同扩展名。可选 `txt/pdf/doc/docx/xlsx`，最多 1,024 个非空文件、索引不超过 512 KiB，仍受签包总预算限制。相对路径显示在 ZIP 内，不能使用绝对路径、设备名、空段、回退段、文件和目录重名等。正文原样保存，不把旧编码统一转码。

- Windows：在管理器选中已安装的包，点 **导出资料**，另选一个未使用的 ZIP 名称。Android：安装后打开包详情，点 **导出资料 ZIP**，用系统文件选择器确定目标。无需启用，不改活动配置或存档。不要把签名当成文档内容安全的保证，管理器不会自动打开文档。
- 两端只从本机受信归档调用 [共享校验](../../../game/core/mods/document_index.h)，复核包 ID、摘要、每条资源的归属、长度和内容摘要；按签名字节区间再次核验后才交付 ZIP。无法从外部索引、下载地址或别的 MOD 引用正文。`pal4_mod documents FILE TRUST` 只返回清单与区间，不写玩家指定路径。桌面端设置 `PAL4_DOCUMENT_HOST` 为 CLI 完整路径后运行 `python -B tools/mods/manager/test_mod_documents.py`，覆盖真实签包、身份变动、坏索引和禁止覆盖。
