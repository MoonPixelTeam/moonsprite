# Lua调色板/帧/标签原生接纳

依据实际旧 `lua_api.rs` 的 ScriptPalette getColor/getColorIndex/setColor、ScriptFrame.duration、ScriptTag setters及Sprite.newTag/deleteTag。该源码由原生worker复用；本轮以真实worker→applyWorkspaceResult验证宿主结果，不把有setter误算为宿主已支持。

脚本使用带稳定ID 0/7/9的调色板，核对ID优先、数组下标1回退到ID7、getColorIndex返回ID9、缺失读取nil及无效setColor拒绝。RGB metadata更新alpha53/r13/g27/b41通过宿主稳定ID更新，关闭颜色同步后像素不变。

同一app.transaction将三帧时长分别设为0.0001/60.001/0.1235秒，宿主得到1/60000/124毫秒；0、负值、无穷拒绝。创建并修改标签名称/首尾帧，repeats3再0、PING_PONG读回forward（旧版仅1为reverse）再设reverse；创建另一个标签后删除。原生保留一个标签、首尾稳定帧ID、reverse和无限重复，只有一次历史事务；Undo恢复原调色板/全部时长/无标签，Redo再应用，实际工程编码/重开后字段保持。

## 新确认的旧接口边界

首次脚本期望每次sprite.frames查询都反映刚排队的赋值，真实worker断言失败。源码确认script_frames从调用快照生成新的ScriptFrame，setter只更新当前代理并排队宿主操作，不更新调用快照。修正检查为持有f1/f2/f3代理后读回新值，同时明确断言再次获取sprite.frames[1]仍为原0.1秒。该限制属于继承的实际旧行为，未修改生产代码；不能将此写成跨次查询实时反映宿主状态或完整上游兼容。

最终完整lua-script-invocation通过9.46秒（总9.53秒），Release测试目标构建通过。日志 `native/build/lua-supported-metadata-final-ctest.log`、`lua-supported-metadata-build.log`；首次失败 `lua-supported-metadata-ctest.log`保留。来源登记1233文件及实际快照通过。本轮仅测试/证据改动，无需重编主程序。

范围为明确已支持的RGB调色板代理与三帧/标签事务及内存工程归档重开，不代替磁盘保存、全部颜色模式/所有取值、持久Dialog、多会话物理操作或上游版本验收。app/Dialog/Layer占位策略仍待答，整体Lua子集和软件迁移未完成。没有启动桌面或读取用户工程/脚本。
