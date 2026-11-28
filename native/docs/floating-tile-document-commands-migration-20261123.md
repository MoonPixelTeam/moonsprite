# 瓦片浮动与文档命令事务（2026-11-23）

前阶段状态：本模块当时未收口，以下保留调查和失败记录；本轮最终结论见文末。已取得真实旧版Create／Hybrid／Paint／Edit × 复制／移动 × 画布尺寸／图像尺寸／文档替色／颜色板替色 × 取消／确认，共64组、320状态。生成器与配置只写native/build。记录尺寸、选区、历史、pending、画布像素，以及网格尺寸／单元格资源引用序号、各瓦片像素。此处使用实际核心捕获／变换和Store浮动入口；不是完整鼠标事件验收。

## 已确认的差异边界

来源登记已有三项用户批准的新行为，不能把旧版原始输出直接作为这些字段的原生预期：

1. 2026-11-08批准网格／瓦片来源同步图像缩放。旧版只缩放缓存表面，网格尺寸未同步，activeTilemapCelTarget会因几何不一致返回null。实际观察必须从当前时间轴直接读取，不能把null当作生成器停止条件。来源：document_background.cpp的tileImageResize20261108及共享资源缩放记录。
2. 2026-11-09批准Paint浮动按Create资源转换事务落地，替代旧版只保留缓存的确认。来源：document_tilemap.cpp的既有Paint浮动修复记录。
3. 2026-11-17批准特殊图层替色修改实际资源和全部共享引用，替代旧版派生缓存写入。来源：document.cpp的resourceReplacement20261117。

原始64组旧版输出保持不变（floating-tile-document-owned/oracle.json）。前两次生成器因旧图像缩放后的活动目标为null而失败，已改为直接读取实际帧／Cel，不修补旧版数据。最终旧版生成通过（floating-tile-document-oracle.log，9.22秒）。

原生初始完整像素比较记录在floating-tile-document-initial-validation.log。Create的部分尺寸／替色字段受到批准差异影响；Hybrid／Edit的原生权威缓存和隔离预览也是不同观察对象，不能把canvasPixels直接当作旧版已物化浮动预览，也不能仅比较资源合成预览就宣布命令语义已一致。后续需要按批准差异分别建立像素／资源期望并验证显示与保存结果。

## 已修复的生命周期失败

原生64组生命周期比较找到两项实际异常：Edit移动／复制浮动后调整画布，再确认时抛出“Tilemap floating target changed”。画布调整在冻结的锚点索引处建立了空格；原检查要求当前锚点仍有瓦片，过早拒绝了原事务。

linkedEditFloatingSupported继续要求同一模式、图层、帧、单一规范所有者、有效资源引用所有者及有效锚点索引。仅取消对“已捕获锚点当前仍有瓦片”的重复要求；初次捕获仍必须从占用格开始，静态Edit入口不变。确认因此能进入原commitTilemapPixelCanvas转换／无改动和选区历史路径，不新增转换算法或修改历史框架。

修复后64组尺寸／选区／颜色板／pending／history及取消确认UndoRedo检查通过（floating-tile-document-anchor-validation.log）。该诊断明确跳过瓦片像素／资源等价，并输出尚未验证的说明；未注册成声称完整等价的CTest。普通32组160状态、蒙版48组240状态和多Cel16组80状态仍逐像素完整比较且全部通过。

首次唯一正式Release构建通过，实际混合工程grid-transform-entry-only入口2×通过2.03秒；完整free-tile-project回归随后在“Free nudge cancel restores source selection”失败。该失败定位到上一轮普通多Cel取消修改误用了自由瓦片同名beforeCelTimeline字段。已为f.freeTile恢复此前整份资源／实例／选择快照回退，仅普通Cel选区粘贴走逐像素恢复＋追加帧移除；不是为瓦片重新设计取消语义。修复后正式构建与完整资源回归结果完成后补记。整体迁移继续INCOMPLETE；本模块后续工作仍是批准差异对应的像素、资源、显示与保存结果核对，不把64组生命周期通过扩展为模块完成。

完整资源回归继续发现selectedCelCopySparseBounds旧断言在追加帧Redo后要求恢复越界点。实际旧版含负原点、两个不同稀疏表面和选择孔的两组夹具，使用moveActiveSelectionWithSelectionHistory继续pending事务，确认初次确认保留像素、Redo新1×1表面裁掉x=4点（floating-tile-sparse-redo-legacy-final-validation.log，11.39秒）。初次误调用moveActiveSelection直接移动当前层的诊断失败也保留；未用该失败作为修改预期的证据。只更正该追加帧Redo预期，初次确认／重开、第一帧像素、选区孔、结构和只读复制断言保留；增加cel-sparse-selection定向入口以缩短复核。

同一完整回归还发现selectedCelPasteAppendedBlankSlots把“追加帧继承图层不透明度”和“Redo恢复越界点”合并在一个旧断言中。保留0／0.35不透明度、普通／文字未粘贴层、同／跨工程、原有内容、独立1×1空槽等全部检查，只把Redo后目标(2,1)像素按已经确认的旧1×1裁切规则设为0。与稀疏场景共用cel-sparse-selection定向阶段，避免逐项重跑整套。

完整回归的linkedCelSelectionPaste还要求取消和Undo把稀疏根表面缩回原2×1。实际旧版根／别名两组确认：预览将offset(-1,0)的2×1扩张为5×2，取消及Undo保持5×2，只恢复像素（floating-tile-linked-geometry-legacy-validation.log，9.31秒）。原测试改为逐世界坐标比较原像素和透明补边，并精确检查保留的5×2／普通4×2几何；链接链、规范所有者、不透明度、zIndex、预览顺序、重开、历史断言不变。该八组纳入cel-sparse-selection，与前述12组一并定向复核。

