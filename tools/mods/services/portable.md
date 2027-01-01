# 可替换的公开服务与批处理

本接口面向有签名、有版本的同步数值服务，不是宿主内存调用。游戏的
DevRequest、TS 的 host.services、Wasm 的 pal4.services 和已有 modService
共用当前代的解析结果和调用链。以伤害数值修正为例：

~~~json
{
  "provides": {
    "demo.damage": {
      "version": "1.0.0", "multi": false,
      "methods": ["scale"],
      "batches": {"scale": "scaleBatch"}
    }
  }
}
~~~

提供者声明 methods 中的标量函数，向量实现可省略。TS 入口除 init 外可写：

~~~ts
function scale(value:number):number { return (3*value+7)|0; }
function scaleBatch(values:Int32Array):void {
    for (let i=0; i<values.length; ++i) values[i]=3*values[i]+7;
}
~~~

Wasm 使用相同 manifest 对应的导出名。以下 C 入口使用工具自带的
pal4.h，不依赖 libc，工作区位于模块自身线性内存：

~~~c
int init(void) { return 0; }
int scale(int x) { return (int)((unsigned)x*3u+7u); }
static int slots[4096];
int pal4_batch_buffer(int count) {
    return count>0 && count<=4096 ? (int)slots : 0;
}
int scaleBatch(int* data,int count) {
    for (int i=0;i<count;++i) data[i]=scale(data[i]);
    return count;
}
~~~

向量实现必须与依次调用标量产生相同结果和顺序，建议使用纯函数。批处理不是
自动向量化或 GPU 计算。数据为有符号 i32，长度 1 到 4096。TS 接收 VM 内的
新副本，必须原地修改并返回 void；Wasm 要求返回非零、4 字节对齐的有效缓冲区
地址，批函数返回实际写入个数，写入数不符或越界视为失败。没有任何指向宿主
向量的可保留地址。激活时检查声明和导出，调用时才检查运行结果。失败不重试
有副作用的方法；对象银行的更改随调用失败回滚，脚本变量不是事务数据库。

## 消费、替换与恢复

消费者在 requires.interfaces 中声明 {"demo.damage":"^1.0.0"}。可选依赖使用
optional.interfaces，未满足时不生成调用绑定。单实现接口有多个可用包时由
profile.providers 指定包 ID；multi=true 注册所有可用实现。调用中 owner 是
选定的实现包 ID；只剩一个兼容绑定时可省略，否则必须指定。不能通过填 caller
获得其他包的依赖权限，也不能通过指定 owner 绕过版本和选择。

~~~ts
function preview(x:number):number {
    const result=host.services<{result:number[]}>({
        op:"service.batch",api:"demo.damage",handler:"scale",values:[x,x+1]
    });
    return result.result[0];
}
function once(x:number):number { return modService("demo.damage","scale",x); }
~~~

Wasm 通过 SDK 的 pal4_services(request,length,response,capacity) 传相同的 UTF-8
JSON；返回写入字节数，不附 NUL。请求与响应各不超过 65536 字节，缓冲区
不足或请求错误令本次 guest 调用失败。同一 wasm3 实例在执行中不可被重入。

不用依赖实现包名字即可扩展一个公开 i32 方法。扩展者必须有该接口的硬依赖；
每个已选实现必须匹配此版本和方法。下列片段写在扩展包 mod.json：

~~~json
{
  "requires": {"interfaces":{"demo.damage":"^1.0.0"}},
  "hooks": [
    {"target":"@service/demo.damage::scale(i32)->i32","phase":"around","handler":"bonus"}
  ]
}
~~~

~~~ts
function bonus(x:number):number { return modNext(x)+2; }
~~~

顺序为 before → around 包装 → replace 或原函数 → after。around 最多调用一次
modNext；支持 profile.hookOrder，同一目标的多个 replace 由 profile.replacements
选择。接口指纹是 UTF-8 文本 “pal4.service.v1:” 加完整目标字符串的 SHA-256；
可用 service.describe 查询。换实现保留按接口声明的扩展；针对包内部函数的
Hook 不会迁移。取消扩展并重新激活后恢复新一代选定提供者的原始方法，不会改写
原包。只有通过公共接口进入的调用经过此链；包内直接调用不是服务调用。

## 诊断与实测

在已加载的运行时使用下列 DevRequest 请求（无需开启新实例）：

~~~json
{"op":"service.describe","api":"demo.damage","handler":"scale"}
{"op":"service.call","api":"demo.damage","handler":"scale","value":9}
{"op":"service.batch","api":"demo.damage","handler":"scale","values":[9,12],"mode":"batch"}
~~~

宿主使用版本范围 ^1.0.0，可传 version 指定其他范围；包内受已解析版本约束。
describe 返回 provider、offer、target、fingerprint、hooks。batch 的 mode 可选
batch（默认）或 scalar（基准）；初始化时拒绝调用。未声明向量导出、该接口被 Hook
或提供者存在私有 Hook 时退回标量，不旁路扩展。返回实际 mode、result、calls
及 elapsedNs。calls 是计算方法调用次数，不包括 Wasm 工作区查询。计时覆盖
VM 分派、缓冲区复制和执行，不含 JSON 编解码、请求预检和跨进程传输。

game/tests/mods/p0_fixture.py 使用 --surface <functions.json> --frames --p2
生成隔离签名 fixture，交给对应 P0 探针。p2_services.py 定义两个提供者和一个
装饰器；p2_services.h 在同一运行时核对 4096 个标量结果和一次批调用结果，
打印各自纳秒耗时，不用跨机器的固定倍率作门槛。还测试参数拒绝、身份冒充、
多提供者歧义、TS 与 Wasm 的服务调用、四相组合、强制回退和 ts-only 卸载恢复。

额外迁移测试命令：

~~~text
python -B game/tests/mods/p2_rebind.py <pal4_mod> <clang> <P2 fixture 根目录>
~~~

脚本使用临时目录和临时签名密钥，串行构建备用 Wasm 提供者和 TS 扩展，
在同一个 CLI session 内执行 TS → Wasm 热换、失败候选回退、无修改扩展
迁移、错误工作区拒绝、恢复原提供者；不重签或改动已有的测试包。
