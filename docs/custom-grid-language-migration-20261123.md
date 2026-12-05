# 自定义网格窗口迁移收拢（2026-11-23）

按实际 `legacy/src/renderer/src/components/GridSettingsDialog.tsx`、`NumberInput.tsx`、`FormField.tsx` 和 `core/grid.ts` 迁移窗口剩余交互与九语言。旧窗口仅有X/Y起点、网格宽高；网格颜色仍由首选项管理，本轮不新增颜色入口。

## 实现与语义

四个数字框改为复用现有ScriptNumberEntry，live=true，位置允许有限负数，宽高最小1；沿用原normalizeGridSettings的截断语义。普通数值修改即时更新窗口草稿，输入算式期间保持原值，Enter只提交算式而不关闭，非法式恢复已接受值。步进／滚轮和FormField对应的标签拖动复用原生共享组件。标签关闭／销毁释放捕获。

旧原生实现只在失焦／完成时更新草稿，且缺少步进／标签拖动，本轮补齐这些已登记旧版能力。草稿从不直接修改工程；取消保持文档，完成才调用原apply。文档网格参数、显隐、dirty／revision和历史规则不变。

标题、字段、完成／取消直接读取旧版九语言键，按标签、数值控件和按钮测量最小宽度；当前像素字体和图标沿用。没有新增算法或控件框架。

## 验证

唯一正式构建 `custom-grid-language-build.log` 成功，完整 `--custom-grid-check` 退出0，3.527秒（`custom-grid-language-ui.json`）。九语言逐一走真实窗口取消与应用：检查普通输入截断、步进、算式延后／Enter、非法恢复、标签物理位移和捕获释放、字段不重叠、草稿标准化、取消无revision／dirty变化、应用不增加历史。原有网格绘制开关、快捷键与dirty检查保留。

实际法文窗口已查看，长标签、数值步进器及底部按钮完整可见。俄文字形、其它窗口、全工具组合和全软件替换验收仍保留缺口；整体INCOMPLETE。未发布、改版号、创建外部工程或清理用户数据。
