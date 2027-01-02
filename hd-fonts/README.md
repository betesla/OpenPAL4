# 高清 UI 字体（仅限非商用）

团队确认下列四款字体可在非商用情况下分发。本仓库按该范围提供字体，用于构建和使用 OpenPAL4 高清 UI。字体归各自权利人所有，保留文件内的原始版权及许可信息。项目代码的 GPL 许可不适用于这些字体。商业使用或超出上述范围的分发请另行取得授权。

| 文件 | 字体 | 字体内部名称 |
| --- | --- | --- |
| `pal4-libian.ttf` | 方正隶变简体 | FZLiBian-S02S |
| `pal4-lisu.ttf` | 隶书 | LiSu |
| `pal4-simhei.ttf` | 黑体 | SimHei |
| `pal4-stxingkai.ttf` | 华文行楷 | STXingkai |

从源码制作游戏数据包时优先使用本目录。Windows [制作器](../tools/portable/PAL4_DATA_PACKAGE.md) 默认嵌入上述四个文件，无需在系统中安装。构建参数 `-WithoutBundledFonts` 可生成不附带字体的制作器。
