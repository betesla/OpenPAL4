# 锻冶与注灵图谱的属性预览

原版 `SmithWindow::OnPrescriptionListClick` 在选中图谱时立即刷新两块文字，
不以选中装备、持有材料或允许执行为前提。`UpdatePrescriptionItemName`
读取图谱 +0x18 的说明，`UpdatePrescriptionItemDescription` 在非铸造页读取
+0x28 的属性。字段顺序见 `GameDataParameterRegistry` 和
`GameDataParameterFieldNames`。`PRA_EF2/3/4` 是按装备类型选择的特效，不是属性说明。

共享 RmlUi 的商店与系统入口都保留 `PRA_DESCRIPTION` 并在适用部位旁显示灵蕴或潜力需求。
右下 `EditPrescriptionAttr` 先显示原表 `PRA_PROPERTY`，再每行显示至多两种材料的
「持有数/所需数」，给执行按钮留出空间。铸造页使用成品和装备材料，未改用此字段。

验证：运行 `pal4-recipe-product-contract <原版 gamedata 目录>`，检查 44 个锻冶、
52 个注灵图谱在未选择装备、零材料时仍显示原始属性，并回归 54 个铸造图谱。
手测在系统或商店中进入注灵，选择「怒气」(8095)，不点装备即应看到「被普通攻击命中，气额外增加3」；
切至「吸魂」检查长属性和四种材料，再切换锻冶、铸造检查没有残留。
