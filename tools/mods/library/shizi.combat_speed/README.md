# 四档战斗倍速 · VK 版

原作 **ShiZi-OuO**，作品 ID `shizi.combat_speed`，上游 2.0.2，本次 VK 移植版本 2.0.3。这个移植使用 VK 的签名资源和通用战斗时钟，不运行 RW DLL，不替换战斗规则、技能、队伍或存档。PC 与 Android 使用同一份包。

## 怎么用

安装并在管理器中启用后，进入战斗才生效：

- **F8** 或手柄 **RB**：1x → 1.5x → 2x → 3x → 1x。**LB** 反向循环。按住不会重复切换，非战斗不会接管肩键。
- **鼠标 / 触屏**：点击战斗画面上方的倍率，向后切一档。点击旁边的 **[ 设 ]**，直接选择档位，或切换提示、手柄开关。点 **[ 收 ]** 收起面板。
- 切换时显示约 2 秒的“战斗倍速”提示。当前档位跟随本次游戏会话，在多场战斗间保留；切换配置或重新启动后读回配置默认值。探索、菜单和影片不变速。

### 默认配置

在管理器的 profile 中设置以下字段并重新生成锁，不要编辑锁文件。没有 settings 时即为下列默认值。临场修改不会回写玩家设置或存档。

```json
{
  "settings": {
    "shizi.combat_speed": {
      "default_speed": "1x",
      "show_hint": true,
      "enable_gamepad": true
    }
  }
}
```

`default_speed` 必须为字符串 `1x`、`1.5x`、`2x` 或 `3x`。倍率是在当前模拟时钟上叠乘；同时打开游戏加速或其他时钟包时，实际倍速可能更高。总模拟工作量有宿主上限。另一个时钟包若也声明相同快捷键，宿主会在启用前拒绝该组合，取消冲突包或修改其绑定。

## 与原版的区别

保留原作品的档位、按键、提示时长和三项实时调整。原 PAL4Mods 设置页换成 VK 战斗内可点面板。提示用 VK 原生文字叠层，不使用 RW 原生提示窗。日志统一写到当前运行目录的 `logs/runtime.log`，搜索 `combat.rate` 查看载入配置、输入来源和实际时间步，不再向安装目录写 `pal4_speed_mod.log`。这里改变的是原生战斗模拟步进，不是视频、音频或独立回合制接管包的墙钟速度。

## 来源和许可证

- [作者项目](https://gitee.com/ShiZi_OuO/pal4-mods) · [更新清单](https://gitee.com/ShiZi_OuO/pal4-mods/raw/main/feeds/shizi.combat_speed/update.json) · [原始 2.0.2 包](https://gitee.com/ShiZi_OuO/pal4-mods/releases/download/v2.0.2/shizi.combat_speed-2.0.2.p4mod.zip)
- 核对原始 ZIP：67,916 字节，SHA-256 `e9d9fbff0227768b6a289f7a960dfeed53223660471e33d629243e2dfe988562`。依据归档内 mod.json 和原作 2.0.0 的 MIT 源码对照操作语义；未重用或执行其原生二进制。
- [MIT 许可证](content/LICENSE.txt)（Copyright © 2026 ShiZi-OuO）随资源打包。VK 移植签名与作者原始 RW 包的签名是两个独立身份。本工程不含任何密钥。

### 从源码打包

在仓库根目录用包含 `vk.combat.rate@1` 的工具链：

```powershell
python -B tools/mods/build.py tools/mods/library/shizi.combat_speed $output --host $cli --key $privateKey
```

作者侧通过 [content/speed.json](content/speed.json) 定义档位和绑定，不需要改引擎。档位值以千分比表示，例如 1500 即 1.5x。新的时钟包使用自己的 `combat/rate/<id>` 资源键；每个时钟可声明 1–8 档、不超过 4 个同时启用。输入与设置名均由声明绑定；键盘可选 F1–F12，手柄可选 Pad.LB、Pad.RB、Pad.X、Pad.Y。设置 `panel:false` 可制作无需显示切换栏的固定时钟。

## 倍速记忆

仅真实战斗输入切换倍率会产生待合并的 live 设置提案；绘制、加载、时间步和预演不写入。游戏下次启动从当前锁对应提案只读恢复倍率。PC 或 Android 管理器需在变更配置前验证并合并或归档提案，发生并发冲突时保留原档与提案。跨 APK 只读试玩仅本次生效。`show_hint` 和 `enable_gamepad` 仍为本次会话设置，不在此扩展中回写。不得用新的 VK 2.0.3 标签冒充上游 RW 新版。
