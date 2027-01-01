# 会话对象：工厂、组件与借用

这是签名包在当前 `Runtime` 中共享的**值对象**，不解引用内存，也不保存原生指针、帧 token 或虚拟机闭包。会话对象不是原版角色、文件或 Vulkan 持有物；要访问真实调用中的原生对象，仍使用有帧边界的 `modFrame`。本接口不添加存档层，不写 DAT，退出会话或停用整个运行时即销毁。

TS 和 Wasm 使用同一 JSON 请求和响应。调用者身份由宿主绑定，不能在请求中冒充其他包。宿主激活完毕后才能使用，不在 `init` 中建对象。业务错误以 `{error:"object.stale"}` 等返回；非法 JSON、Wasm 内存越界、输出缓冲区过小等桥接错误会阻断回调。

```ts
function tick(n:number):number {
    const obj = host.objects;
    const id = "author.pack:lamp";  // 请换成当前签名包 ID
    let h = obj({op:"lookup", id});
    if (h.error === "object.missing") {
        const f = obj({op:"factory",factory:"light",lifetime:"session",
                       defaults:{power:0, color:[1,0.7,0.4]}});
        if (f.error) throw Error(f.error);
        h = obj({op:"create", factory:"light", id:"lamp"});
    }
    if (h.error) throw Error(h.error);
    const power = obj({op:"read",handle:h,component:"power"}).value + n;
    const change = obj({op:"write",handle:h,component:"power",value:power});
    if (change.error) throw Error(change.error);
    return power;
}
```

Wasm 通过 SDK 的 `int32_t pal4_objects(const char* request,int32_t length,char* response,int32_t capacity)` 传入 UTF-8 JSON。返回的是实际字节数，不附加 NUL；例如将 `lookup` 返回的完整 JSON 对象放入后续请求的 `handle`，不要自行拼出代次和序号。见 [双语言的实际签名夹具](../../game/tests/mods/object_fixture.py) 和 [游戏侧调用与断言](../../game/tests/mods/object_probe.h)。

| op | 输入与语义 |
|---|---|
| factory | 本包局部 `factory` 名、`defaults` 组件对象、可选 `lifetime`（默认 session 或 generation）。同定义可重复注册，不同定义返回 object.conflict。 |
| create | 本包局部 `factory` 和局部 `id`。创建独立组件副本，返回句柄。全局 ID 始终是创建包 ID + 冒号 + 局部 ID，即便后来移交也不变。 |
| unregister | 删除本包工厂定义，不改已创建实例的状态及生命周期。 |
| list / lookup | list 返回自己拥有、可读或可接收的 ID，按字典序每次最多 32 个，可传上一页最后的完整 `id` 继续。lookup 按完整 `id` 取本代句柄，未获授权等同不存在。 |
| describe / read | 传 `handle`。describe 返回当前所有者、工厂、生命周期、可写性和组件数；read 另传 `component`，返回 `{value:...}` 的值拷贝。 |
| write / remove | 所有者按 `handle,component` 覆盖单个组件（write 还需 `value`）或移除。其他组件不变。 |
| lend / revoke | 所有者传 `handle,to`，向已激活的脚本包授予只读权限或撤销。撤销返回新句柄，原句柄失效。 |
| offer / cancel / accept | 所有者用 `handle,to` 提出移交，或用 `handle` 取消；均返回新句柄。被指定者 lookup 后用 accept + handle 确认；此时才转让，清空借用和要约，返回新所有者句柄。尚未接受的要约不授予读写权。 |
| release | 仅所有者可主动释放。删除记录和组件；同 ID 重建不会复用旧句柄。 |

会话内的热切换在新代**实际发布**时移交状态。仅同包 ID、同验签公钥且当前仍为启用脚本的所有者保留 session 对象和工厂；generation 项、借用和未决移交全部过期。旧代句柄必须重新 lookup。仅保留库文件不算启用。移交后按新所有者判断生存期，工厂标签只是来源。更新组件结构时建议在组件内保留作者版本字段，自行做值迁移。候选失败不改旧代；固定动作结束失败会恢复进入动作时的对象状态，成功时采用最后一次写入。分叉运行时得到独立副本，不共享可写组件。

预算：每个运行时最多 128 个工厂、512 个实例、每实例 32 个借用者和 32 个组件；单请求 16 KiB，组件总 JSON 每实例 8 KiB，嵌套不超过 8 层，数组及嵌套对象每层最多 64 项。名称 1–96 个 ASCII 字母、数字、点、下划线及短横线，不含连续两点。数字限有限且绝对值不超过 2⁵³−1。越界或业务错误不写入部分组件。诊断 `status.objects` 只给 count、factories、components、borrows、offers，不公开其他包的私有值。
