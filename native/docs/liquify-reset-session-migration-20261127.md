# 液化重置会话归属迁移（2026-11-27）

旧版 `workspace-types.ts` 的 DocumentSession 持有 liquifyResetHistoryPosition/Revision，`workspace-session.ts` 初始为null；`workspace-commands-history.ts::beginLiquifyStroke` 仅在无基线或历史修订失效时记录起点，提交后更新对应会话修订。`workspace-commands-tool.ts::setTool` 在重复选择同工具时直接返回，仅离开液化时清空基线；`resetLiquify` 通过共用历史导航回到起点。

原生此前将重置位置/修订/文档身份作为Editor单份字段，A液化后到B液化会覆盖A起点；回到A后无法继续重置整段A液化。此外runToolCommand的通用工具清理和液化分支会在重复选择液化时清空/重设基线。两处均不符合实际旧版。

本轮迁移至直接ToolSessionState的liquifyReset，所有控制、工具退出、液化提交/重置和诊断统一取当前会话所有者，不新增按标签搬运列表或持久化字段。原生保留额外Document identity，防止同会话替换文档后沿用旧位置。共享ResetState只处理缺失/过时起点和历史观察；现有撤销导航仍按原流程运行，并在成功后恢复基线。重复选择已激活液化提前返回；首次进入保持空起点，到实际手势开始才记录，与旧版一致。

算法、五模式、Shift逆向、50ms固定步长/最多4步补偿、选区/蒙版、RGBA/索引模式像素及偏好格式不改。既有其它工具入口的清理仅作用于其所属会话。

现有liquify无窗口测试新增真实Document和实际ToolSessionState的两文档多次液化、B操作后A仍回最初起点、B像素/历史保持、Redo后失效、下一笔重建、取消和替换文档；编辑器边界34项正反夹具通过并拒绝三个旧Editor字段，752源码依赖检查通过。实际Editor同工具重复选择诊断新增断言，只编译，不启动桌面。本轮不宣称实际跨标签点击/快捷键/捕获完整验收通过，整体迁移未完成。


后台结果：完整liquify CTest通过0.10秒（完整CTest0.18秒），日志 `build/liquify-reset-session-ctest.log`；包括原五模式/像素/链接/选区/蒙版和新增真实双文档历史测试。来源1270文件、编辑器752源码及架构752源码/309目标、差异检查通过。首次编译失败是新增夹具把Document::redo()的void返回值用于&&表达式，已改为调用后核对历史位置/像素，没有为通过测试改变生产语义；失败日志保留为 `build/liquify-reset-session-build.log`。正式Release构建退出0，日志 `build/liquify-reset-session-accepted-build.log`；唯一正式exe `build/Release/moonsprite-native.exe` SHA256为 `69723DE70B3C3D082BD0BCC569360FDD75B6B41DB30F6F5F6FD236EC7EE9F8E4`。未执行GUI诊断，未重跑无关测试，全部功能迁移继续保持INCOMPLETE。
