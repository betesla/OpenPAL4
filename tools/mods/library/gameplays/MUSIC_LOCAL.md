# 私有音轨离线导入（不随项目提供音乐）

**状态：只有作者目录元数据，以下四包的真实成员和实机效果均未验证。** 工具不下载、不联网、不签发作者身份、不调用播放器，不修改安装目录或存档。需要用户明确授权的本地原始 ZIP、作者签发的同版 update.json 和原始 64 字节 update.json.sig；缺任何一项都不生成工程。不支持用压缩包文件名、目录标题、第三方公钥或自行打包代替来源证明。

| 原作者目录 ID | 版本 | ZIP 字节数 | 私有项目约束 |
|---|---:|---:|---|
| dbqw.bgm_221_231 | 0.2.2 | 265175916 | 限定到已收录的 2.21 / 高特效 / 2.31 之一 |
| dbqw.bgm_24_25 | 0.2.1 | 152675794 | 限定到已收录的 2.4 原始/优化/修复或 2.5 普通/优化/简单/融合之一 |
| dbqw.bgm_27 | 0.2.1 | 242889572 | 限定到已收录的 2.7 普通 / 优化 / 简单之一 |
| dbqw.bgm_merged | 0.2.1 | 174590700 | 不跟随玩法，声明与上三包互斥 |

前三套的目录意图是自动跟随；未取得原包的真实映射规则，**不实现也不宣称自动匹配**。仅当原包确属单一平面音轨集时，允许手动 --bind 到一个明确的玩法，生成原 ID、依赖该玩法精确版本的扩展。更换玩法应先停用它，不可把它当作原版自动回退。多个包含不同曲目的子目录、未知声明或同名文件均拒绝。合并版不得传 --bind。所有包默认不启用。作者目录署名为懷●尐┡蔢，签名中的实际创作者单独保留为 origin.signedAuthor，来源发布者与本地 VK 签名者不可混同。

## 操作

Python 3.11+ 和已有 cryptography 环境。所有路径显式提供，拒绝 UNC、相对输入、链接、既有输出。使用本地私有磁盘，不要置于同步或公开目录。先核对，不指定输出：

    $d = 'tools/mods/library/gameplays'
    $src = @('--id','dbqw.bgm_27','--package',$authorizedZip,'--feed',$signedUpdateJson,'--signature',$rawSignature)
    python -B "$d/music_local.py" @src --inspect

检查返回 verifiedSource=true、converted=false，仅证明双签和全部成员摘要。输出前 12 个路径、字段名和扩展名计数以便判断格式，不会导出音频。现收录目录 extra_sources.json 中的 music-excluded 没有 ZIP 哈希；脚本只采用固定发布者 P-256 公钥校验过的原始 feed 字节所声明的 SHA-256 和大小，另比对当前目录 ID、名称、版本、尺寸和来源。校验独立 mod.json + mod.sig 后，逐项对照清单、归档和摘要，拒绝旁加载。来源接口依据同仓 upstream.py、extra_fetch.py 与原 PAL4Plus 工具 p4mod.py 的 create_package、publish_feed。目录 URL 只是字符串比对，脚本没有下载选项。

    python -B "$d/music_local.py" @src --bind dbqw.ymlx_v27 --output $newPrivateFolder

转换只接受显式签名的 schema 1 纯内容项目、平面 gamedata/Music/<文件名>.mp3 或 gamedata/PALMusic/<文件名>.mp3 及受限的 MPEG Layer III 帧结构，单曲不超过 64 MiB。这里是转换器白名单，不是这四份原包的已知布局。包含 RST/SMP、混合脚本、DLL、未知容器、别名、额外元数据行为、未知跟随规则时请停留在 --inspect，切勿改后缀或绕过验签。结构验证不保证解码成功。签名及结构任一步失败均不会发布工程。

输出 projects/<id>/mod.json 与 content 下的描述符、store/<sha256>、blocks.json 和 sources.json。沿用 [现有分块器](../../streams.md)，4 MiB 分块后逐块重组核对摘要。**store 是用户私有音轨内容，不是可公开的散列索引**。请勿提交、转发或加入公共目录。只在用户授权范围内用既有本地工具生成 VK 个人签名包，无须编译引擎：

    python -B tools/mods/build.py "$newPrivateFolder/projects/dbqw.bgm_27" "$newPrivateFolder/dbqw.bgm_27.p4mod" --host $hostExe --key $localDevKey

宿主无需新增 API：game/app/sdl/media.cpp:135–144、175–178 在 PAL4_MOD_COMBAT 下按低位 ASCII 名查询 palmusic/<文件名>.mp3，未命中回原 Music/*.smp。game/core/mods/streams.cpp:49–108 校验签名挂载、键、描述符、块和冲突；播放器仍按单曲整首读取，绝非绕开 64 MiB。安装前核对实际请求名和原曲名；没有真实命中证据不能算完成。验收时用同一签名包与私有块，分别在 PC/Android 校验缺块、坏块拒绝、错误玩法依赖、合并版互斥、同一请求的替换命中及关闭还原；不改存档或原曲。不得仅凭目录条目、元数据和哈希测试宣布听感或完整移植通过。

## 离线自测

    python -B tools/mods/library/gameplays/test_music_local.py

临时测试只用零字节、一次性测试签名和元数据，不生成任何有效音轨。测试密钥只在测试进程内替换，正式 CLI 不接受公钥参数；专测测试公钥对正式验签拒绝、即使元数据校验通过也不能把零字节当音乐、ZIP 越界/重复/未知文件、更新身份漂移、哈希损坏、绑定/互斥及真实分块器去重。
