# 普通浮动内容与文档命令：完整旧版事务对照（2026-11-23）

## 真实来源与纠正

本轮实际运行旧workspace-commands-selection-floating、workspace-commands-document-io、workspace-commands-color及applySelectionTransform。对照FloatingPaste类型、clipboard小块／大块阈值和已有workspace-floating-clipboard测试，不能只根据命令没有commitFloatingPaste推断所有浮动内容都与源像素独立。

旧版小块浮动直接修改当前像素并持有previewEdit；延后预览不修改源。前一轮替色加入的isolateReplacementClipboard强制把小块普通剪贴板切到延后合成，是未经用户指定的新行为，本轮删除。继续原缓存／延后两条算法和性能选择，并按旧版重放取消、提交、撤销和重做。此前另存为／导出／裁切的明确提交边界不变。

| 旧版行为 | 实际证据 |
| --- | --- |
| 小块缓存参与尺寸或替色命令 | applied观察保留已合成像素；取消仍按原previewEdit恢复，可能覆盖后来的替色结果 |
| 延后浮动不参与源像素命令 | applied源保持无浮动；确认浮动时才在当前文档上执行原变换 |
| 确认采用浮动保存的目标选区 | 尺寸调整后的当前选区可以变化，settled仍回到pending.target |
| 操作后历史保留像素数组引用 | 缓存浮动取消恢复数组后，尺寸历史redo观察到该变化 |

这里记录的是旧版可观察行为；没有把更直觉的“统一独立源”替代旧实现。

## 原生适配

- 继续不提前提交普通浮动的图像／画布尺寸及替色入口；恢复原cached／deferred选择。
- commitFloatingPasteImpl复用floatingSelectionMask还原浮动自身目标，再沿原分支提交；不借尺寸命令改变已保存的目标。
- 缓存浮动尚未结束时，pushEdit对afterTimeline、afterCels及surfaceChanges.after复用既有LinkedPixelStorage::share，并要求来源所有者与几何／格式一致。保留旧操作后数组引用，避免独立副本令redo丢失未另立历史的浮动恢复；不新增历史存储／重放类别或更换性能算法。
- 已有替色核心与GUI中“取消浮动后所有像素均保持新替色”的新假设按实际旧版取消结果纠正。尺寸取消／提交、绘图历史、关联资源和异步缩放架构继续复用。

## 可重复验收

make-floating-document-oracle.cjs在native/build生成隔离Vitest配置与观察代码，加载实际旧版Store和核心；不向legacy写入源码。矩阵为复制／移动 × 缓存／延后 × 画布尺寸／图像尺寸／普通替色／颜色板替色 × 取消／提交，共32个事务；每个事务记录before、applied、settled、undo、redo五阶段。

floating_document_commands_test.cpp通过既有Document、ImageResizeTask及浮动提交／取消接口逐项比较160个状态：尺寸、每个画布像素、选区矩形、色板ID／颜色、历史位置和pending状态。测试友元仅切换相同小输入的缓存／延后状态以覆盖两条实际旧版路径，不修改生产阈值或算法。真实旧版32组生成成功，最终原生160项状态比较通过。

过程记录：初次测试入口访问Timeline私有方法，改为构造公开State；之后真实对照发现提交目标选区及尺寸历史after数组引用两处差异，均修复。原始失败日志保留，不修改旧版生成的预期。

唯一正式floating-document-module-build成功。完整受影响GUI1×／2×均exit0：替色2.09／2.05秒、图像尺寸3.20／3.44秒、画布尺寸5.39／5.39秒，原全部表单／资源／取消／失败断言保留，结果见floating-document-module-ui-validation.json。普通替色、图像尺寸任务、画布尺寸三个既有核心CTest通过（共0.29秒）。32组实际旧版生成及最后160状态原生比较分别见floating-document-oracle-generation.log与floating-document-after-buffer-validation.log；中间失败均保留。

本模块普通浮动链路已按登记范围完成迁移和定向验收。来源1142文件／证据快照及diff通过，strict继续因整体缺口退出1。本轮没有界面布局／素材变动，不新增或声称新的图像验收。

## 保留范围

本矩阵针对普通RGBA浮动复制／移动与四个文档命令。蒙版浮动、多Cel结构浮动、瓦片资源、复杂变换和长期组合继续保留各自已有证据与尚未证明的边界，不能用32组扩大成全软件等价声明。整体仍INCOMPLETE，无发布、版本变更、外部工程或用户数据清理。
