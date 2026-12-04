# 战斗玩家装备选择

`CombatPlayerEquipment`作为实际Player缓存的激活服务，调用共享
`ActorManagerPlayerEquipmentAttachments::Refresh`（539EA0），不另写左右手分支。
它读取CombatPlayerModel已经复制的装备实例、装备栏0和原Role索引；
身体模型名来自实际`ActorPlayback::ModelName()`，不是请求名的假设副本。
版本号必须由调用方显式传入，用于原版替身模型分支；没有内置的版本猜测。

原Equip记录的字段映射与
`native/package/native_equipment_record_catalog.cpp`保持一致：

| 原记录指针／长度位置 | 实际字段 |
| --- | --- |
| +204 | EA_EF1 |
| +220 | EA_MODEL |
| +236 | EA_TEXTURE |
| +252 | EA_EF2 |
| +284／+288 | EA_LHAND／长度 |
| +300／+304 | EA_RHAND／长度 |
| +316 | EA_EF3 |

适配器只解析真实实例的字段；重复实例或缺失／错误类型的字段明确失败。
原版共享函数生成的请求会按模型、贴图、三个效果文本的原顺序交给必需的
`ICombatPlayerHandModels`。`CombatPlayerHandModels`用请求从原始PALWeapon
（`alternate_resource=false`时为PALObject）读取DFF与可选贴图替换，并把CPU
Actor及GPU ActorRenderer挂在当前Player模型的`ICombatChildResources`上。
`CombatSceneRender::Actors`在身体之后，以当前采样姿势中的真实
`hook_LHWeapon`／`hook_RHWeapon` frame作为手部资源的实例变换。手部资源随模型
deactivate/close清理。装备效果文本仍随请求传递；只要任一效果字段非空，
当前owner会显式报未绑定的Effect owner，不会静默省略效果。

## 本轮验证

Linux和Android x86_64都通过原包合同，实际路径为：
Player注册→绑定自有缓存→Activate→共享装备选择→手部资源请求。

- 按原Q01参数装备3586、3501，得到左手`WTA`、贴图`WTA1`及`hook_LHWeapon`。
- 按原M01参数装备第二名玩家3526、3604，得到先左后右两个`WL01`请求。
- 原始`palweapon.cpk`中这些请求的DFF成员均可读；手部失败后保留部分激活状态，
  经显式停用、关闭恢复。

旧的装备选择合同测试仍用记录接收者检查字段选择和失败回滚。离屏M01 GPU
fixture另用`CombatPlayerHandModels`验证实际DFF/贴图装载、body instance与hook frame
组合及手部绘制；若该fixture装备的任一效果字段非空，会在创建时显式失败。
`EA_EF1`、`EA_EF2`、`EA_EF3`的Combat效果播放仍未绑定，不代表完整slot-52/36流程。
共享选择使用的game_version=120300是测试输入，不代表本轮读取了原版活动进程的版本字。
原Q01／M01脚本调用参数可在用户已验证的
`I:/Games/original/gamepatch/gamedata/EditData/script/{Q01,M01}.cs`中复查；
这不是本轮在实际游戏中执行整段CSB的证据。

安卓补入完整原始`palweapon.cpk`，大小12605154字节，主机及设备SHA256一致：
`75a7bc62e9b7f442b6826309f4d1306c3bd0ce0e6b36e5dce587a21cb601eab8`。
测试与符号对应的可执行文件哈希见
`H:/PAL4/artifacts/android-mainline-wave11/final-results.json`。

下一步须实现并绑定实际Combat效果owner及原slot-52/36 render queue后，才能验收完整
Player手部效果与整段Combat Actors phase。
