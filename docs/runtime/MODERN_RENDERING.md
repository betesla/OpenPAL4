# 现代柔和画面实验

当前第二阶段已于 2026-11-18 增加深度雾、屏幕空间环境遮蔽和主光/环境补光呈现，
使用 `--modern-lighting`，详见 [第二阶段](MODERN_LIGHTING.md)。下文保留第一阶段的实现和历史结果。

2026-11-17：第一阶段为可关闭的 LDR 场景后处理，使用现有游戏资源。
Linux/SDL 试玩入口支持 `--modern-render`，F6 在原始/增强之间切换，默认关闭。
`status.json` 的 `modern_render` 字段记录实际开关。

## 已实现范围

- 场景边缘 FXAA，独立于 MSAA，不改变原有单采样默认值。
- 把场景输出按 sRGB 编码解释，在后处理中转换到线性空间计算再编码输出。
  这是既有 LDR 输出的呈现假设，不表示整个旧材质管线已完成线性光照改造。
- 固定曝光、柔和高光压缩、轻度冷阴影/暖亮部和饱和度调整。
- 对高亮区域做九点邻域采样，生成小范围、低强度的 LDR Bloom。
  已截断的原始高光无法恢复，因此不称为 HDR。

`ScenePostProcess` 属于图形适配层，由 `ChapterHostGraphics` 拥有。
SDL `DrawChapter` 在三维场景 MSAA resolve 后执行它，再绘制原有渐变覆盖层；
对白和菜单继续由其现有绘制阶段处理，视频和主菜单不套用场景通道。
实验开关只存于图形 owner，不进入脚本、剧情、存档或数值对照状态。
场景纹理在首次启用时分配，尺寸变化时重建；资源支持 Release 与上下文丢失 Abandon。
通道恢复 framebuffer、viewport、program、VAO、纹理/sampler、像素上传缓冲、
写掩码和相关开关，不能依赖调用者留下默认 GL 状态。

本阶段没有加入实时太阳阴影、SSAO、PBR、法线贴图、体积雾或光追；
也没有把增强开关接入 Android/Switch 的平台入口。
共享资源 owner 可编译这些平台，但首次启用和性能需各平台独立验收。
当前验证目标为普通章节场景，完整战斗、菜单三维预览与所有过场仍需专项检查。

## 历史试玩

旧 Linux 试玩使用 F6 切换滤镜，F12 保存内部帧缓冲。该入口已退役，下面的独立渲染合约仍保留。

## 验证入口

`tools/portable/librw_host_probe` 使用 `PAL4_HOST_COMBAT_UI=ON`、
`PAL4_PORTABLE_OPENAL=ON` 和有效 `CEGUI_SOURCE_DIR` 配置后：
建议采用 `-O2 -DNDEBUG` 的 Release 配置；本次宿主 GCC 13 的默认 `-O3`
在既有 `equipment_inventory.cpp` 上触发数组边界编译诊断，未修改该业务代码。

```bash
cmake --build /path/to/build --target \
  pal4_scene_post_process_contract -j8
EGL_PLATFORM=surfaceless /path/to/build/pal4_scene_post_process_contract
```

GPU 合同覆盖黑色不抬灰、颜色改变、亮部邻域泛光、后绘 UI 精确颜色、
低亮度斜边 FXAA、恶劣入站 GL 状态及像素上传缓冲恢复、
800×600/640×480 尺寸往返、释放后重建。
测试报告 GL renderer 和 30 次通道执行平均耗时；这不是全场景 FPS，也不是掌机预算。
真实资源场景与关闭模式需用相同存档/机位配对观察。

构建、真实资源场景及截图结果另记录于本机 `H:/PAL4/objs/modern-render-*20261117*`。
完整游戏覆盖和 Switch/R36S/Android 性能尚未验收。

## 本次宿主结果

2026-11-17：完整 SDL 试玩目标和 GPU 合同使用 GCC 13、Release `-O2`、j8 构建成功。
EGL 离屏合同在 llvmpipe（LLVM 20.1.2）通过；800×600 两轮平均通道耗时
4.468/4.578 ms，640×480 为 3.234 ms，均为每轮 30 次、含 `glFinish` 的软件渲染观测。
不能将其换算为 GPU 或掌机性能。

原始/增强模式分别以独立配置和相同原始 CPK 从新游戏运行 25 秒，
均退出 0、`gl_error=0`，到 Q01/N01、Story0=10100、小山猪首句对白。
两次捕获是同一场景/机位的独立运行，动画/粒子时刻不保证逐帧一致；不作为数值等价验收。
已目视检查 `comparison.png`：增强模式边缘较柔和、亮部稍收敛，画面变化较克制。
未新增真实光源和阴影，不能将此结果描述为已完成现代光照改造。

本机可运行入口：`H:/PAL4/objs/modern-render-preview-20261117/modern-render-preview.cmd`。
2026-11-18 起这个旧入口转到第二阶段；新程序中 F7 可回到第一阶段。
该脚本使用 WSL Ubuntu 和该机已有依赖，不是可分发的 Windows 原生包。
私有资源根通过 gamedata 目录链接读取原 CPK，配置和存档写入独立根；
测试用根已移除继承的 monitor/window-mode 选择，全程使用 offscreen 驱动，无可见测试窗口。
