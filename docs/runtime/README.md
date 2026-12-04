# 共享运行时

[源码](../../game/core/)按职责组织，头文件与实现放在模块内。[定向测试](../../game/tests/)使用相同的领域名称。[共享构建入口](../../game/core/CMakeLists.txt)

| 目录 | 职责 |
| --- | --- |
| `core` | 公共数据、计时和诊断 |
| `scene` · `characters` | 场景、相机、碰撞、角色、怪物和 NPC |
| `session` · `combat` | 开局、转场、战斗和结算 |
| `inventory` · `resources` | 物品、装备、商店与游戏数据读取 |
| `scripting` · `saves` | 脚本调度、存读档与设置 |
| `effects` | 游戏特效状态和更新 |
| [界面状态](../../game/ui/game/) · [媒体](../../game/media/) | 页面规则与音视频服务 |
| [librw](../../game/render/librw/) | 场景和角色渲染适配 |

[场景加载](ARENA_LOADING.md) · [脚本运行时](SCRIPT_RUNTIME.md) · [界面边界](UI_ARCHITECTURE.md) · [设置](SETTINGS.md)
