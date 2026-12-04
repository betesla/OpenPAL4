# librw与Switch GL3后端可行性评估

日期：2026-11-05。依据根目录《PC可移植版.md》，核查当前vendored源码并进行独立PC构建。
这是选型评估，不恢复已暂停的主线，不表示已切换生产后端或完成场景／Switch验收。

## 建议

优先采用librw作为RenderWare对象、动画和GPU绘制的跨平台基础，PC先用GL3／SDL2验证，
再由Switch复用。通用缓冲区、纹理、骨骼蒙皮、基础材质及渲染状态应优先复用库实现，
避免持续扩展一套平行的通用渲染器。

当前版本不能原样完整替换原RenderWare SDK。适合的架构是：共享游戏代码→现有平台无关
边界→librw及必要的PAL4插件／管线；严格数值和碰撞兼容保持窄边界。
输入、媒体、CPK、CEGUI排版和游戏规则继续复用现有模块。

## 最初静态评估记录（由下文运行验证补充）

- 库：aap/librw，固定提交18532c2e13efbc1aa43f0b00b4459831f9414de0，MIT。
  版本与选取范围见third_party/librw/UPSTREAM.json；已有PAL4补丁见PAL4_PATCHES.md。
- portable/runtime生产默认PAL4_LIBRW_PLATFORM=NULL；当前生产绘制走项目GLES渲染器。
  独立验证目标显式选择GL3，不修改默认值。
  不能仅把NULL改为GL3就认为实际消费者已迁移。
- 独立Linux x64配置GL3／SDL2成功，SDL2版本2.30.0；RelWithDebInfo（O2／符号）、j6
  编译63个步骤后生成librw.a，退出码0。有上游编译警告，不能称为无警告构建。
- 构建目录H:/PAL4/builds/librw-gl3-assessment-20261105。
  命令与产物SHA256见H:/PAL4/artifacts/librw-gl3-assessment-20261105/verification.json。
- 最初静态评估未运行GL3应用；后续实际运行结果见下文。未构建Switch ELF／NRO。
  静态库构建成功只证明该PC工具链能编译相关代码。

## 可复用和需要补齐的边界

| 能力 | 当前源码证据 | 处理建议 |
| --- | --- | --- |
| Frame、Clump、Atomic、Geometry、纹理、相机 | 对象与流接口存在 | 以真实资源核查后成为实际owner；不能强转原SDK对象布局 |
| HAnim、Skin、动画插值 | hanim.cpp、skin.cpp、anim.cpp与GL3 skin管线 | 优先复用；核查混合动画、骨骼绑定和每个skin的数量 |
| GPU基础绘制与状态 | gl3pipe／raster／render／device | 优先复用，减少手写通用GL层 |
| UV动画CPU计算 | 当前项目已经接入并有专项对照 | 保留已通过成果；仍需把更新后的矩阵送入实际绘制管线 |
| BSP世界扇区 | World::render仅遍历clump，源码注释明确缺少world sectors；World无BSP streamRead接口 | 复用已有内存BSP解析，转换为librw Geometry／Atomic绘制；保留必要扇区／裁剪语义，不重写GL底层 |
| PAL4光照贴图／双纹理／UV变换 | GL3 MatFX只专门分派ENVMAP，其余退回默认；默认shader只采样tex0 | 在librw管线机制中补PAL4材质shader／绑定，不能因枚举存在就当效果已实现 |
| 原始碰撞树查询 | vendored核心未提供对应rpcollis toolkit实现 | 保留已获准的窄兼容模块；最近命中等游戏规则复用已有GameWorldCollision |
| PTank／PrtStd与集合billboard | 当前库清单未提供完整对应工具包 | 复用已有共享粒子模拟；quad／材质／提交尽量使用librw对象与绘制接口 |
| 自定义插件与回调 | 库支持registerPlugin／stream回调；未知插件会seek跳过 | 显式注册PAL4所需元数据、生命周期与回调；读成功不等于语义保留 |
| CEGUI与视频叠加 | 游戏已有独立渲染和媒体消费者 | 先复用，明确同上下文状态交接；可将CEGUI纹理quad提交适配到librw Im2D，保留布局和字体逻辑 |

GL3 skin当前CPU数组与shader均为64矩阵。须按每个实际skin／hierarchy核查并在装载时检查，
总Frame数量不能直接当作skin骨骼数。原代码上传循环没有可据以宣布支持任意骨骼数量的保证。
若实际资源超限，优先在该管线扩容或分批，不能默默截断。

## Switch可行性及具体构建缺口

Switch复用GL3路线有源码基础，图形设备主要仍走通用SDL2／GL代码，
不代表存在一套独立deko3d原生渲染器，也不能据此承诺比现有Mesa／GLES链更快。

当前接入有三处明确构建工作：

1. 现Switch toolchain设置CMAKE_SYSTEM_NAME=Generic并定义__SWITCH__，未设置
   librw根CMake用于分支的NINTENDO_SWITCH。应统一平台识别。
2. 若进入NINTENDO_SWITCH分支，NXFunctions.cmake要求nx_generate_nacp／nx_create_nro；
   当前自定义toolchain不提供这些CMake命令。可为仅库构建解耦打包工具，沿用项目现有打包链；
   不应仅为librw另维护第二套完整发布流程。
3. 根CMake设置了LIBRW_PLATFORM_GL3_REQUIRES_OPENGL=OFF，但src/CMakeLists仍无条件
   find_package(OpenGL)并要求导入目标，该变量未用于控制此逻辑。需改为目标平台依赖选择，
   通过devkitPro portlibs导入SDL2及实际Mesa／GL／EGL依赖，避免误找主机库。

