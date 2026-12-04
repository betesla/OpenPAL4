# CombatWorld 原包资源进度

更新时间：2026-11-11。此模块只负责加载原 CombatWorld area BSP、16 字节 lightmap config 和材质纹理，供 Scene/GLES renderer 消费；它不等同于完整 PAL4 `NativeCombatWorldResources` 或可玩的 CombatSystem。

## 原路径与复用解析

native `NativeCombatWorldResources::Load(root, region, scene)` 使用 `root/gamedata/PALWorld/{region}/{scene}.cpk`。Combat Start 把 region 设为 `CombatWorld`，area 来自本次请求；归档读取 `{scene}/{scene}.bsp` 与 `{scene}/{scene}_ltMap.cfg`。IDA 文档区分 Combat mapper 0x6706E0 与普通 PALWorld mapper 0x6704C0。`ArenaSource::OriginalDirectory` 现已将嵌套 CombatWorld 目录映射到对应 area CPK。

旧实现直接用 `PackageReader` 解析 BSP 并要求 diffuse 纹理存在；这条实现现已退役，因为它与 `ArenaSource::ReadOriginalWorld` 的缺失 diffuse 行为不符，也让 Combat scene 重复解码同一 BSP。

当前 `CombatWorldResources` 保留原 area 路径和 16-byte config，但通过共享 `ArenaSource` 调用 canonical `ReadOriginalWorld("CombatWorld", area)`，复用 `world.flr`、可选 UVA、原始材质过滤与 package cache。`Lease::Source()` 和 `Lease::World()` 将相同资源源和已解析 Scene 借给 Combat actor/environment owners；`CombatWorldScene` 的 leased-world 构造不再重新读取 BSP。安全 area 名仍决定 `<game_data>/PALWorld/CombatWorld/<area>.cpk`。短 config、缺失 CPK/config、损坏数据或 parser 错误会拒绝并保留空状态。Lease 阻止 reset/area replacement；释放后可加载其他 area。

## 验证与边界

历史 host probe 曾以 `I:/Games/original/gamedata` 成功加载真实 `PALWorld/CombatWorld/M01.cpk`，覆盖 area/property、非空 Scene、同区重载、借用期 reset/replacement 拒绝、release/reload，以及不存在 M02 时保持空状态。M01 CPK SHA-256 为 `7CA3800E6C8D5646F14029259502C6BB73745B7D666BFFC56BC6F7970925B18B`。Canonical loader 迁移后的合同与 Combat Start 双 2501 集成测试待 root 在共享 pilot build 中运行。

独立 Android EGL pbuffer probe 已在 `emulator-5558` 运行，不安装 APK：`CombatWorldResources` 加载真 M01 CPK，`GlesRenderer` 上传 3,041 个 BSP triangles、136 draws、33 textures，并完成 1280×720 GLES readback。早先仅将 native 数值覆盖到 `OrbitCamera` 的捕获被拒绝：姿态算法并不相同，不能作为原相机近似。

修正后的探针在 `pal4_portable_game_camera` 上链接共享 `GameCameraSystem`，向 camera slot `2` 传入同一组 `CombatCameraAccess::Setup` 参数，使用 `GameCameraSystem::Matrix` 输出相机矩阵。`emulator-5558` 上 Android `Google SwiftShader` 运行通过，readback 无 GL 错误；M01 仍为 3,041 triangles、136 draws、33 textures，JSON `visible_pixels=921600/921600`（该计数只是与固定背景色比较，不是几何覆盖率）。画面显示地面和石笋。投影采用共享 camera API 默认 near=`1`、far=`10000`、view_scale=`0.5`；生产 SDK 相机投影设置尚未核实，也没有同姿态 PC/SDK reference capture，因此不声称与原版像素或投影等价。RGBA/PNG/JSON 输出：`H:/PAL4/objs/combat-world-gpu-probe-android-x86_64/M01-shared-camera.*`。独立进程返回成功后，临时设备目录 `/data/local/tmp/pal4-combat-world-gpu-probe-camera2-20261029` 已删除。

当前 portable Scene 解析不重建 native `NativeWorldAsset` 的 RenderWare clumps、UV dictionaries、SDK world/camera attachment 或 `MatFxWorldSectorPipeline`。可加载的 CPU BSP 不表示这些对象已接入 ChapterHost Combat Start；本模块尚未接 Entry、CombatWorld frame/UI/events、actor roster 或 M01 战斗路线。也未解除普通 Arena 的非空怪物/路径门禁，不应计入本轮 Switch 可玩包。

`CombatStartOwner` 通过 typed lease handoff 从 `CombatRuntimeOwner` 取得资源源和 area Scene；`CombatSceneRender` 准备该 Scene，并在 stage/model 全部 detach 后释放 GPU world，再由 RuntimeOwner 释放 area lease。完整 native world 行为仍需逐项验证 clump/UV/照明、camera/event 与目标平台 owners。
