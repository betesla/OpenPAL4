# VK MOD 二进制资源与外置块（schema 1）

普通 `.p4mod` 仍按原流程验签、解析 profile、生成 lock，不需要为不同平台重打资源包。想替换小文件，在 `mod.json` 增加 `vfs/` 键；想按需读取大文件，在包内放签名描述符、包外放内容块。两者都只声明逻辑路径，不授予任意宿主文件系统访问权。

## 作者操作

1. 准备自己的输入文件。以下命令在仓库根运行，输入、工程、发行子目录相互独立：

   ```powershell
   python -B tools/mods/streams.py private/movie.bin example/content/movie.json release/store
   ```

   默认每块 4 MiB；例如 `--chunk-size 1048576` 改用 1 MiB。工具只读一块，遇到相同摘要复用已有文件，发现损坏则报错且不发布新描述符。输出的 `size` 是逻辑长度，`chunks` 是逻辑块数，`unique` 是不同块数，`physicalBytes` 是去重后的总字节，`writtenBytes` 是本次新增字节。拒绝链接和带 `..` 的输入路径。
2. 将资源映射写入工程的完整清单（以下只是字段片段）：

   ```json
   {
     "resources": {
       "stream/movies/opening.bin": "content/movie.json",
       "vfs/ui/icon.png": "content/icon.png"
     }
   }
   ```

   键使用小写 ASCII 和正斜杠，遵循清单既有的可移植路径规则。包内文件位于 `content/` 或 `shaders/`。同一完整键的胜者由已有 resolver 选择；不要将相同逻辑路径同时声明为 `vfs/` 和 `stream/`，也不要用文件名遮蔽目录。普通剧情、角色、着色器等既有专用资源键不自动成为通用文件。
3. 按原有 [构建流程](README.md) 使用树外作者密钥签名，示例：

   ```powershell
   python -B tools/mods/build.py example release/demo.movie.p4mod --key $privateKey --host $hostExe
   ```

   分发 `release/demo.movie.p4mod` 和 `release/store/<sha256>`。不要把密钥、原始游戏档案或原始大型文件放入发行目录。整个小包仍有 64 MiB 上限，外置块不占小包额度。若逻辑文件内容变化，重新切块、更新版本、重签小包，不复写旧摘要。只有实际接入通用 VFS 的消费者能使用这些文件；切块本身不新增解码器、渲染能力或联网下载。

## 精确格式与读取边界

描述符是 UTF-8 JSON，恰有四个字段。示例对应 3 字节 `abc`：

```json
{"schema":1,"size":3,"chunkSize":4194304,"chunks":["ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"]}
```

- 三个数值都是无符号整数；`chunkSize` 是 64 KiB 至 8 MiB 的二次幂。`chunks` 按逻辑顺序列出 SHA-256（64 个小写十六进制字符），可重复，空文件使用空数组。数量必须恰为 `ceil(size/chunkSize)`；非末块均满，末块长度由总长推出。一个摘要只允许一种物理长度。
- 单份描述符最多 8 MiB、65,536 个块。默认块长支持到 256 GiB，8 MiB 块支持到 512 GiB。一个挂载表最多 65,536 个逻辑文件、1,048,576 次块引用、256 MiB 的描述符与直挂内容总量。
- 调用者传入可信私有目录下的实际 `store` 路径。目录本身和块不能为符号链接或重解析点；块必须为单链接普通文件。文件名只能是描述符摘要，描述符不提供路径或 URL。块的最终真实性来自已签描述符和对块全量重算的 SHA-256，不能依赖尺寸或缓存元数据。
- PC 管理器的 [本地导入和配置校验](manager/README.md) 不等于自动获取外置块。作者也可以调用 `pal4_mod stream-plan FILE TRUST` 查看单包需要的摘要与物理长度；`pal4_mod plan DIR TRUST PROFILE [LOCK]` 的 `data.streams` 只列有效胜者。两条命令都不验证磁盘上是否已有块。

## 宿主使用

```cpp
pal4::mods::Streams files(store_directory);
files.mount(lock, library);                 // 已验包及与之匹配的 resolver lock
files.verify(false);                       // 可选：检查存在性与长度；true 强制全量重验
auto expected = files.expected();          // SHA-256 -> 物理长度，跨文件去重
std::array<char, 4096> page{};
auto n = files.read("movies/opening.bin", offset64, page);
```

单包可使用 `files.mount("stream/movies/opening.bin", package)`。挂载不读外置块，失败不改变原表。查询 `contains/owner/size/read` 使用去前缀逻辑路径，ASCII 大小写不敏感。64 位偏移等于 EOF 返回零、超过 EOF 抛出 `ModError`；跨末尾只返回剩余字节。读取中出错须丢弃本次输出，不将部分结果当成成功。并发读取共享最多 16 MiB、256 个已校验块的 LRU，未命中时串行校验一块，未验证的字节不会返回。后续外部篡改不改变已缓存的可信副本；`verify(true)` 始终绕过缓存。更换 generation 时应建立新挂载表再发布，不覆盖正在使用的对象。

独立 C++ 测试见 [streams_tests.cpp](../../game/tests/mods/streams_tests.cpp)：复用真实小块构造 8 GiB + 3 字节的逻辑文件，测试跨界、冲突、损坏、并发和驱逐，不需要创建大型档案。Python 侧在 `tools/mods/manager` 运行 `python -B -m unittest test_manager`。
