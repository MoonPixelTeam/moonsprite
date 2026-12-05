# 历史标签的操作上下文（2026-11-24）

## 来源与调整

旧版 `core/layer-operations.ts::reorderLayers` 用 `core.layerOperations.reorderLayers`（拖动图层）；像素移动由 `workspace-commands-layer-structure.ts` 使用 `canvas.history.moveLayer`（移动图层内容）。原生两者共用移动图层字面，现分别对齐；保留原有事务及UndoRedo。

旧版 `canvas-pointer-up.ts` 取快捷键工具名称作为魔术橡皮擦的历史标签。生成器直接执行实际 `locales/shortcuts.ts`，将该工具九语言名称接入运行资源，不自行改写译文。

旧版GIF导入在 `workspace-commands-animation-frame.ts` 明确固定写入“导入 GIF 到时间轴”；原生改回这一原始文案。工程回档在旧版本就固定写入“回档工程备份”，保持原样，不把它当作尚缺翻译。

## 验证和剩余

正式Release成功。history-panel核心0.03秒（总0.09秒）、完整正式history-panel7.4180404秒通过；实际重排名称及UndoRedo检查保留。运行资源内九语言魔术橡皮擦与实际快捷键目录逐项相同，九种重排名称存在，共18项检查通过。来源1177和快照、diff通过，无新截图。

七项遗留中，重排／移动、GIF和魔术橡皮擦已处理，回档已证实为旧版固定文案。剩余替色、自由瓦片绘制与蒙版绘制依赖具体工具／目标，继续保留，不能用通用别名抹去上下文差异。整体INCOMPLETE。
