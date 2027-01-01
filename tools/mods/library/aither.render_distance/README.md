# 仙剑四 渲染距离调节 MOD（VK 移植）

原作 Aither，aither.render_distance 0.2.3。[作者工程](https://gitee.com/aitherbunny/pal4-render-distance)。以该版签名 mod.json 的两项显示设置为准，不加载旧 DLL。

游戏设置 → 显示，调整“物件与 NPC 倍率”和“远裁剪倍率”，应用后重启。也可在 profile.settings["aither.render_distance"] 指定十进制字符串 object_distance_scale（1–6，默认 "3.0"）、distance_scale（1–3，默认 "2.0"）。游戏内每档 0.1；配置可指定最多 6 位小数。支持 PC VK 与 Android VK。关闭并重启恢复本机 VK 设置。

第一项覆盖 VK 原有的整数渲染距离而非再乘一次；只影响已接入原版距离插件的物件和 NPC，不改变交互、碰撞门限或让剧情隐藏人物出现。第二项同步改变实际主场景/共用战斗相机远平面及其投影矩阵，不改碰撞射线、跟随距离和第三方显式接管的相机。较远视距增加提交量与深度精度压力。配置保存规则见 ../converters/quality.md。
