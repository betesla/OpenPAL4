# S1.4 只读客户端

管理器：`python launcher/tools/mod_preview.py HOST LIBRARY TRUST PROFILE [LOCK]`

独立编辑器仓库：`python tools/vk_mod_inspect.py HOST LIBRARY TRUST PROFILE [LOCK]`

两者仅调用 host 的 `plan`，不启动 VM、不写输入；原样保留成功结果的 `lockSha256`、`lock` 和 `functions`，并分别附加 `preview`（提供者、资源、与可选旧锁的字段差异）或 `inspection`（函数目录、Hook 链）。差异只是对已有锁字段比较，不是第二套依赖解析。未提供旧锁时 `before` 为 null，不表示运行中的状态。host 返回失败时转发其 JSON 和非零状态；无法启动 host、输出不可解析等客户端异常使用 `client.error`。这些工具不证明目标已实际加载或调用。
