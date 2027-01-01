# 画质增强和抗锯齿（VK 移植）

原作北风7P，pal4plus.graphics 1.4.0，[作者主页](https://space.bilibili.com/109801988)。依据实际签名面板。VK 本身支持抗锯齿、各向异性采样及等比视频；移植的是三个选项、启动选择与裁切策略，不执行 D3D9 补丁。

游戏设置 → 显示：MSAA 关闭（默认）、2×、4×、8×；AF 关闭（默认）、2×、4×、8×、16×；过场视频保持完整画面（默认）或填满宽度。保存后重启。profile.settings["pal4plus.graphics"] 对应字符串 msaa_level、anisotropy（"off"、"2x" 等）和 bink_scaling_mode（"fit" 或 "fill_width_crop"）。不支持的采样由 Vulkan 降档，实际值看 runtime.log 的 active；不同时安装另一个 render/display 策略。停用重启恢复设备级偏好。

测试时用自有的 4:3 静音片段和 16:9 输出，完整画面应左右留边、填宽应上下裁切。不修改原片源，不处理音频。适用于 Windows、Android 共用的 Vulkan 播放器。
