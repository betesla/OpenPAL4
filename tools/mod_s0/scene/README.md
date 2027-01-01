# S0.1 青鸾峰固定机位

复用 [Windows VK 静态 Q01 材质实验](../../q01/MATERIAL_STUDY.md)，不是普通游戏的 `--play`，不读取玩家档。需要 Python 3.11+、Pillow、pywin32、NVIDIA 64 位 Vulkan 驱动和 nvidia-smi。构建必须启用 `PAL4_VULKAN_MATERIAL_STUDY`，材质包应与原版数据匹配。

在仓库根目录运行。将变量分别指向构建目录、原版 gamedata、RmlUi 资源、已生成的材质包、实际的 nv-vk64.json 和私有临时目录；`$newRun` 必须是尚不存在的私有目录。

```powershell
python -B tools/mod_s0/scene/replay.py --build $build --data $data --ui $ui --pack $pack --icd $icd --temp $tempDir --output $newRun
```

脚本复制程序、DLL、SPV 和材质包，在副本中仅保留 [机位表](../../q01/material_views.txt) 首行（原版 Y 向上坐标：位置 XYZ、前向 XYZ、水平半视角正切）。每次重新枚举当前显示模式，清除继承的显示器设置，指定 `PAL4_TEST_DISPLAY=1`、`--hidden`、独立工作目录、日志与空存档目录；运行日志必须确认当前桌面为 3840×2160 且跳过保存的显示器。取景尺寸为 1920×1080。

`scene.json` 记录输入哈希、实际二进制时间、驱动、机位、命令、显示模式和逐像素差异。`q01.png` 是首次 original 的无损 RGB 预览。对比两次 original 以及每次 original 与 restore；任一不同即失败。中间材质档位不作为画面等价要求。原始日志、程序和图像仅保留在私有输出目录。

首次实测使用 2026-12-14 专用 VK 版（exe SHA-256 `2955e2f21983ca1cde3c7ee9fe6128978810f785c471a323a5bf1277c8ea7af4`），不是当前主干新构建。RTX 4080 SUPER / 610.88，三组比较均 0 像素变化，RGB SHA-256 `fdafecae439a50dc0612fa9b3b805b09f08fe5602826a357fd94e4679bdb6219`。该结果只验证静态场景可重现，不证明动态游戏、不同驱动或新版本渲染等价。
