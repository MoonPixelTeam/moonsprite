# 文字图层像素剪贴板准入（2026-11-23）

来源：旧 `workspace-commands-clipboard.ts::pasteSelection` 先提交 pending，再读取剪贴板，检查活动paint目标；文字图层拒绝像素粘贴，文字附加蒙版走独立mask目标允许粘贴。复用现有clipboardService执行四种组合，实际结果保存在 `native/build/text-clipboard-admission-owned/clipboard-admission.json`：普通／普通蒙版／文字蒙版允许，文字本身拒绝，全部维持无新历史。

原生之前孤立文字文档可调用beginFloatingPaste，把任意剪贴板预览交给文字变换确认，既不等于旧版拒绝，也可能丢失粘贴像素。现只在文字目标加入拒绝，位置在既有pending提交之后、mask分派之后；其它目标保持原路由。

新增核心检查覆盖直接／链接Cel、无选区／有选区，拒绝时保留像素、选区、历史、源ID及文字元数据；随后同一文字的附加蒙版仍允许粘贴与取消。已有文字draft/history/move/roundtrip测试通过；128组文字浮动与48组蒙版事务回归正在检查，唯一正式程序增量构建中。无界面／素材／版本或发布改动，不删除用户数据。整体迁移仍INCOMPLETE。


最终：`text-clipboard-admission-formal-build.log` 唯一正式Release构建成功；text-document完整核心检查、实际legacy四组合以及128文字／48蒙版回归全部通过。此次仅补齐像素粘贴准入，未修改UI，不重复上一模块已完成的173秒完整文字窗口回归。源码／来源核对与运行检查分开报告；本轮没有新增窗口人工验收。已登记准入缺口关闭，整体仍INCOMPLETE。
