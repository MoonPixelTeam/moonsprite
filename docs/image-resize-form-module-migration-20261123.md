# 调整图像尺寸完整对话框（2026-11-23）

## 实际来源与范围

对照legacy/components/ImageResizeDialog.tsx、NumberInput.tsx、app/useAppDocumentDialogs.tsx、store/workspace-commands-document-io.ts::resizeActiveImage、workspace-mutation.ts、locales/zh-CN.ts及实际resize history测试。范围为完整图像尺寸对话框的数值／比率／插值／像素倍率识别、取消／应用、异步失败及资源／选区／浮动内容边界。旧版当前图像尺寸、像素尺寸与比例两分组、识别状态、插值下拉及完成／取消承接；不重造已有缩放算法或异步架构。

## 发现与复用

原生原倍率识别已正确只填草稿（quickResize分支才立即执行），本轮保留，不误改。原字段PixelEntry的Change会立即stod并更新尺寸，缺少旧NumberInput默认nonlive草稿和完整数值交互；现直接复用ScriptNumberEntry／ScriptNumberLabel，维持1..16384px和1..6400%、四舍五入／锁定比例／派生百分比最小1。表达式Enter只提交字段，普通Enter沿原Apply命令。

旧版widthPercent／heightPercent为独立React状态：普通尺寸更新后round(size/original*100)，识别后则round(100/scale)，不能从取整后尺寸反算替代。原生Editor既有WidgetProperty扩展只保存这两个已接受字段及标签指针，保留原resizeWidth／Height所有者与唯一ImageResizeTask。布局按当前尺寸／像素尺寸／缩放比例／识别／插值分组，复用原生Modal背景与标题、原lock/unlock/extractColors素材，插值使用既有Dropdown，默认按旧版右侧落位与共享工作区约束。

旧resizeActiveImage在mutateActive中调整document／selection，没有额外commitFloatingPaste；独立pendingPaste仍由自己的命令控制。原生旧openImageResize拒绝active，虽写commitFloatingPaste也不能接入浮动；现打开和取消保留独立浮动内容。原task仅对floating放开active准入，仍保留identity／revision／content／颜色模式／色板／尺寸／图层帧／选区所有权检查；快照只调整document像素，live浮动内容不被写入worker，Apply后仍独立。其它活动笔画／预览仍按原task边界拒绝，不借迁移重写历史或捕获算法。

识别及实际缩放继续复用原RasterSnapshot／executor／cancel／256Mi工作预算／现有pixel与资源缩放、单次历史／UndoRedo方案。原生异步busy控件禁用／取消边界保留；没有新增编码器、线程池、另一套算法或性能方案。

## 功能与证据矩阵

| 路径 | 承接与证据 |
| --- | --- |
| 实际菜单、当前图像、打开取消 | 原生菜单进入同一对话框，打开／取消不提交浮动粘贴，源像素和历史不变 |
| 像素／百分比四字段 | 共享非live草稿、算式Enter、非法恢复、步进、单位、旧版限值；3×2源50%得到2×1并显示67%／50% |
| 长宽比、插值 | 原始尺寸比率推导，原lock／unlock素材与动态提示；真实最近邻／双线性下拉，默认最近邻 |
| 标签、取消、忙碌 | 真实标签模态归属和鼠标捕获，关闭及禁用释放捕获；完成右、取消左并靠右排列 |
| 识别倍率 | 原任务只填草稿，4倍识别显示25%，选择最近邻；未发现与失败提示复用旧文案；quickResize独立直接应用路径不变 |
| 应用／撤销、浮动内容 | 原任务调整文档一次历史，独立浮动内容保持，取消浮动不回退已调整尺寸，文档Undo恢复原尺寸 |
| 异步及资源 | 原捕获／后台工作／取消／stale所有权，网格及自由瓦片、链接、蒙版、选区和色板失效检查继续复用 |
| 大尺寸与失败 | 既有1025→2049、8192²预算失败保持可编辑窗口与文档的断言保留，最终2×canvas-resize-check通过，4.31秒 |

## 验收状态

首轮正式image-resize-form-module-build.log成功，旧版workspace resize history实际5项通过（92项未选）。最终image-resize-form-module-final-build.log成功，image-resize-task定向CTest通过（0.09秒）；完整图像尺寸窗口1×／2×首轮2.61／2.62秒、捕获夹具修正后的正式程序3.08／2.72秒均exit0，分别见image-resize-form-module-final-ui-validation.json及image-resize-form-module-fixture-ui-validation.json。最后仅画布边界样本修正，运行受影响完整canvas-resize检查，不重复无关流程。已查看实际2×image-scale-found.bmp及image-resize-busy.bmp，分组、状态、原图标、插值下拉、底部按钮完整可见。

旧数值夹具直接Change即断言，与旧NumberInput非live语义冲突，现显式失焦且原预期保留。附加canvas-resize-check在前置临时画笔捕获失败，尚未进入尺寸路径，原错误日志保留。测试现记录初始点归属，并仅在被遮挡时临时关闭悬浮预览、结束恢复；捕获及历史断言保留。记录temporary-brush-capture-ownership.txt实测owned=0／preview=1／previewContains=1，关闭遮挡后原捕获断言通过。随后旧画布夹具将32769视为非法边长而失败：其上限已被既有editableRasterMaxSide像素预算准入取代，现边界样本取当前maxSide及maxSide+1，保留面积超限、合法恢复及所有原断言，没有改变生产准入。两个过程失败报告保留，不将其计作通过。最终image-resize-form-module-boundary-build.log成功，完整canvas-resize-check 2× exit0（4.31秒），large-resize-ui-result.txt确认全部大尺寸／预算失败路径；最终大尺寸实际Display图已查看。

本模块已登记功能路径的迁移与定向验收收口。来源覆盖与快照检查通过（1140文件），diff检查通过；strict仍因整体迁移缺口退出1。

## 保留边界

保留既有原生像素／工作内存与格式资源预算、活动笔画／其它预览拒绝边界、所有硬件／极端格式／长时使用及整体替换验收。源码覆盖不等于全部行为等价；allLegacyAligned=false／strict失败继续保留。没有版本／发布／分支或用户数据／恢复／录像／会话／缓存清理。


后续2026-11-23实际事务纠正：本记录对浮动“独立源”的概括不能覆盖小块缓存预览；最新32组旧版Store实测及160阶段状态对照见[floating-document-commands-migration-20261123.md](floating-document-commands-migration-20261123.md)。普通替色强制隔离已撤掉，尺寸／替色继续旧cached／deferred两条路径；确认目标选区与操作后历史数组引用按旧版补齐。本文早期相关概括由该记录取代，其余表单与定向验收证据保留。
