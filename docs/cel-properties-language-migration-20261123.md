# 单元格属性窗口九语言迁移（2026-11-23）

依据 `legacy/src/renderer/src/components/panels/useTimelineContextActions.tsx` 的单元格属性表单，以及九份locale，接通不透明度、Z坐标、关闭按钮和标题。旧表单按冻结目标数量显示“多个单元格属性”，单目标显示实际帧编号；原生此前始终使用通用标题，本轮补齐相同语义。

## 范围

Editor从实际目标Cel取得帧编号，将冻结目标数量与已确认语言目录传入原有CelPropertiesDialog。窗口按标题、字段及按钮测量最小宽度并居中，继续复用同一PixelDialog、滑块、非live数值框和标签拖动控件。没有更换图标、字体、事务或持久化模型。

保留原来关闭即提交已生效属性的行为，包含Escape／Enter。不是新增“取消即回滚”按钮。Z值-999..999、算式Enter只提交表达式、非法值恢复、步进、关联源同步和单次历史仍走原逻辑。测试确认属性修改不改写原始像素数组。

## 验证

暂停前构建停在链接阶段，恢复后重新完成唯一正式构建 `cel-properties-language-resumed-build.log`。首轮新增夹具误期望不透明度修改原始canvasPixels数组而失败，改为验证原数组保持；属性、历史、关联目标和Undo断言保留，生产逻辑未因此修改。

最终唯一正式构建 `cel-properties-language-fixture-build.log` 成功；完整 `--cel-picker-check` 退出0，5.684秒，见 `cel-properties-language-final-ui.json`。九语言逐一运行单目标和两个关联目标的真实窗口，检查属性提交、原像素保持、Undo／Redo；原有数值表达式、非法恢复、关联Cel以及颜色选择器回归保留。已查看最终法文单选／多选窗口，帧编号／多选标题、字段和关闭按钮完整可见。

本轮没有完成全部单元格复杂拓扑、全部窗口语言和全软件替换验收；俄文字形仍保留已知缺口。整体INCOMPLETE，严格来源检查应继续失败。没有版本、发布、外部工程或用户数据清理。
