# Lua 公开兼容边界台账（2026-11-25）

> 2026-11-26策略已实施：用户委托推荐最优解后，旧占位已改为明确不支持，创建层parent/stackIndex实际接纳保留，上游比较提交固定，能力表/例子和检查见[新模块记录](lua-explicit-subset-migration-20261126.md)。下表“待决定/返回无操作”是旧历史行为，不是当前公开策略；不支持成员没有被算成实现完成。

状态：公开占位策略已按2026-11-26授权落地，当前拒绝/有限支持以新模块记录为准。本页历史边界仍用于溯源；不是完整Aseprite兼容声明。

## 固定的实际旧版基线

当前迁移直接复用 `legacy/src-tauri/src/platform_scripts/lua_api.rs`，SHA256 为 `864fc6e2d3022173fb6a8349a7b0c1c70ade63224e66cd2494a3de793f16c50e`。原生 `src/lua_runtime/build.rs` 仅做已有借用释放、模块路径与示例路径适配，没有实现下表占位。Lua 引擎为 Cargo.toml 固定的 mlua 0.10.5 / Lua 5.4。

此 SHA 固定 MoonSprite 的实际行为基线，不代替 GAP-007 要求的上游 Aseprite 对标版本。使用 Aseprite 控件库也不能证明脚本接口兼容。

## 需要明确公开策略的接口

| 接口与参数 | 当前返回／读写 | 宿主事务、事件与保存 | 错误与限制 |
| --- | --- | --- | --- |
| `app.refresh()`，无参数 | 无返回值 | 不刷新宿主、不派发操作 | 调用不报错不代表有刷新能力 |
| `app.command.Undo()` / `Redo()`，无参数 | 无返回值 | 不撤销／重做，不改变历史 | 与 Runtime 的真实 document.undo/redo 分开 |
| `dlg:newrow()`，无参数 | 公开 Dialog 代理返回自身 | 不添加布局行，无宿主操作 | 仅保持旧链式调用 |
| `dlg:repaint()`，无参数 | 公开代理返回自身；底层 userdata 无返回值 | 不要求宿主重绘 | 不证明自定义绘制能力 |
| `dlg.bounds`，只读 | Rectangle(0,0,0,0) | 不查询真实窗口几何 | 不能用于定位／命中 |
| `layer.isContinuous = bool` | 本地 setter；getter 可读回 | 不提交属性、不进入文档历史 | 不等于宿主自动链接设置 |
| `layer.stackIndex = integer` | 本地 setter，下限 1 | 不移动宿主图层 | 本地读回不证明排序成功 |
| `layer.parent = string/nil` | 本地组 ID；getter 返回 string/nil | 不改变宿主组归属 | 其它类型报错，不接收 Layer 对象 |

来源：旧 lua_api.rs 的 ScriptDialog::add_fields/add_methods、ScriptLayer::add_fields、app 注册；旧 `docs/scripting/compatibility-api.md` 明确登记相同限制。

不能静默将上述接口改为真实宿主操作或异常：两者都会改变已有脚本行为。待决定的完整策略是：实现这些宿主功能并补事务／布局协议，或明确拒绝未实现能力并迁移随附脚本。当前保留旧执行行为，但不列入已支持功能。

## 已有实际能力与拒绝边界

- `app.transaction([label,] fn)` 和 `Image:drawPixel` 有真实像素批次；已有 worker 用例核对批次。事务及宿主 Undo 的完整证明另见 Lua/MSE 专项文档，不由本页扩大范围。
- `app.useTool` 仅接受旧实现的 line/eraser；其它工具报错。未知 app.command 方法不存在，调用失败。
- `mse.capabilities` / `mse.isSupported` 只描述 MSE 注册方法。其全部 implemented=true 不能推出 app、Dialog 或 Layer 的全部成员有宿主能力。
- `app.fgColor/bgColor/params` 为普通表中的快照；赋值不自动提交。`app.alert` 追加结果文字并返回 1，不是阻塞选项弹窗。
- Image 局部坐标、同模式 drawImage、Palette 条目 ID 优先、Frame 秒转毫秒、Tag 方向限制、新 Cel 仅脚本新图层等继续按旧兼容文档执行；尚未逐方法完成原生／上游对照，不能标全面兼容。

## 定向验收范围

`tests/lua_script_runtime_test.cpp` 新增真实 worker 脚本 `compatibility-boundaries.lua`：核对三项 app 占位、Dialog 链式返回／零 bounds、三个局部 setter 读回、非法 parent／工具／未知命令拒绝，以及最终没有文档批次。此用例用于暴露继承限制，不作为这些能力迁移完成的证据。既有同一测试仍执行像素事务、持久回调、预算和关闭流程。

定向目标构建成功，完整 lua-script-runtime 用例通过（0.23 秒，CTest 总计 0.30 秒）。本轮没有改变正式程序行为，也没有操作用户正在使用的桌面窗口。运行结果见 `build/lua-compatibility-boundaries-build.log` 与 `build/lua-compatibility-boundaries-ctest.log`。这只证明当前 worker 边界，不证明真实窗口布局、重绘或完整 Lua 兼容。

## 2026-11-26 已支持Image/Cel链路补充

[Image/Cel原生接纳](lua-image-cel-compatibility-20261126.md)已用实际worker验证RGB Image局部/clone/裁切/颜色模式拒绝及newCel参数、原生透明RGB/偏移/UndoRedo/归档重开。完整lua-script-invocation通过10.29秒；不改变或关闭上述占位策略，也不扩称全部对象成员或上游兼容。

## 2026-11-26 调色板/帧/标签接纳及快照限制

[支持对象元数据链](lua-supported-metadata-compatibility-20261126.md)已由真实worker核对Palette ID优先/数组回退、Frame秒→1–60000ms、Tag反向/无限重复/创建删除，以及一次宿主事务UndoRedo/归档重开。完整定向9.46秒通过。另确认再次查询sprite.frames重建代理时仍基于调用快照，不反映刚排队的时长；同一代理可读回新值。这条继承限制已显式断言，不擅自改成实时宿主查询。

## 2026-11-26 Range/Cel活动图层边界

[真实选区与范围查询](lua-range-selection-compatibility-20261126.md)核对原生稀疏像素选区世界坐标/非零mask、RangeType优先、Cel位置/局部像素及查询无写入。另确认`app.range.cels`仅返回活动图层已知Cel，跨图层选择中的其它Cel不会枚举；非活动宿主图层`layer:cel()`返回nil。这是现有旧版继承限制，不能把Range.layers元数据存在当作所有图层Cel可访问。完整定向11.20秒通过，未扩展接口行为。
