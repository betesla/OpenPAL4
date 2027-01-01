# 独立引擎源码补丁

`engine_patch.py` 仅接受可信、显式提供的 Git 补丁；不运行构建、测试或补丁携带的
脚本，也不发布。目标必须不存在，父目录已存在，且不能与该仓库任何已有 worktree
互相包含。提交必须是完整小写 commit 对象 ID，补丁必须匹配完整小写 SHA-256：

```powershell
python -B tools/mods/weave/engine_patch.py --repo <原仓库> --commit <完整commit> `
  --patch <补丁文件> --sha256 <补丁sha256> --output <全新目录>
python -B -m unittest discover -s tools/mods/weave -p test_engine_patch.py -v
```

工具在目标父目录下创建专属临时 worktree，禁止 hooks 和已配置的外部 checkout
filters；确认 detached HEAD 后，用同一份内存补丁依次执行 `git apply --check` 和
`git apply`，成功再通过 `git worktree move` 发布到指定目录。不会信任分支名或
缩写提交；不修改现有工作树的源码。补丁不会自动提交，输出工作树的 diff 即可审阅。
退出码非零表示失败；失败后只清理自己的临时工作树，不执行全仓 prune。若 Git
无法移除该临时注册会明确报错，需人工检查仓库元数据。成功结果为包含 commit、
patchSha256 和 worktree 的 JSON。

补丁内容是被赋予源码修改权限的原生代码，不是沙箱：应由调用者独立核对作者、
补丁和基线；本工具只证明输入哈希及 Git 可应用，不证明补丁安全、可编译或适配。
禁用工作树过滤器可能使依赖 Git LFS 的文件保留仓库内指针，需由后续受控流程处理。
