# 填充图案参数与预设表单（2026-11-24）

## 依据

实际来源：`legacy/src/renderer/src/components/app/FillPatternControl.tsx`、`FillPatternNumberField.tsx`、`FillPatternPresets.tsx`，及共享 `NumberInput.tsx` / `FormField.tsx`。保留随机/规则模式隔离、数量替代密度、间距/重叠约束、父窗口草稿、应用/取消/重置和预设即时持久化语义。

## 迁移

表单、预设分组/内置名称/修改标记、操作、提示、存储错误接通旧版九语言；自定义预设名保持原样。按译文测量标签、字段、预设名称行、删除确认和页脚，保留既有布局及原生组件。

数字字段复用非live ScriptNumberEntry：键入不提前发布草稿；表达式Enter只提交字段，普通Enter应用表单，非法输入恢复；步进和标签拖动复用共享实现。继续使用原有整数归一化。复用ScriptNumberLabel补齐旧FormField拖动；原共享范围滑条通过本窗口回调即时更新字段和草稿，关闭/焦点/Escape顺序保持。

预设仍通过现有Store保存，父窗口取消不撤销独立的预设保存/更新/删除；名称80 UTF16单位、trim、重名和损坏文件保护不改。

## 验证状态

已添加九语言×随机/规则窗口无修改取消检查，以及非live草稿、表达式Enter、非法恢复和步进检查；原有完整参数、滑条焦点/Escape、取消/应用/重置、预设保存/更新/删除和失败文件保护检查保留。最终正式Release构建成功。完整现有图案设置模块通过：`--workspace-check --named-workspace-only` 配合 `MOONSPRITE_FILL_PATTERN_ONLY=1`，耗时3.314秒。检查还确认像素/历史/dirty不变、活动模式保存及非活动值保留、损坏预设不可覆盖。来源1161文件及快照、diff检查通过，strict仍因整体迁移缺口退出1。

没有新增人工截图验收；本模块所列流程完成本轮迁移，全部语言字形、任意输入组合和全软件替换验收仍保留。
