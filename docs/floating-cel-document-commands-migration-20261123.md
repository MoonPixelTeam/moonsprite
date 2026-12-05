# 多Cel结构浮动与文档命令事务（2026-11-23）

范围：普通图层的多帧选区Cel粘贴，已有目标帧／粘贴追加帧，与画布尺寸、图像尺寸、普通文档替色、颜色板替色交互的取消、确认、Undo及Redo。继续使用原生现有Cel剪贴板、浮动变换、后台尺寸任务、资源与历史域；不新增公有头文件、历史类别、窗口或素材。

## 旧版实际逻辑

`workspace-paste-cel-selection.ts` 按目标层／帧定位载荷，先追加不足的帧，再对每个目标调用 applySelectionTransformLayerState。pending.layers保存每个预览编辑；structureHistory只记录追加帧。

`workspace-commands-selection-floating.ts`／`workspace-floating-preview.ts`取消时先按每个previewEdit恢复当前数组，再移除追加帧，不恢复整个文档。确认时组合原像素历史与选区历史；Undo先像素后结构，Redo先结构后像素。

`core/history.ts` 在确认时以当前目标宽度／存储原点将索引转成历史坐标。重放写入现有表面，不保证为追加帧重新生成足够容纳载荷的像素范围。因此本轮实际旧版样本的追加帧在Redo时重新建立1×1空表面，原x=2位置的像素历史越界跳过；不把更直觉的完整载荷重建当作旧版行为。

尺寸快照边界：`workspace-document-history.ts::restoreDocumentCanvasResizeSnapshot`遍历当前仍存在的Cel并按ID恢复，缺失目标跳过；`core/document-model.ts::restoreDocumentImageResizeSnapshot`写回原来捕获的表面对象，不重新插入已移除的帧和Cel。取消结构浮动后再Undo／Redo尺寸，不应因临时Cel已消失而失败。

## 必要原生适配

- 取消按目标preview像素写回当前所有者，保留当前尺寸、其它像素编辑和历史数组引用；随后只移除粘贴追加的帧与Cel，恢复原有会话选择。
- 确认不再把整个粘贴前后时间轴放进snapshotHistory。追加帧沿既有FrameHistory／detachedFrames／detachedCels，作为父历史第一个结构子项；像素子项继续复用现有targetCelId、pixelAddress及稠密索引色历史。现有PreparedHistoryReplay负责正向／反向和失败补偿。
- 追加帧Redo复用空Cel结构，不保存浮动期间整份像素作为结构内容。保留已有普通／瓦片／自由层空单元格所需的数据类型；普通层重新建立1×1原点表面。
- 只有尺寸快照的Cel替换／表面／偏移重放允许跳过已消失目标。现有目标仍校验所有者、链接、结构元数据及预算；普通像素、图层、帧及其它历史目标校验保持。复用现有元数据草稿和可逆交换，没有修改HistoryStore或全局回放顺序。
- 防止只有结构子项时被“单像素子项展平”分支丢弃FrameHistory。

## 真实对照

复用现有生成器的cel模式，加载实际旧pasteCelSelection、Store和尺寸／替色命令。矩阵：已有目标帧／追加帧 × 四命令 × 取消／确认，共16组；记录before、applied、settled、undo、redo，共80状态。除了原尺寸、选区、颜色板、活动画布、历史位置及pending，还逐帧核对所有画布像素和帧数；不以当前活动帧代替其它Cel验收。

旧版16组实际生成成功，最终原生80状态全部匹配，记录在floating-cel-document-dimension-replay-validation.log。普通浮动32组160状态和蒙版48组240状态回归通过。初轮整时间轴恢复、追加帧Redo内容及两项尺寸历史目标失败均保留；预期文件未改写为原生输出。

唯一正式Release构建成功（floating-cel-document-module-build.log）。原有cel-selection-clipboard与document-raster-history两项CTest通过，共3.16秒；后者继续覆盖普通缺失目标拒绝及事务补偿。cel-selection-mask原有24组上下文检查通过。实际完整Cel剪贴板入口1×／2×为1.20／1.66秒，混合工程tileset-management的grid-transform-entry-only入口2×为2.95秒，均exit0，见floating-cel-document-module-ui-validation.json。

原有mixed-cel-selection检查在追加帧Redo后要求x=1载荷完整恢复，与旧版快照假设冲突。追加运行实际旧版含无关网格层／自由瓦片层的两组x=1夹具，确认settled有像素、Redo为0（floating-cel-mixed-redo-legacy-validation.log，11.19秒）；只修正旧测试的该Redo预期，保留初次预览／提交／重开／取消／结构／资源／链接／剪切撤销的原断言。最终mixed-cel-selection四组检查全部通过（floating-cel-document-mixed-final-validation.log）。本轮未改变布局／素材，不新增图像验收结论。复杂变换、更多层／链接拓扑、瓦片资源和长期混合操作继续按各自来源与缺口验收；整体迁移仍INCOMPLETE。

来源1142文件／证据快照及diff检查通过；strict因整体已登记缺口继续退出1。无版本变更、发布、外部工程、用户数据清理或live构建／程序。

后续完整资源回归修正：beforeCelTimeline也由自由瓦片源／实例变换使用。普通Cel的逐像素恢复＋追加帧取消必须仅作用普通Cel载荷；f.freeTile保留原有整份资源快照回退。瓦片浮动核对时通过完整free-tile-project发现该分流回归并修复，证据与最终运行结果见floating-tile-document-commands-migration-20261123.md。前轮cel-selection-mask／mixed-cel-selection定向通过不覆盖自由源取消。
