# 北风7P「随身视角」剧情观察者 · VK 0.5.3

原作版本与署名保持 0.4.9 / 北风7P，VK 独立重签，不复制 RW DLL。依据作者仓 2739765299101a9bdfd8ac22a7293d97c645cd88 的 [focus.h](https://gitee.com/betesla/pal4plus-mods/blob/2739765299101a9bdfd8ac22a7293d97c645cd88/source/native/beifeng7p.first_person/src/focus.h) 第 17–38 行与 [actor.cpp](https://gitee.com/betesla/pal4plus-mods/blob/2739765299101a9bdfd8ac22a7293d97c645cd88/source/native/beifeng7p.first_person/src/actor.cpp) 第 249–274 行。旧 0.5.2 在剧情中没识别 236/236J01，PageDown 还会在玩家和替身之间按镜头远近循环。旧档中可能仍有成年天河站在原点。

- [observer.ts](observer.ts) 在剧情中优先使用可见的 236J01（练剑）或 236（幼年天河），两者同时出现时优先保留本轮仍在场的旧句柄；此间 PageDown 不改变原先锁定的队员。普通玩家只允许 1001–1004。一般替身只认 101–107 及其 J/T 系列，按原作身份匹配；可见真人优先于同身份替身。临时回退不覆盖队员锁定，PageDown 只按四名队员顺序切换真实玩家，不把替身或围观者加入轮换。探索依然使用当前控制者，PageDown 复位。
- 数据来自现有 camera.provider 快照，不使用地图/台词号、脚本改写或头像猜测；每帧重新解析句柄。仅选择视点，不强行制造注视目标。原有目标丢失或过近时仍交回游戏；战斗函数、遮挡小窗与说话者身份逻辑不改。无 NPC 头骨或相机不能接管时不能宣称已从幼年眼位呈现。宿主隐藏当前 NPC 整体，并非原生 RW 逐片蒙皮遮罩；当前规则也未重制原生多 NPC 的头部距离评分、1.5 秒缺席过渡、离屏滤镜合成或远裁面。
- 原 P8 0.5.0 归档不改，prepare.py 和 editions.py 共用一个变换。未知选择器内容、重复转换或篡改源拒绝。使用 [README](README.md) 原转换和整库 --dream 入口，将输出换成全新目录。不要改已签名的 src/main.ts 或旧目录 receipt。

## 复验

在本目录运行。第一条仅 Node 24，无签发，不写 P8 包；可省略 --previous，不做旧基线对照。第二、三条须在实际新签名工程与相同版本的私有组合锁上运行。

```powershell
python -B test_observer.py --p8 <P8目录> --previous <G14的beifeng7p.first_person.p4mod>
python -B headless.py --host <G15的pal4_mod.exe> --root <新配置目录>
python -B test_battle.py --host <G15的pal4_mod.exe> --root <新配置目录>
```

再以同一份正式签包、同一锁和同一真实剧情前测试档的独立副本分别跑 Windows 和实验 AVD，录下 Q01 幼年练剑、对话、返回剧情后的连续帧及 runtime.log。先作 0.5.2 对照，不能只看装载日志。核对幼年眼位在练剑和对话时均跟随幼年身体，PageDown/触摸切换不跳回原点成年天河或云天青 223；两种模型交替时头部位置更新，既有泛黄画面及字幕仍能看见。核对回到成人镜头后重新跟随原队员，普通 PageDown 轮换、Home 退出、战斗及探索不回归。记录 camera.provider observer、slot 与真实画面；slot 可能是 NPC 序号，view/observer bind 是主控骨架，不能单独证明选中幼年。没有进入该段、失去目标、缺失 NPC 或只有 VM 回执时，不能计为实机通过。
