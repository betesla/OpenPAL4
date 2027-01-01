# 帐里人 / 第一人称 · 私有 VK 可编辑工程

此目录只从用户本机资料构造和验签，不下载音乐或其他资源、不执行 RW DLL、不启动游戏、不发布。原作者北风 7P；VK 包由本机指定 Ed25519 密钥签名，不是原作者 P-256 签名。

| 原作 | 原目录版本 | P8 VK 输入 | 此次 VK 工程 | 内容与差距 |
|---|---:|---:|---:|---|
| `beifeng7p.dream_trial` 色关：帐里人 | 0.1.6 | 0.2.0，118 资源 | 0.2.2 | 接回交酒分支的公用镜头与头像；保留 62 条对白、46 次成功路线房间镜头、天河单人战斗和胜利返回财关。战后断点可按本包凭据直接恢复送别。离线检查不替代玩家或手机验证。 |
| `beifeng7p.first_person` 随身视角 | 0.4.9 | 0.5.0，TS director | [0.5.3](OBSERVERS.md) | 保留探索、剧情/战斗选择、受击看队友、瞄准、触摸/按键入口；修正 P8 试验归档默认开启小窗为默认关闭，遇遮挡仍可自动开。战斗实际目标采用同轮通用战斗快照（详见 BATTLE.md）；剧情对白只使用显式且仍有效的身份，其他情况使用原相机的真实目标点或交还原相机，不从头像猜说话者。 |

每个 `mod.json` 写入当前原版 `origin`（ID、版本、SHA-256、作者、sourceKey、签名 feed）及独立 `legacyPortVersion`、`legacyPortSourceVersion`。VK 版本顺延，避免把旧 P8 客户端误当降级；调用目录装配时需要主程序允许“VK 版本 ≠ 原目录源版本”，仅 origin 与原目录精确比较。梦境仅更新节点与试玩说明，复用既有素材；第一人称的构建转换同时更新战斗与对白导演逻辑，不冒充完成未实测的画面行为。

## 输出与验证

- `generated/projects/<id>` 是可以用既有 `tools/mods/build.py` 的可编辑 SDK 工程；第一人称含 `src/main.ts`，剧情主要为已签节点 JSON 与素材。`generated/packages/<id>.p4mod` 是本机签名结果，`generated/{trust.json,profile.json,profile.lock}` 是与原官方基础包的私有组合。
- 当前本地作者仓 2739765299101a9bdfd8ac22a7293d97c645cd88 的两份已签 feed 以目录中的 P-256 公钥验签、摘要/版本对齐；两个作品源码相对 P8 使用的 007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22 无差异。第一人称已安装的 0.4.9 原清单签名与所有载荷也已验证。**梦境原始发行 ZIP 未在所查目录找到**：feed 的签名和声明摘要不是对 ZIP 实物的验签；对应输入是按实际信任表验签、固定 digest 的本机 P8 包。
- 历史 0.2.1/0.5.1 VK 包通过真实宿主构建验签、组合 plan/replay；本次 0.5.3 转换尚未构建签名；`editions.py` 的 `editions(root, upstream)` 重验作者 feed、P8 原 VK 包、工程逐文件和修改规则，输出 `(id, project_path, upstream_row)`，供主代理接入 assemble。
- `test_prepare.py` 3 项通过（坏包、重复成员、越界/路径穿越）；`story_check.py` 静态检查 94/98/99/100 酒 × 胜/负/逃 12 条路径及两个恢复入口、62 条语音、胜利交还；P8 自带 check 也对原签名包通过。旧版 `headless.py` 曾对 0.5.1 在真实宿主 VM 跑 7 个响应；当前新增身份/重复头像/遮挡用例和 0.5.3 均尚未执行真实宿主验证，更不是游戏或设备测试。
- P8 包含用户本机已有的音频、私有试玩档和衍生数据，输出只限私有验证；不将音频/存档、游戏数据或密钥放进补丁、版本库或对外发行。实际对外提供前应由用户自行确认素材/档案可分发性。

## 重建与作者编辑

参数由调用方提供，工具不内置本机路径；需要在 `PYTHONPATH` 中提供原作者 PAL4Mods 的 `p4mod.py` 以验证签名。使用未存在的树外目录：

```powershell
$env:PYTHONPATH='<本地 pal4plus-mods/tools>'
python -B prepare.py --out <全新目录> --p8 <P8已签目录> --host <pal4_mod.exe> --repo <本地作者仓> --revision <已验作者commit> --registry <sources.json>
python -B test_prepare.py
python -B story_check.py --project <输出目录>/projects/beifeng7p.dream_trial --p8-tools <SDK的tools/mods/ports/p6/trial>
python -B headless.py --root <含packages与profile的签名目录> --host <pal4_mod.exe>
```

使用 SDK 修改 TS、节点或素材后须重新构建签名及计划锁；`editions()` 的来源严格审计只接受上述已核对版本，改作不能继续冒称字节等于 P8 输入。手机用通用 HUD 的人称切换、换人、小窗按钮及触屏拖拽；PC 用 Home、PageDown、End/Alt，需在对应宿主分别实测。当前触屏/剧情切镜、真战斗、被遮挡小窗和存档恢复没有本轮实机证据。

## 尚需的最小通用能力