设备创建还需统一窗口／上下文owner：GL3 SDL2的startSDL2当前自行SDL_CreateWindow和
SDL_GL_CreateContext，不能在现游戏上下文之外无意再创建一套设备。
应限制实际可用profile、保留800×600的4:3渲染目标与等比输出，并核查字体／视频叠加。

## 严格对照与其他平台

已有原SDK／EXE数学证据表明librw普通sqrt、点变换顺序、一般逆矩阵及flags生产规则
不总是逐位一致。采用GL3不取消数值合同，也不要求因此放弃librw的对象和绘制能力。
将必要差异限制在已授权兼容边界；可验证的库实现继续复用，避免全面重写其数学系统。

Android源码有GLES loader与shader profile路径，但独立GL3库PC编译不证明Android设备兼容；
还须处理跨编译依赖、Activity／surface与设备恢复。iOS不因GL3自动获得Metal后端，
现阶段保留上层平台无关接口，不把另写Metal作为第一章前提。

## 推荐验证与迁移顺序

1. 在现PC可移植目标旁增加隔离GL3验证目标，先不改现GLES生产链；统一对象、窗口与上下文owner。
2. 原CPK→共享内存资源链→真实Q01场景与角色；先验证基础Geometry／Atomic和GPU skin。
   可以复用现有解析结果建立librw对象，不要求先把所有原始文件reader替换一遍。
3. 接PAL4光照贴图、UV动画、透明树木、天空和billboard管线；核查真实插件数据与销毁。
4. 同资源、时间、相机和输入与PC原版对照，保存并排图、绝对RGB差异图、帧耗时、
   CPU／GPU时间、draw数、上传字节和内存。只编译或只看到三角形不能作为迁移通过。
5. 通过一个消费者再迁移一个；全部实际消费者迁移前保留旧路径供对照，迁完再清理。
6. PC链通过后Android冒烟和整段对照；Switch编译仍遵循第一章通过后或用户另行指定的约束。

方案取舍依据应是原版正确性、真实缺口和测得性能，不按新接口／模块数量推算完成比例。
本评估建议优先复用librw，本轮未执行生产后端切换。

## 后续验证记录

2026-11-05已落实[独立GL3原资源验证目标](../../tools/portable/librw_gl3_probe/README.md)：
原CPK的Q01/Q01场景、clip/clipNA/sky环境层和101角色已通过实际librw对象完成
800×600 offscreen绘制、读回与释放。454个lightmap draw已使用PAL4专用ObjPipeline，
Skin/HAnim实际GPU蒙皮、原始法线/surface、真实UVA多时刻、小地图与CEGUI状态交接、
完整mip链、D3D9像素中心边界、设备重建及默认NULL后端回归均有专项通过记录。
当前实际设备是RTX 4080 SUPER/Mesa D3D12，不再仅为最初llvmpipe软件试跑。

静态组合画面包含37个NPC/GOB资源、127个玩家Atomic和实际地图标记。没有运行剧情，
没有激活全部原版效果。完整原版视觉一致性仍未通过：叶片、角色阴影、动态效果/时钟及
局部UI细节仍有差异。不能把功能合同全部通过提升为整章/全画面验收。
完整命令、退出码、原始对照和差异图位于
`H:/PAL4/artifacts/librw-gl3-complete-20261105/`，最终清单为`validation/validation.json`。

结论：librw作为主要GPU对象/状态/提交/蒙皮基础的路线已有实际运行证据；仍需PAL4特殊
插件/效果适配，尚不能原样全量替换。没有切换移动生产消费者，也没有Switch性能结论。

2026-11-06开始落实运行时分层：场景桥/材质实现已从probe提取为`pal4_librw_scene`，
组合验证通过不暴露平台类型的`portable::SceneRenderer`消费。后续以librw为主路线推进，
五个平台、无原Windows DLL发布依赖和实际主循环迁移门槛统一记录在
[后端迁移记录](RENDER_BACKEND_MIGRATION.md)，不能仅凭静态组合验证切换完成状态。

## 主要源码入口

- third_party/librw/src/gl/gl3device.cpp：上下文、profile、shader及状态。
- third_party/librw/src/gl/gl3skin.cpp：GPU skin；gl/shaders/skin.vert：64矩阵。
- third_party/librw/src/gl/gl3matfx.cpp：实际MatFX分派；gl/shaders/simple.frag：默认单纹理。
- third_party/librw/src/world.cpp与src/rwobjects.h：World现有能力边界。
- third_party/librw/src/plg.cpp：未知插件跳过与可注册的流回调。
- ports/runtime/src/bsp_scene.cpp：现有原BSP与lightmap内存解析。
- ports/runtime/PORTABLE_REUSE_AUDIT.md：已有PC／移动游戏规则共享及重复收敛记录。


2026-11-06 后续：Linux 实际入口默认 librw，共享章节资源/玩家/NPC/GOB矩阵消费者
已接通，12渲染合同及2实际程序冒烟通过。新游戏到Q01/N01首句对白；菜单/特效等旧
GLES消费者与五平台宿主适配仍待迁移。当前状态详见后端迁移记录，不代表整章通过。

主菜单世界/透明云层随后接入实际Linux入口，保留粒子中间调用，15渲染合同+2实际程序
冒烟通过；菜单原EXE同帧视觉验收、其余效果和五平台适配仍开放。该进展强化主后端
路线的生产消费证据，不改变原版全画面尚未通过的结论。