最后一项完整回归失败“Free source move retains mask and instance session”定位为普通浮动确认前的通用floatingSelectionMask重建也处理了f.freeTile；该字段同时含beforeCelTimeline，使通用重建将已计算的位图选区矩形化。旧workspace-commands-selection-floating.ts先进入pending.freeTile独立分支，保留其pending.target。原生通用重建跳过f.freeTile，继续由transformFreeTileSelectionMove／commitFreeTileSelectionMove保留已算好的位图和画布裁切；普通／蒙版／多Cel目标恢复不变。新增free-source-selection测试阶段复用pendingFreeNudge和32旋转／镜像／复制移动组合，原像素／实例／mask／history检查不削减。

## 本轮最终验证

唯一正式floating-tile-free-selection-final-build成功。free-source-selection四组pending nudge加32旋转／镜像／复制移动位图组合通过；cel-sparse-selection20组通过；完整free-tile-project CTest最终通过51.99秒（CTest总52.06秒），见floating-tile-resource-final-confirmation.log。全部中间失败及实际旧版诊断保留。实际正式程序混合工程grid-transform-entry-only入口2×最终exit0，1.97秒，见floating-tile-free-selection-final-ui-validation.json。最终普通32／160、蒙版48／240和多Cel16／80完整对照回归通过，瓦片64组仅生命周期／选择／颜色板／尺寸／历史通过；输出明确像素／资源未验证。

来源1142文件和证据快照、diff检查通过；strict保持1。无布局／素材修改，不新增图像验收结论；无发布、版本变化、外部工程或用户数据清理，所有程序／构建均结束。本模块和整体迁移均继续INCOMPLETE，下一工作仍是按三项批准差异完成瓦片像素／资源／显示／保存核对。

## 资源、显示、保存与重放契约补齐

本轮增加实际工程编码／原生重新导入和合成画面比较，测试链接现有moon-project-reader，不另写编码器。命令后逐项检查来源ID、来源瓦片尺寸与明确像素、网格覆盖、每格引用序号及变换；图像缩放按批准的2×来源尺寸／最近邻像素，替色按批准的源蓝色→绿色，Paint确认沿批准的Create资源路径。取消后来源与网格仍等于命令完成后的状态；Create／Paint确认保护原来源不被改写。

所有已结束事务、Undo、Redo均比较派生缓存与现有tiles::render来源合成结果，实际encodeEditableProject→readProjectManifest→prepareEditableImport→createEditableDocument，并核对资源ID／布局／像素、网格引用、表面位置和合成画面不变。Undo资源应分别回到命令前（取消分支）或命令后（确认分支）；Redo逐项等于先前已结束的资源、Cel元数据／几何／像素和网格完整快照，而不是只比较历史计数。原始旧版位图输出保留，不把已有批准差异直接声明为无差异等价。

这些检查找到6项Create／Paint取消后的缓存损坏：移动后调整画布，或复制／移动后调整图像，再取消时用旧索引写回新网格缓存，导致画面和来源不一致、保存重开变化。取消改为只收集预览索引涉及的当前格，复用tiles::Catalog／cellPixels准备这些格的来源像素后写回当前规范所有者缓存；不改资源、格引用或已执行的尺寸命令。所有单元格准备和预算检查先于写入；不分配整张画布作取消副本，保留现有来源采样和格变换算法。修复后64组命令资源与取消／确认重开检查通过。

继续检查发现12条“取消后撤销画布／图像／替色”链会恢复未确认浮动缓存，而资源仍是原始内容。旧版确有该效果，但它保存重开后改变画面，因此按仓库规则24行请求产品决定。用户于本对话2026-11-23明确选择：**“按资源重建缓存，保证保存重开一致（推荐）”**。这项新行为取代该12条链的旧缓存效果；未以超时或推断代替授权。

依据该决定，pushEdit仅在普通网格缓存浮动期间，对资源历史beforeTimeline中实际浮动的规范所有者缓存，使用该快照自身的网格与来源重建。保留原资源／来源ID、几何、实例、链接、其它所有者、选区与历史顺序，不新增HistoryStore API或公有头文件。隔离Edit／Hybrid预览与延后预览本就未污染来源缓存，不额外处理；普通RGBA／蒙版／多Cel历史数组引用规则不变。12条链及完整64组现在通过来源／格引用／显示／保存／Undo／Redo检查（floating-tile-resource-complete-contract-validation.log）。

完整契约现注册floating-tile-document-commands与真实旧版fixture；旧版输出未改写成原生输出。正式构建和最终回归结果完成后补记。

## 本模块最终结论

已登记的四模式×复制／移动×四文档命令×取消／确认事务模块完成本轮迁移及定向验收，包含用户本轮明确选择的资源权威Undo语义。它不是64组原始旧位图完全等价的声明：旧生命周期和网格元数据按实际旧版核对，四项已批准差异按各自明确预期和资源／显示／保存契约核对。未声称完成任意链接／外部引用拓扑、任意复杂变换、长期压力及全软件替换验收。

最终唯一正式floating-tile-resource-module-final-build成功；标准CTest真实旧fixture17.01秒及完整64组0.89秒通过，共17.97秒。完整free-tile-project58.56秒、document-raster-history3.07秒通过，共61.69秒。实际正式程序2×完整入口：grid-transform-entry-only3.03秒、image-resize3.95秒、canvas-resize7.88秒、color-replacement2.81秒，均exit0，见floating-tile-resource-module-final-ui-validation.json。普通32／160、蒙版48／240、多Cel16／80回归通过。最终来源1142／证据快照和diff通过，strict因其它整体缺口继续1。没有布局／素材变更或新的人工图像验收。无发布、版本变更、外部工程、用户数据清理或live构建／程序，整体仍INCOMPLETE。
