# P6 私有冷档候选

原档仅以字节复制；不会改写用户来源。均尚未在手机验证。

- `I:/PAL4/objs/mod-s4/p6/slots/flight/save/2.dat`：来源 `I:/PAL4/objs/mod-s4/ports/view/route-m13/save/2.dat`，SHA-256 `8bde8ba01c5b622a33db79e00c061c50be10ce907f77bd5bbd335775b0e06e06`。原版头部为狐仙居、90500；历史 VK 测试读取为 M13/1，并使用额外测试参数将位置设为 (-1995,-182,4668) 后走出并选择御剑。**冷档本身是否靠近出口未知**；手机手动进档后需自行行走。可尝试第一人称与原版地图御剑，但不要把历史二维路线结果当成 P6 三维或手机实测。
- `I:/PAL4/objs/mod-s4/p6/slots/chenzhou/save/13.dat`：来源 `I:/PAL4/Mods/Film/game/save/13.dat`，SHA-256 `92a67e0d5c2e48e543aaae01794c8effd969d3983a923d970be8b17574576b86`。原版头部为陈州城、100200、arena 50；**不是已验证的倚栏歌榭 Q04/CN11 档**。当前位置、金钱、月桂是否出现均未知。可尝试手动进入倚栏歌榭，但不能保证满足宴会门槛。

各目录 `receipt.json` 是来源和复制摘要；它不是游戏运行证明。作者宴会席位场景为 Q04/CN11，建议至少 50000 文；目前没有核实本档钱数，不能修改或声称已满足。通过 `copy.py --source <原dat> --out <全新目录> --slot <槽号>` 可重复复制和记录原版头部，但该工具不校验全部存档、不修改钱或位置。

## 2026-12 P6 可立即试玩候选

`I:/PAL4/objs/mod-s4/p6/slots/ready/save/` 有三个从私有来源重写并原生回读的普通 DAT。独立第二次生成的文件逐字节相同；详情见 `ready/receipt.json` 和 `repro/receipt.json`。这些校验不是实际游戏加载或设备运行验证。

- 12：M10/1、剧情 61002、(-85,-3,-70)、物品 3253 为 99、金 16582，来源 `G:/codex-builds/pal4/m10-61002-wine99-checkpoint/32.dat`。经 linn 核对交互入口是 **M10/1**，酒关结算后才进入 M10/10；不要用先前错误的 M10/10 说法。
- 13：Q04/CN11、(-96.35,1.11,233.45)、50000 文，来源陈州城 100200 原档。场景记录 ID 73 取自原版数据库；位置为席边过道。quick-load 标题保留来源「陈州城」，不是实际目标场景。PC 和手机均已验证从这里直接点面板入场、邀客、选曲及付费演出，未验证改写原 NPC 对话。
- 14：M13/1、90500、(-1995,-182,4668)，来源原始狐仙居档，钱未改。

小工具 [edit.cpp](edit.cpp) 使用现有原版数据库、存档解码器、完整序列化器并再次解码核验；只接受新文件，不写入源。可用以下命令重新生成全新输出（编译好的工具在本机私有实验目录，原版数据只读）：

```powershell
python -B tools/mods/ports/p6/slots/prepare.py --tool I:/PAL4/objs/mod-s4/p6/slots/tool/edit.exe --data 'D:/Steam/steamapps/common/Chinese Paladin 4/gamedata' --wine G:/codex-builds/pal4/m10-61002-wine99-checkpoint/32.dat --chenzhou I:/PAL4/Mods/Film/game/save/13.dat --flight I:/PAL4/objs/mod-s4/ports/view/route-m13/save/2.dat --output I:/PAL4/objs/mod-s4/p6/slots/<新目录>
```
