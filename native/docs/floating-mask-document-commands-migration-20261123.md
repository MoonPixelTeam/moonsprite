# 蒙版浮动与文档命令事务迁移（2026-11-23）

范围：活动附加蒙版上的浮动复制／移动，与画布尺寸、图像尺寸、整蒙版替色、选区替色、普通文档替色、颜色板替色交互。承接既有浮动、尺寸任务、蒙版工具及历史框架；不新增入口、布局、图标或公有头文件。

## 实际旧版依据

- `workspace-commands-selection-floating.ts`：通过 activePaintLayer 保存蒙版 ID，取消调用 restoreFloatingPreview；确认恢复 pending.target，并组合像素与选区历史。
- `workspace-floating-preview.ts` 与 `core/history.ts`：取消按 previewEdit 的像素索引恢复当前数组，保留当前几何及其它编辑；已提交像素历史只重放涉及的像素。
- `workspace-commands-document-io.ts`、尺寸核心和 `workspace-commands-color.ts`：尺寸命令不先确认浮动；画布仅移位时保留蒙版像素数组；替色的 layer／selection 使用 activePaintLayer，document／palette 处理对应普通文档／颜色板。
- `workspace-commands-clipboard.ts`：超过 256×256 面积的剪贴板进入延后预览，包括蒙版。`useCanvasSelectionTransform.ts` 和 `workspace-commands-selection-move.ts` 的普通蒙版拖动／键盘移动不启用延后模式。
- 延后蒙版的旧版边界：确认代码以 pending.layerId 查找 document.layers，蒙版 ID 不在该数组，因而没有预览编辑的延后蒙版不会补算像素。实际48组中的所有延后确认均保留当前蒙版像素，只记录必要选区变化。旧合成器也在普通文档渲染层中查找该 ID，不能显示蒙版延后覆盖；原生保留源显示。不能把普通 RGBA 延后确认路径套用到蒙版。

## 原生适配

- 取消不再安装整份 beforeMasks。普通缓存浮动记录实际 before／after 像素，按当前蒙版数组索引恢复，只改动预览涉及的像素。
- 缓存确认复用 MaskRasterHistory；用已有父 Edit 的选区字段和子像素历史组合，避免 terminalHistory 忽略父选区字段。历史坐标在确认时按当前蒙版存储宽度／偏移转换，保留旧版尺寸调整后的实际重放行为。
- 蒙版替色标记 colorReplacement，复用同一像素历史，只撤销替色涉及的像素，保留浮动取消产生的其它变化。
- 缓存浮动期间，尺寸历史的 after 蒙版复用 LinkedPixelStorage.share；仅像素布局和内容均未改变的 before／after 蒙版共享同一 live 数组，承接旧版画布偏移历史的数组引用。图像缩放的 before 数组保持独立。
- 整块蒙版的原偏移优化保留；取消只恢复偏移，提交前后均取当前蒙版状态，仅修改目标蒙版的 before 偏移，不回退其它蒙版或中途命令。
- 真正大剪贴板按旧阈值进入延后模式。延后确认不新增像素编辑；复用普通图层原像素作为渲染输入，避免将蒙版灰度源错误覆盖到普通 Cel。隔离蒙版视图继续读取实际蒙版。

## 对照与验证

复用 `make-floating-document-oracle.cjs` 和 `floating_document_commands_test.cpp`，新增 mask 模式及 CTest fixture，不向 legacy 写入源码。真实旧版矩阵为复制／移动 × 缓存／延后 × 六个命令 × 取消／确认，共48组；每组记录 before、applied、settled、undo、redo，共240状态。比较文档尺寸、普通画布每像素、活动蒙版每像素、选区、颜色板、历史位置和 pending 标记。

真实旧版48组已生成，最终原生240状态全部匹配（`floating-mask-document-final-validation.log`）。普通32组160状态回归通过（`floating-mask-ordinary-regression.log`）。额外真实生产阈值检查覆盖257×256剪贴板的延后／取消／确认／Undo／Redo及源显示，整块蒙版平移检查覆盖取消、确认、Undo／Redo；不把友元强制延后矩阵算作自然键盘移动入口。

过程失败保留：整份快照取消破坏尺寸／替色结果；画布 before 数组引用与替色全快照撤销不符；terminal 蒙版历史忽略选区字段；曾尝试延后确认补算像素，48组真实旧版结果否定该推断，已撤销。预期文件保持旧版实际输出，不为通过测试修改。

唯一正式 Release 构建成功（floating-mask-document-module-build.log）。四项相关 CTest：attached-masks、color-replacement、image-resize-task、canvas-resize 全部通过，共0.44秒。完整实际入口检查：附加蒙版1×／2×为3.26／5.73秒，替色2×为3.08秒，图像尺寸2×为3.47秒，画布尺寸2×为5.95秒，均exit0，保留原有断言；结果见 floating-mask-document-module-ui-validation.json。没有布局／素材变化，不新增图像验收结论。

来源1142文件及证据快照检查通过，diff检查通过；strict因其它已登记迁移缺口继续退出1。本模块的定向结果不能扩大为所有蒙版变换／多Cel结构／瓦片及长期组合等价；整体迁移继续 INCOMPLETE。无版本变更、发布、外部工程、用户数据清理或运行中的构建／程序。
