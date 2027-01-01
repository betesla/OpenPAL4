# 超级速度 · VK 版

[道安澜原作](https://gitee.com/asdsay/pal4_mods_by_dodge) · `daoanlan.super_speed` 0.1.0。[原发布说明](https://gitee.com/asdsay/pal4_mods_by_dodge/raw/master/feeds/daoanlan.super_speed/update.json)及同版本作者包的开关、枚举和默认值均已核对。这里用 VK Hook 独立实现，不含原 DLL，不修改游戏文件。

启用后带队角色默认按当前步行或跑步速度 **1.5 倍**移动。探索画面点击或点触第二行「移动开 / 移动关」及各个档位；若面板隐藏，点右上角「MOD UI +」。可先关掉再选档，重新开启时按所选值生效。仅影响本次运行，不写入存档。高速时可能跨过狭小事件点，请先关掉再接近。

| 配置 `settings["daoanlan.super_speed"]` | 说明 |
|---|---|
| `enabled` | 布尔值，默认 true |
| `speed` | 125、150、200、300、400 分别代表 1.25、1.5、2、3、4 倍。510、1020 是固定世界单位/秒，不区分走跑。VK 0.1.1 用 choices 明列七档，其他值在计划阶段报 settings.invalid。运行中非法请求返回 -1，不改变当前档。 |

[脚本](src/speed.ts) 使用 `@engine/player::moveSpeed(i32)->i32` 的 after 阶段，传入与返回均为速度 ×1000，倍率按前一层结果计算；固定档覆盖正速度，零值仍为零。它不改控制器基础速度、转向、动画、剧情、战斗时钟、NPC 或坐标。方向、后退比例、碰撞及地面判定仍由 VK 处理。与其他速度 MOD 一起启用时注意 Hook 顺序，尤其固定档会替换前序正值。

复验：以官方基础包、本包和自动剧情的默认签名配置运行 `python -B tools/mods/library/tests/daoanlan_playback.py --host <pal4_mod.exe> --profile <配置目录>`，检查真实 Hook、两种开关、各档位和移除恢复。游戏内用同一段平路、同一输入时长分别试步行和跑步；倍率档保留差别，两个固定档应不再区分走跑。对比战斗和剧情等待，不能因本包变快。
