# 仙术仙灵重置 · Aither 0.1.12 / VK 0.1.13

[原项目](https://gitee.com/aitherbunny/pal4-magic-reset/tree/v0.1.12) ·
[作者](https://space.bilibili.com/541805)。原签名包 SHA-256
`3ebb6a19e3fc46f07af82ada08a72713ec44fb077a1ee3fb4c16037bb1c1867c`。
这是独立的 VK 重实现，签发者不冒充原作者。

战斗外打开仙术，选好当前队员，切到任一五行页（不含特技）。点「重置仙灵」或按 R，
再点是/否，或回车/Esc。成功后提示「已重置仙灵点数」。通过游戏存档保留结果。
取消或角色状态不合法不扣点；重复确认不会新增点数。只处理当前角色，花点习得的五行仙术、
各自消耗账本和实际投入的属性值一并撤销，保留总点数资格、装备贡献、特技、禁用列表及其他角色。

`skills/respec` 是独占页面动作，签名包须声明 `vk.skills.respec@1` 和
`vk.save.branch@1`。目录里的 schools 表示 0 到 4 的五系选择，position 是 800×600
设计坐标；确认和回执文字均由包提供。VK 使用原生确认窗、按钮皮肤和触控命中，不注入旧二进制。
普通 DAT 不改写。写入者组合变更可能切换私有分支；重新启用原组合即可重新选择原分支。
回归见 `../tests/field_services.py` 与 `game/tests/gameplay/player_magic_learning_original_tests.cpp`。

VK 0.1.13 开启 ledgerOnly：以当前实际载入 Magic 表的 ID、FELEMENTS、NEED_POINT 核对每笔支出，
不再用固定 50 点判断单招是否合法。总支出不得超角色当前资格；角色先天五灵、非消费习得的招式、
未选中的系和装备贡献不会被清零。五个原生系列内每系最多检查 1024 条；不增加第六系。
若旧档和当前难度的单招价格不同、账本缺招或属性不足，整笔拒绝，恢复原规则组合后再重置。
旧工程不声明此选项时保留其原始重置语义。
