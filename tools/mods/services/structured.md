# 带契约的结构化服务（TS 与 Wasm）

普通 i32 处理器仍按 [原协议](portable.md) 使用 methods；不要把 JSON 方法塞进
methods。这里用同一代的锁和实例发布一个带状态的方法：

~~~json
{
  "provides": {
    "demo.rules": {
      "version":"1.0.0",
      "multi":false,
      "structured":{
        "score":{
          "input":{"n":"i32","tags?":["string"]},
          "output":{"x":"i32","seen":"u32"},
          "state":{
            "version":"1.0.0",
            "schema":{"hits":"u32"},
            "initial":{"hits":0}
          }
        }
      }
    }
  }
}
~~~

对象默认精确匹配，问号后缀标记可选字段，只有声明中的名字带问号。单元素数组
代表元素类型，允许空数组。叶类型为 i32、u32、number、string、bool、null、json；
json 显式允许任意可移植 JSON 子树。数值必须有限，绝对值不超过 2^53−1；
大整数用十进制字符串。类型定义深度不超过 12，数据不超过 32 层，UTF-8 编码
单个值上限 65536 字节；guest 的整条请求、响应（含包装字段）也各限 65536。
输入、输出及每一段 Hook 的返回值均校验。TS 返回值按 JSON 序列化后的内容校验，
不要依赖 undefined、NaN、类实例或 JS 对象身份。

~~~ts
function init():number { return 0; }
function score(arg:{n:number; tags?:string[]}):{x:number;seen:number} {
    const hits=host.services({op:"service.state.get"}).result.hits+1;
    host.services({op:"service.state.set",value:{hits}});
    return {x:arg.n+hits,seen:hits};
}
~~~

同一 ABI 的 Wasm 包将该方法导出为下列 C 函数（不含 init）：

~~~c
static char bytes[131072];
int pal4_json_buffer(int count) {
    return count>0 && count<=(int)sizeof(bytes) ? (int)bytes : 0;
}
int score(const char *request,int length,char *response,int capacity);
~~~

一个调用先向模块申请 length+65536 个连续字节，输入输出不重叠。内容是 UTF-8
JSON，不保证附带 NUL；服务返回实际响应字节数。返回 0、负数、越界、错误 JSON
或错误类型均导致调用失败。Wasm 消费者通过 SDK 的 pal4_services 使用下文协议，
不能递归进入同一个正在运行的 wasm3 实例。

## 调用及选择

消费者必须在 requires.interfaces 或 optional.interfaces 声明接口版本范围。通过
host.services 或宿主 DevRequest 发送：

~~~json
{"op":"service.json","api":"demo.rules","version":"^1.0.0","handler":"score","value":{"n":10}}
~~~

响应包含 generation、provider、version、result、fallback；宿主可见 trace。
version 必填，不能绕开已绑定依赖。只有一个候选时可省略 owner；多提供者
接口指定 owner。单选接口在 profile.providers 中选实现，包括替换官方包。
service.describe 的 api、handler、owner 与上述相同，返回公开 contract、target、
fingerprint 和 hooks。调用可携带 fingerprint 锁定输入输出形状，避免同版本号
下实现者偷换类型。指纹为 SHA-256(UTF8("pal4.service.json.v1:"+target+":"+
紧凑、键排序的 [input,output] JSON))。私有状态不计入公开指纹。

## 扩展、降级和卸载

扩展包使用硬依赖，Hook 绑定接口而非包 ID：

~~~json
{
  "requires":{"interfaces":{"demo.rules":"^1.0.0"}},
  "hooks":[{"target":"@service/demo.rules::score(json)->json","phase":"around","handler":"adjust"}]
}
~~~

~~~ts
function adjust(input:{n:number;tags?:string[]}):{x:number;seen:number} {
    const original=host.services({op:"service.next",value:input}).result;
    return {...original,x:original.x+2};
}
~~~

before 返回修改后的输入，around 可调用 service.next 零次或一次，replace 直接输出，
after 将输出映射为输出。replace 冲突用 profile.replacements 选择；其它相位沿用
profile.hookOrder。换成另一兼容提供者时扩展自动跟随；卸载扩展后不改原提供者。

默认严格失败。请求里显式传 fallback:true 时，如扩展在原函数之前失败，回滚
本次托管状态，再对初始输入调用一次原提供者（fallbackStage=direct）。如原函数
已返回有效结果而后续扩展失败，则保留那次原调用及其提交的状态，不重新执行
（fallbackStage=retained；其参数可能已受 before 影响）。若原函数自身失败，或
原调用前已有无法分离的装饰器托管写入，则严格失败，不重放。失败原因在 reason。

state 可省略；仅当前提供者方法可以用 service.state.get/set。状态上限 16 KiB，
每代最多 512 个已写入槽。状态与对象写入共享事务检查点，参与嵌套失败回滚、
固定战斗动作回滚和真正发布时的迁移。相同签名者、包、接口、方法、接口主版本、
输入输出契约、状态版本及状态类型才保留旧值；新 initial 只用于新槽。换提供者
或关闭后不转移私有状态。这是进程内热重载状态，不写入主存档；JS 全局变量、
Wasm 线性内存和外部副作用不在事务内。

## 验收

~~~text
python -B game/tests/mods/p3_services.py <pal4_mod> <clang> <P2 fixture 根目录>
~~~

脚本只读复制已有官方包，临时生成签名密钥、TS 提供者、Wasm 提供者和 TS
扩展，在同一个宿主会话检验依赖、类型、版本、四相组合、状态继承与回滚、
提供者换代和卸载。故意使用 JS 全局调用计数，以便发现原函数意外重放。