1. 将战斗实际可靠目标/行动阶段以有版本的 camera.provider 快照公开，在目标可靠时使用 `combatTarget`；不可用时保留显式空值；不可按作品或场景特判。
2. 使用版本化 `dialogueObservation`：显式 story speaker 必须命中当前唯一可见实体；没有权威身份时 speaker 为 null，头像仅当图片信息；游戏相机 target 是世界点，不声称是说话者，世界段遮挡仅覆盖场景几何。场景或对话变化释放身份，目标不可用交回原版。
3. 在 PC 和 Android 验证通用触摸/输入焦点释放、临时单人遭遇、胜/败/逃后的私有存档及原版财关交接。均为宿主通用接口/测试，不需要给这两个包加原生 DLL。

## 显式对白语义与导演输入

story 节点的 dialogue 可选 `speaker`：`{"kind":"player","slot":0,"offsetY":57}`、`{"kind":"npc","name":"NPC_NAME","offsetY":57}`、`{"kind":"object","name":"OBJECT_NAME"}` 或 `{"kind":"guest","name":"role_1"}`。名称为真实实例的精确名字/角色标识，offsetY 可省略或限定 -200..200。该声明只作为作者声明；引擎在本场景检查唯一、可见、在场实体后绑定当前 dialogue 的 generation/id，随后逐帧校验实际实例，失效即丢弃。没有该字段的旧节点及原 giTalk 调用不变。

`camera.provider` 增加 `dialogueObservation` schema 1：`portrait` 只是图像成员，`speaker` 是已验证的显式 entity 或 null，`identitySource` 说明来源；`camera` 是实际原相机目标 **点**，不声称它是实体；`occlusion` 标明 world.segment、起终点及不覆盖动态物件。多人共享一张头像时不会合并或按图片推测；无头像也可由显式身份定位，独立物件有明确 kind，未声明的物件/说话者则保持未知。目标不可用时导演返回 yield，而不是猜剧情或演员。

以上为通用接口和可再生转换，现有 P8 输入没有附加臆造 speaker；请主代理合入 battle.py/battle.ts 后运行 headless 与 PC/Android 实机校验。此增量未运行游戏、编译或进行设备验收。

## 帐里人 0.2.2：同一结算，两种恢复

- 对照北风 7P 的 0.1.6 `briefing.cs.inc` / `scene_entry.cs.inc`，达到 99 坛或超时打赢仙翁后，酒仙翁的分支台词不同，但都须先切到 010 和韩菱纱 103G 再发下一句。原作没有“识破”选择。6 句酒关队员台词附加明确说话者；私房替身不推断成原队员。导出与装配都验证原作者文本、左右头像及 46 个镜头和等待位，且只改指定摘要的 JSON 节点。
- 通用战斗步骤可选 `"recoverWin":{"from":"door","to":"epilogue"}`；必须有结算、前后两个同节点独立 checkpoint，禁止共用恢复标签。仍在安全位置发布，不保存房间、战斗、句柄、VM 或指令位置。剧情恢复先按原章节、作者身份、流程签名及声明迁移匹配，再读同一 DAT 中本包的 `encounter.1`。仅同票据、节点、参与者和效果的已提交胜利能重定向；无凭据按原战前入口，不接受缺凭据直达战后，信息矛盾按错误回退。旧包不声明时保持原规则。作者要使用独立的一次性结算票据，不能在可重复任务复用同一票据。
- 本工程显式迁移旧版 threshold。中断后加载同一个私有恢复 DAT，重新触发酒关结算：未胜重新入梦；已胜且未交还则从 farewell 重建房间和天河、神女，执行原样的最后三句、退出并交还原脚本。正常胜利越过该重建段，不再加载房间或额外黑屏。3600 经验记在私有凭据，不写主档。失败与逃跑不颁发凭据，不进入胜利财关分支。
- 旧工程回归：`python -B test_dream.py --previous-project <0.2.1工程> --p8-tools <tools/mods/ports/p6/trial> --repo <作者仓> --revision <已验commit>`。只读 3 个原始 JSON 和清单，不构建、不启动玩家。
- Windows 真实验收：`python -B recovery_live.py --p8-tools <tools/mods/ports/p6/trial> --exe <新玩家> --data <游戏数据> --profile <仅基包及本包的已签配置目录> --slot <entry-12.dat> --out <全新树外目录> --control <仅基包的配置目录> --normal`。可另加 `--legacy <旧版未胜的私有恢复DAT>`。每次启动使用原有隐藏测试窗口与测试屏策略，仅向本次精确匹配窗口发送互动。验证副本以非满状态开始，胜利提交后中断，读取私有凭据、主队数值，再分别测试停用、恢复送别及完整不中断流程。以真实输出的 report.json 和每轮 runtime.log 为准，不将此脚本作为手游运行证据。
- 也可用 `--legacy-win <同一试验种子、同密钥、非满状态的旧胜利恢复 DAT>` 代替本轮战斗，专测 schema 2 → 3 的送别恢复，报告将明确标注 archived。旧档不改签、不改写；若作者或存档命名空间不匹配必须拒绝，禁止伪造胜利。
- 如果手头只有另一位移植签名者制作的历史档，不应把它当作当前移植版的回归基线。用 `assemble.py profile` 从已验签的 0.2.1 目录与本轮基础包另建单作品配置，再用 `acquire_legacy.py`（参数同 `recovery_live.py` 的 `--p8-tools --exe --data --profile --slot --out`，profile 指向旧版）真实运行战前中断、胜利后中断两条路线。将输出下 `interrupt/game/private/.resume/save/0.dat` 和 `victory/game/private/.resume/save/0.dat` 作为新版 `--legacy`、`--legacy-win` 输入。两份 DAT 保持原样；未发生实战、没有结算凭据或发生二次授奖均不得计为通过。
