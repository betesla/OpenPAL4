# 随身商店 · Aither 0.1.28 / VK 0.1.29

[原项目与接入指南](https://gitee.com/aitherbunny/pal4-pocket-shop/tree/v0.1.28)。
原签名包 SHA-256 为 `8b7c6f9b7a686f1af96b46d2708c473772c94db15ad367ea1b7f72f47031f37b`。
此工程是独立的 VK 重实现，签发者不冒充原作者，不包含旧 DLL、游戏数据库或图像。

在可自由移动的场景，同时按住左右 Ctrl，按主键盘 **1**，或点屏幕左上「随身商店」。
普通商店按主线、支线及特殊掉落条件开放。把包设置 `full_stock_hotkey` 改为 true 并重启，
再用左右 Ctrl + **2** 或「作弊商店」忽略进度，同时开放锻造装备。小键盘、单侧 Ctrl
不触发。用方向键、回车或点选进入类别；交易沿用原版列表、分页、数量、实价、确认、
背包和金钱。取消交易返回分类，Esc、右键或「离开」关闭分类。请通过游戏存档保留结果。

## 作者接入

资源 `trade/catalog`（独占，`vk.trade.catalog@1` + `vk.save.branch@1`）。
`content/catalog.json` 的每行是 [游戏 ID, 最低主线, 第二条件全局槽, 最低值]。
槽 0 为主线，其余按 VK 的 48 槽数组。它由原版作品的 Good 表 900–929、950–963、966、968
提炼，包含 474 个常规条目、9 个特殊材料和 54 个锻造装备；不替换剧情商店。
`source` 为 table / sell / additions；`group` 为装备 0、物品 1、图谱 2。
自动上架基于已挂载有效数据库与物理基线的新增 ID 差集，排除原有商店在售、
当前表已列、任务类、无效类别和非正售价。仅识别可真实入库的游戏数据库定义，
不把纯脚本私有背包伪造成原版物品。每批最多 128 件有效扩展商品。关闭原生交易列表回到分类页后，若该类还有其他批次，
点下方「上一批 / 下一批」或按 PageUp / PageDown 循环进入；直接重选分类回到首批。
原生列表内部的左右翻页仍是切换物品类型，不是换批。
batchLabels 声明两个按钮并启用分批，extraLimit 是批次大小；不声明时保持旧的截断方式。
physicalShopBaseline 为 true 时，排除已售 ID 用物理原版 shopdb.db，不误删仅新增到 MOD 商店的货物。
新增商品若要保留剧情门槛，须明确声明供货解锁条件；自动识别不推断其他商店的复杂剧情。

供货包声明 `vk.trade.catalog@1`，将清单映射到独立的 `trade/supply/<供货ID>`。
若同时新增数据库行，仍按数据库契约声明对应的存档隔离能力。示例：

```json
{"schema":1,"goods":[
  {"shelf":"items","item_id":3000,"unlock":{"main_progress_at_least":20200}},
  {"shelf":"equipment","item_id":9001,"requires_mod":"example.weapon","unlock":{"completion_flag":"pal4.m15.sword_scene_completed"}}
]}
```

每份清单至多 256 条，另支持 recipes。自定义完成标记在主目录 flags 映射为全局槽，
普通模式遇未知标记保持锁定。进度和标记需同时满足；作弊也不跳过缺包或缺定义。
手动清单使用单独签名包的 `trade/supply/manual`，覆盖同类别同 ID，显式条目优先于自动。
与原生 RW 版的差异：不读任意散装 JSON；两个普通清单争用同一商品会明确拒绝，
请删除重复声明或为同一资源键选胜者。VK 分类面板适配触控，不复用 RW 窗口或内存地址。

原版 DAT 不改写。写入者组合决定私有分支，改作弊设置沿用同一分支，增减写入包可能切换分支。
回归见 `../tests/field_services.py`。
