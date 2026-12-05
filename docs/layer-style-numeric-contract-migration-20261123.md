# 图层样式主表单数值交互（2026-11-23）

依据 LayerStyleDialog.tsx、OutlineStrokeControls.tsx、NumberInput.tsx、FormField.tsx、RangeField.tsx、useSliderWheel.ts、range-step.ts 和 layer-styles.ts。

阴影X/Y偏移原生旧实现使用 Change + stoi，输入期间提前预览，且无法正确处理表达式。现在复用非live ScriptNumberEntry，保留 -64..64、步长1、px、原 Math.round（含负半数）规则。普通数字和表达式在提交时更新，算式 Enter 只提交值，普通 Enter 应用表单，非法输入恢复已接受值。两个字段标题复用 ScriptNumberLabel，物理位移按uiScale换算，Shift十倍，关闭释放捕获。应用前提交焦点字段，重置同步共享控件已接受基线，避免重置后步进仍使用旧值。

六个 RangeField 保留既有原生滑条及原最小最大值；修复描边/阴影智能深度百分比滑条误用普通数值步长的问题，Shift滚轮/指针/键盘均走已有百分比10%逻辑。其它数值维持普通5步修饰行为。六种效果、颜色/预览、合并历史、取消和渲染算法不变。

## 验证

唯一正式 layer-style-numeric-contract-build 成功。完整 --color-overlay-check 7.9121608秒退出0，新增偏移延后/算式Enter、非法恢复、步进、负半数取整、边界、Shift标签倍率和百分比Shift滚轮检查；保留六页最小尺寸、六种效果、渐变映射取消/提交、样式复制粘贴、拆分、栅格化与Undo验收。最终阴影页实际截图已查看，单位/步进与字段布局完整。

本轮完成主表单数值契约；渐变色标子窗交互和整个窗口多语言仍待独立模块处理，不能把本记录当作整个图层样式或全软件迁移完成。未发布、改版本或清理用户数据。
