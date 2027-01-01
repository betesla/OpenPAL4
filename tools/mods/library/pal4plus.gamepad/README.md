# SDL 手柄 1.3.0

原作者及原地址见 mod.json，原作品 [PAL4Plus](https://gitee.com/betesla/pal4plus-mods/tree/host-v2/packages/pal4plus.gamepad)。VK 独立资源移植，不含原生 DLL，不替代 SDL 驱动。需要 pal4.base 和 vk.input.controller@1；input/controller 选一个提供者。切换本包或设定后请应用新配置。

与 VK 固定手柄支持不同，安装后在 PC 和 Android 均可选择连续/数字方向、阈值、反轴、灵敏度和脚本自由视角策略，使用同一份签名资源；不要求编译时开启现代手柄默认值。手机未接手柄时保留虚拟触控。键盘、鼠标或系统焦点变化沿用主机分发，手柄输入后 250ms 内忽略鼠标抖动引起的光标模式切换。

| 设置 | 默认 | 说明 |
|---|---:|---|
| modern_controls | true | 连续方向；关时左摇杆用 WASD 数字方向，右摇杆不转镜头 |
| invert_camera_x / invert_camera_y | false | 水平和垂直反转 |
| camera_sensitivity | 120 | 20–360 度/秒，俯仰限制 ±89° |
| run_threshold | 62 | 5–95%，原作 0.62；低于它走路 |
| fast_run_threshold | 88 | 6–100%，原作 0.88；有效值至少比跑步阈值高 1 个百分点 |
| preserve_free_camera | false | 连续模式下，脚本请求切换相机模式后恢复原模式；不忽略剧情脚本 |

场景：A 交互/按住跳跃，X 放标志，Y 迷宫技能，LB 小地图，L3 换领队，R3 循环相机距离，Start 系统页，十字键上/左/右/下为角色/物品/装备/仙术。系统页肩键切主栏、扳机切子栏，商店肩键切分类。方向、系统页肩键/扳机和商店肩键按住 300ms 后开始重复，随后每 110ms 一次；同方向十字键和摇杆不叠加。失焦停止读取手柄，切回后先松开按键、左摇杆回中，再重新操作。战斗指令盘左摇杆选扇区，回中转攻击，X 攻击、Y 防御，LT 加 X/A/B 尝试点击三个可用换人钮；菜单、禁用或隐藏控件不能越权。以 SDL 映射的逻辑键为准，缺按键的原始设备不保证全部可用。

验证：game/tests/mods/controller_policy_tests.cpp 参数为此目录。实机先无包，再挂本包，将 run_threshold/fast_run_threshold 设为 25/40、camera_sensitivity=240、invert_camera_y=true，在相同存档同一半推幅度对比快跑和俯仰；关连续方向比较八向和右杆无效。依次测试菜单页、战斗换人（先松 LT 不应再确认）、转动后回鼠标、拔手柄、退出到标题和停用包。验证日志 controller mounted；最终以实际角色/相机、菜单选择和参战名单为准。
