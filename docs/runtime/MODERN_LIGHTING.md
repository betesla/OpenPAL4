# 第二阶段：深度空间光影实验

> 2026-11-20：本页保留历史实验说明。用户反馈草片异常、人物正面棱面感，
> 已确认全屏深度法线补光不适合作为材质实时光照方案。新的青鸾峰实验见
> [Windows 原生实时材质预览](../../tools/portable/material_lighting_preview/README.md)：
> 停用原光照贴图和顶点烘焙 RGB，改用模型/蒙皮法线，并单独生成角色投影。
> 新预览不调用本页的全屏方向光/AO；旧截图和运行记录只代表历史实现。

2026-11-18：在第一阶段的抗锯齿/调色之外，新增基于真实场景深度的空间处理。
Linux/SDL 使用 `--modern-lighting` 开启两阶段；F6 切原始/增强，F7 切第二阶段/第一阶段。
默认关闭。`--modern-render` 仍仅启用第一阶段，避免改变旧命令的含义。

## 实现与架构

`SceneLightingPass` 与 `ScenePostProcess` 分开，由图形适配 owner 管理。
`ChapterGraphicsServices::ApplySceneLighting` 是章节的显式呈现阶段，位于世界、
人物和原有阴影完成之后，粒子、CG、对白和 UI 之前。不开启时不分配 GPU 资源。
游戏光源、材质、动画、相机、剧情和存档数据不因该效果而改变。

- 将单采样 RGBA8 + DEPTH_COMPONENT24 目标复制到独立颜色/深度纹理。
- 使用实际相机 near/far、viewWindow 和投影类型重建视空间位置，匹配 librw
  正 Z 视空间与 X 翻转；平行相机采用线性深度。
- 从较连续的相邻深度重建可见表面法线，避免轮廓处跨表面差分。
- 8 个方向、每方向 3 个半径样本的屏幕空间环境遮蔽；半径为游戏世界单位，
  投影采样有像素上限、距离衰减和法线偏置，背景不作为遮挡体。
- 用相机基向量将固定世界主光方向和世界上方向转换到视空间，提供暖主光、
  冷环境补光和半球环境色。它作用于已烘焙的颜色，不是 PBR 或材质级光照替换。
- 按重建距离混合蓝灰空气色。1200 世界单位之后逐渐起雾，密度 .00018，
  上限 .82；天空/清屏深度保留原色。它与原场景已有雾可能叠加，需逐场景调参。

`gles_pass_state.h` 统一保存/恢复两阶段使用的 GL 状态，覆盖两个纹理单元和
sampler、上传缓冲、framebuffer、program、VAO、viewport、写掩码及相关能力开关。
资源支持尺寸重建、显式释放及 context-loss Abandon；不借用游戏纹理所有权。
`status.json` 的 `modern_lighting_frames` 记录实际执行次数，区别于开关请求。

## 验证

现有宿主配置需要 `PAL4_HOST_COMBAT_UI=ON`、`PAL4_PORTABLE_OPENAL=ON` 和 CEGUI。
构建最多 j8，与其他构建合计不超过仓库的 10 任务限制。

```bash
cmake --build /path/to/build --target \
  pal4_scene_lighting_contract pal4_scene_post_process_contract \
  pal4_chapter_graphics_services_contract pal4_scene_lighting_preview -j8
EGL_PLATFORM=surfaceless /path/to/build/pal4_scene_lighting_contract
```

第二阶段 GPU 合同覆盖距离雾、背景保留、接触 AO/前景无黑边、主光方向、平行相机、
恶劣入站状态、双纹理单元/sampler/PBO 恢复、后绘 UI 精确颜色、尺寸变化、释放重建、
非有限输入拒绝。第一阶段合同仍须通过，保护共用状态恢复代码。

`pal4_scene_lighting_preview GAMEDATA WORLD SCENE POSE OUTPUT` 是冻结资源预览，
读取原 CPK 和显式相机/人物位置 fixture；使用同一几何、动画时间与 UV 时间分别输出
`original.rgba`、`soft.rgba`、`lighting.rgba`（800×600 顶向 RGBA）。
它不推进剧情、不修复存档续行，不包含动态游戏粒子和完整阴影 owner；不能当作游戏流程验收。

## 范围与剩余限制

目前仅接入共享 librw 章节世界绘制入口。Legacy GLES 会拒绝第二阶段选项，
Android/Switch 未开放平台开关；战斗独立绘制、系统菜单三维预览尚未接入。
输入深度仅包含写入深度的表面，透明物/水面不能当作完整几何参与遮蔽；
屏幕外物体无法投影遮蔽。深度重建法线不等同于人物 authored/蒙皮法线，近景可能显出面片。
没有新增实时投影阴影、法线贴图、体积光、光追或 HDR。

宿主测试证据在 `H:/PAL4/objs/modern-lighting-preview-20261118`。
旧 0/96 档在 SDL 宿主加载后虽读到 M01/1、Q01/Q01，但仍显示 Loading，
因此没有将这些运行计为室外图像通过；不在本次光影工作中绕过就绪门或修改存档状态。
完整场景表现、可见窗口键盘切换、跨平台性能仍需按实际验证范围分别记录。

## 2026-11-18 本机结果

- GCC 13 / Release `-O2 -DNDEBUG`，完整 SDL 程序、两阶段 GPU 合同、图形服务
  CPU 生命周期合同及冻结资源预览均构建通过；构建并行 j8。
- llvmpipe（LLVM 20.1.2）第二阶段 GPU 合同通过，800×600 单通道约 8.951 ms、
  640×480 约 5.947 ms；第一阶段合同回归也通过。这是软件渲染观测，不是显卡/掌机性能。
- 最终完整程序使用私有设置和原 CPK，新游戏 Q01/N01 运行 18 秒，退出 0、
  `gl_error=0`，`modern_lighting_frames=362`，实际到小山猪首句；不是只检查开关。
- Q01/Q01 冻结资源预览使用从 96 号档加载出的实际相机基向量和人物位置，
  不推进剧情；三种模式分别重画同一几何/UV/姿态。三图均产生 1,920,000 字节，
  GL 无错，已目视检查原始/增强对照。远树空气色、石阶接缝和地表光照变化可见。
  角色使用统一 C01 第 0 时刻与 yaw=0，未声称还原该档全部动画/朝向。
- 可运行入口 `H:/PAL4/objs/modern-lighting-preview-20261118/modern-lighting-preview.cmd`，
  自动进入私有新游戏并跳影片；旧第一阶段启动脚本转到此入口，历史二进制/截图保留。
  本次未自动打开可见试玩窗口或验证实体键盘 F6/F7，启动器依赖本机 WSL 环境。
