# 章节渲染资源域检查点

2026-11-08。接续物件检查点与全局 Frame 检查点。目标是完整保存
ChapterSceneRenderer 实际持有的资源，不把额外主角或特效当作可忽略的资源。

新增 ChapterRuntimeState 与 ChapterSceneRenderer::CaptureRuntimeState /
RestoreRuntimeState。包含原物件/world 检查点、四个内部 player slot 的原 CPU
Actor 和完整 ActorRuntimeState、按播放 token/物件索引保存的特效 Scene/纹理
及是否已上传，还有完整的 Frame/camera/dirty-list 状态。

原 CaptureObjectRuntimeState 保持物件域限定，仍拒绝内部主角和特效。新接口不
暂停脚本、时钟、音频，也不重建 SceneObjects、ActorPlayback、EffectPlayback。
调用者须先捕获，退休实际借用者，再释放旧 renderer/device；恢复到新设备的空
renderer 后，使用 ObjectResourceRestoreFactory 恢复同一 SceneObjects。

特效 CPU 粒子、柱体、任务和随机数仍归同一 EffectPlayback。本层保存 GPU 资源
所需的已拥有 Scene 和纹理；恢复没有再次 LoadPlan、Create、BeginWaiting 或
Advance。当前 librw immediate 特效渲染器只持有纹理与临时顶点流，不分配 Frame。
若新后端/额外资源产生未登记 Frame，全局完整性检查仍须失败。

Restore 先捕获空目标设备及显式外部 actor 的全局状态，再在候选 owner 内重建
全部资源。完整资源和 Frame 层通过后才发布。失败先销毁候选资源，再恢复原目标
设备的 ambient 资源是否存在及颜色、camera/Frame 状态；失败不发布部分章节，允许
重试。RenderDevice::clearAmbientLight 使用公共 librw removeLight/destroy 释放设备
独占的 ambient，拒绝活动帧/非主目标/非 current context，不释放游戏角色借用光源。

外部 actor 必须由调用者独立恢复完整 ActorRuntimeState，并以原顺序提供；本层
不保存这些对象的 CPU 游戏状态。未提供的独立怪物、阴影、相机等 Frame 所有者
仍拒绝，包括干净根。本层接口本身不证明 GameHost 或 Android 生命周期；正式宿主的装配和独立验证见
CHAPTER_GRAPHICS_HANDOFF.md。已失去 current context 后无法补捕获精确检查点。

验证工具 pal4_chapter_runtime_checkpoint 使用原始 Q01/101/H_077 资源，对照连续
运行与退休/重建三个新 Engine 的运行路径，检查冷资源、暖主角/特效资源、原
SceneObjects/播放器地址、时钟、随机消耗、实际渲染图像及下一帧模拟。原版图像
和完整游戏一致性仍需独立验收，不以重建前后相同替代。每组图像对比附绝对 RGB
相减图，失败和历史基线均保留。具体执行结果以本轮最终审计为准。


## 本轮最终执行结果

三个新 Engine 的实际 Q01、101 与 H_077 资源交接通过：内部 slot0/3，暖缓存
特效渲染资源3项，三轮 partial candidate 失败/完整目标状态回退/成功重试。
冷状态脏根548，暖状态两轮各15；全局 Frame/相机和两个主角完整 ActorRuntimeState
相同。保留同一 SceneObjects、各物件 ActorPlayback、独立 CPU 主角播放器及同一
EffectDialog，下一步 CPU 输出与随机消耗匹配连续运行；实际提交特效几何378个
三角形。恢复不读包。三组800×600图像 RGBA 字节相同，绝对 RGB 差0，均非空画面。

旧物件域/全局 Frame 交接回归通过。原版 held 数值记录的队列、距离位值、回调及
空间关联仍精确一致。23项GL3回归22项通过；历史角色背部117像素/bbox
[388,295,415,332)保留，本轮对上一 native 输出差0，基线未替换。
Linux O2/符号 j6 全量构建及静音离屏菜单/新游戏通过；Android x86_64 APK构建
通过，未安装运行；Switch42源文件/43生产命令语法通过，无Switch应用ELF/NRO。
macOS/iOS按用户要求延期。原 DistanceOptimization 等 CPU 服务及资源读取服务
须继续存活，本检查点不是存档格式。

最终审计与失败记录位于
H:/PAL4/artifacts/librw-original-targets-20261107/chapter-resource-domain-20261108/。
以production-audit.json为准；run1～run3保留定位ambient回退缺口的失败证据，run4
为修复后的通过结果。images/含每组并排图与绝对RGB相减图。本阶段当时尚未装配正式GameHost工厂和宿主暂停；后续装配见
CHAPTER_GRAPHICS_HANDOFF.md。完整设备恢复和第一章仍未验收。
