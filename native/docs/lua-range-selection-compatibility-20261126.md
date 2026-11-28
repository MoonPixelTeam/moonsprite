# Lua选区/范围上下文兼容

实际来源：`legacy/src-tauri/src/platform_scripts/lua_api.rs` 的ScriptSelection.is_empty/contains/bounds、ScriptRange字段、script_layers/known_cels_from_context及Layer.cel。原生调用快照由lua_script_invocation.cpp和lua_mse_snapshot.cpp生成。

本轮实际worker使用三帧活动图层，以及另一个原生图层；原生时间轴明确选择活动Cel、活动图层第三帧Cel及另一个图层Cel。像素选区为(-1,2)处2×2稀疏mask[1,0,0,255]。脚本验证Selection边界为世界坐标、mask非零视为选中、洞/边界外不命中；RangeType.CELS优先，返回活动帧再其它已知帧，Cel的局部像素、位置/边界和图层身份正确；活动图层可查询其它帧。

## 明确的继承限制

ScriptRange.cels只遍历活动图层和known_cels；known_cels来自active_layer_cels并排除活动帧，不能枚举其它宿主图层的像素Cel。Layer.cel对非活动宿主图层且没有known对象时返回nil。原生确实选中了另一个图层Cel，但Lua只得到活动图层的两项。这是直接复用旧版源码的已有行为，本轮新增真实脚本断言暴露边界，没有更改为全多图层访问或隐瞒缺失。

## 结果

真实worker零batches，原生applyWorkspaceResult零事务；查询前后像素、revision/contentRevision、历史位置、时间轴选择和活动图层保持。当前Release测试目标构建通过，完整lua-script-invocation通过11.20秒（总11.28），日志 `native/build/lua-range-selection-build.log`、`lua-range-selection-ctest.log`。

本轮只新增后台上下文/查询边界证据，不改主程序、不重编正式程序、不运行窗口或用户脚本。没有穷尽Range所有帧/层类型、选区变更回调、全部Layer属性或上游版本。Lua公开能力应明确这条活动图层限制；是否扩大能力仍须随兼容子集策略决定，不能据此声称整个EX-005完成。整体迁移INCOMPLETE。


## 公开查询边界补充（2026-11-27）

app.getCompatibility().api新增Range.cels=active-layer-known-cels-only、Layer.cels/Layer.cel=invocation-known-cels-only，明确以上继承限制。只补充能力描述，不改变实际Cel枚举或扩大兼容范围。实际worker兼容测试验证三项描述及返回表修改不影响下一次查询。

lua-script-runtime-tests和唯一正式Release构建退出0，build/lua-cel-query-limits-build.log；lua-script-runtime1/1通过0.41秒（测试体0.33秒）。来源1277、构建编辑器边界及定向diff通过。正式exe SHA256：E04E9B251D98A02CB258C50EB6A7F8CB5F85587FF31EB79A63D5947563B33502。未运行桌面或用户脚本，不把边界描述补充当作多图层Cel能力已实现；整体迁移仍未完成。
