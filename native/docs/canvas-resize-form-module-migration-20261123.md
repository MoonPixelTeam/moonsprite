# 调整画布尺寸完整模块（2026-11-23）

## 真实来源与发现

实际核对CanvasResizeDialog.tsx及测试、NumberInput／FormField、styles.css画布表单分组、zh-CN文案、resizeActiveCanvas／commitCanvasResize、workspace-mutation及已有资源／预览几何测试。现有CanvasResizeDraft的宽高取整、原始比例、九宫格锚点、有符号四边、同步最小值和草稿历史与旧逻辑一致，本轮复用，不另造算法或事务。

发现旧PixelEntry字段缺少完整NumberInput交互，原生表单将锚点独立排在尺寸之后，缺少大小／边界分组、原提示，打开时提前提交浮动粘贴。旧resizeActiveCanvas及commitCanvasResize只调整文档、选区和预览，没有提交独立pendingPaste。

## 整体承接

- 六个字段全部复用ScriptNumberEntry／ScriptNumberLabel，live普通数值、算式草稿、表达式Enter只提交字段、非法恢复、步进、单位和真实标签拖动；焦点／失焦结束原草稿历史组。
- 尺寸与九宫格同组、边界两列两行、裁剪与同步复选框同一选项行；原lock／unlock／九锚点／info／close素材及原提示复用，默认340、最小320逻辑宽，共享正文／标题／页脚间距和高度计算。
- 打开及取消保留浮动粘贴；Document::resizeCanvas只调整原文档，允许独立floating但仍拒绝其它活动编辑；cropCanvasRegion显式保留裁切提交浮动的既有边界。原资源预算、所有者／链接／蒙版／瓦片／背景计划、历史及文件保存不另建实现。
- 原画布预览绘制、外部移动／拉边、Shift轴锁、180ms分组、Escape／失焦／捕获丢失及关闭清除继续复用。本轮未使用选中边框素材，不新增其绘制／命中场景。

## 验收矩阵

| 路径 | 最小相关验证 |
| --- | --- |
| 数值／草稿 | live、表达式Enter、非法恢复、步进、物理像素标签拖动、负边距截断 |
| 设置／本地历史 | 全9锚点、原比例默认、同步四边、裁剪默认、草稿UndoRedo |
| 取消／应用 | 预览不改文档／dirty，应用一次历史，UndoRedo |
| 浮动内容 | 实际表单打开／取消／应用均保持独立浮动，取消浮动不回退画布新尺寸 |
| 大尺寸／失败 | 1025→2049，当前最大边界及越界拒绝，面积预算失败和合法恢复，图像尺寸受影响路径保留 |
| 资源／持久化 | 原canvas-resize、tile-canvas-resize核心事务与实际旧版生成案例，文件重开和资源身份 |

旧版对话框／资源／预览几何7项通过（24.61秒）。唯一正式canvas-resize-form-module-build.log及最终visual-build.log构建成功。完整canvas-resize-check最终1×／2×分别4.47／4.06秒exit0，报告canvas-resize-form-module-final-ui-validation.json；保留原全部草稿、预览、实际取消／应用、网格／自由瓦片、历史、大尺寸及图像尺寸预算失败断言，增加表达式／非法／步进／标签拖动／负边距及浮动内容完整路径。前轮1×／2×4.02／4.34秒和受影响image-resize2×2.73秒均通过。

核心canvas-resize与tile-canvas-resize两个CTest通过，共7.79秒，保留原实际旧版资源案例、普通／特殊／蒙版／链接／文件重开和UndoRedo；增加普通浮动内容隔离，旧核心32769非法边长样本改用当前editableRasterMaxSide+1，与上一模块已修复的GUI边界一致。

自动检查初次通过后，截图发现标签绘制重复加入弹窗原点；已修正为先减物理原点再换算，未将初图计为通过。最终实际2×canvas-resize-smoke.bmp及canvas-resize-large-invalid-smoke.bmp已查看，宽高／四边标签、原锚点图标、两checkbox、完整预算错误与底部按钮均可见；所有最终双倍率检查再次通过。最后仅标签绘制坐标修正，不重复不受影响的核心和旧版测试。

本模块已登记功能路径的迁移及定向验收收口。来源1140文件／快照及diff检查通过，strict继续因整体缺口退出1。

## 保留边界

坐标／64Mi像素及256Mi工作预算保持。所有硬件／极端格式／长期／全软件替换验收继续登记；来源覆盖不代表全部行为等价，allLegacyAligned=false及strict失败保留。无版本发布、分支或用户作品／恢复／录像／会话／缓存清理。


后续2026-11-23实际事务纠正：本记录对浮动“独立源”的概括不能覆盖小块缓存预览；最新32组旧版Store实测及160阶段状态对照见[floating-document-commands-migration-20261123.md](floating-document-commands-migration-20261123.md)。普通替色强制隔离已撤掉，尺寸／替色继续旧cached／deferred两条路径；确认目标选区与操作后历史数组引用按旧版补齐。本文早期相关概括由该记录取代，其余表单与定向验收证据保留。
