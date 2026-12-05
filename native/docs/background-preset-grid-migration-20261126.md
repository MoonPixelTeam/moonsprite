# 背景预设网格迁移，2026-11-26

旧版依据为 `components/BackgroundLayerDialog.tsx`、`components/BackgroundPatternPreview.tsx`、`core/background-patterns.ts` 和 `styles.css` 中 background-layer 样式。此前原生下拉框和单张放大预览只能选择预设，未承接旧版的多张预设网格。

当前改用可滚动原生卡片网格：纯色始终首项，目录顺序及现有已解码瓦片沿用上一阶段；82逻辑像素最小卡宽、方形预览、自动列数、单项选择、完整名称提示。预览在100%按瓦片像素重复，卡片变大仅显示更多重复，不缩放原图；每张卡片按预览尺寸缓存图像，重绘不重复生成CPU像素。采用已有 PixelButton、PixelScrollBar、原皮肤 button/selection 素材、Fusion10px及2×界面缩放。间距与原生弹窗共用规范保持一致，未引入HTML兼容层。

目录路径单独显示，超长时省略并保留完整提示；打开目录、刷新、取消、创建及关闭继续使用原入口和图标。加载和空目录状态位于网格内，逐项损坏或目录读取错误位于底部独立状态区域，避免之前只显示其中一项。刷新仍为后台批次，保留当前选择ID、网格滚动及仍存在的焦点ID；按住卡片时暂缓替换，避免销毁正在处理点击的控件。各卡片使用原生按钮的键盘焦点和点击机制，焦点进入屏幕外卡片时滚动显示。

选择边框使用 Skin::selectionMaterialBounds、drawSelectionBorder、selectionContains。卡片内容点击与边框命中分开，边框透明中心不命中，外扩可见像素可以命中；坐标为显示器相对物理像素，绘制适配包含窗口原点的缩放余数。

提供正式程序的 `--background-grid-check ASSETS OUTPUT` 离屏检查入口，在会话和用户AppData初始化之前进入。使用 UI Manager(nullptr) 和离屏Surface，不创建 os::Window；错误只写stderr，不弹错误窗口。该入口验证预览重复像素、实际卡片选择回调、滚动和焦点显示，以及1×/2×、正常/悬停和奇数/负原点的逐像素边框渲染alpha与命中一致性，并输出离屏图。它不替代实际桌面交互验收。


实际结果：正式 Release 构建 `background-preset-grid-finished-build.log` 成功；最终离屏检查退出0，1×/2×、正常/悬停、奇数/负原点共261504个选中素材像素的alpha与命中逐一一致，实际卡片选择、滚轮滚动、聚焦显示及视口外禁止激活检查通过。已查看最终2×离屏网格图，纯色、方形图案、名称省略、白色选中轮廓和原生滚动条可见。输出在 `native/build/background-grid-final-owned/`。来源覆盖1244文件、架构733源码/305目标和差异空白检查通过。未打开任何桌面窗口，未运行实际桌面交互验收。
