# VK MOD 面板与跨平台输入（P0）

只有 `ui/panels/` 下的签名资源是声明式面板，普通 `ui/title` 等资源仍然是数据。
在 `mod.json` 中声明资源和同包接口（以下是片段）：

```json
{
  "resources":{"ui/panels/example":"content/panel.json"},
  "provides":{"ui.actions":{"version":"1.0.0","multi":true,"methods":["run"]}}
}
```

`content/panel.json`：

```json
{"format":1,"id":"example","title":"示例","modal":false,"controls":[
  {"type":"button","id":"action","text":"执行","action":"run","value":1,
   "x":40,"y":80,"width":180,"height":48,"bindings":["key:F6","pad:X"]}
]}
```

`run` 必须是编译器登记的 TS 数值函数或 Wasm 导出，签名 `(i32)->i32`。宿主从
lock 取包名，验证接口、版本和方法，先走 [UI 参数 Hook](engine-hooks.md)，再调用该包。
返回值可通过 `ui.action` 收据检查；游戏不自动把它写入状态或存档。声明不能获取 SDL 事件、
文件路径、窗口、宿主指针或其他包的私有方法。游戏中主体是文字按钮，不解析 HTML/RML。

## 布局与冲突

- 按 800×600 等比居中，文字裁切到按钮范围。最多 16 个面板，每份不超过 64 KiB、
  1–32 个按钮；最小 48×40。右上角 [680,798) × [8,48) 保留给显隐开关。
- `title` 是面板元数据。`modal:true` 消费面板外的指针点击，不是暂停游戏。
  同一包面板 ID 和面板内控件 ID 分别唯一。跨面板重叠、重复快捷键或未发布方法均拒绝；
  修改声明或停用冲突包后再提交。整数参数不接受截断、浮点、布尔值或溢出。
- 可选 `bindings` 目前支持 `key:F6`、`key:F7`、`pad:X`、`pad:Y`。快捷键
  不需要焦点；未绑定的键不被占用。点击右上角或按下手柄左摇杆显隐，Ctrl+U 取得或
  释放键盘焦点，隐藏时可再次打开。点击按钮也取得焦点。上下/Tab/方向键导航，
  回车、空格、手柄 A 确认，Esc/B 隐藏。按下和释放须来自同一输入，失焦、切场景、
  隐藏与控制器断开取消悬挂的动作。
- 只在可控探索场景生效，剧情、转场、战斗等上下文不接管输入。按宿主挂载版本刷新，
  没有逐帧查询 lock 的轮询。面板内容换包遵循章节重开规则；不承诺任意内容热换。

`game/tests/mods/ui_system_tests.cpp` 覆盖解析、重叠、绑定与取消；
`p0_sdl.cpp` 用真实 SDL 事件结构和记录型绘制接口检查 2400×1080 触摸、缩放鼠标、
手柄、键盘、焦点及回调。它不是 GPU 像素验收。复现见 [P0 验收](p0.md)。
