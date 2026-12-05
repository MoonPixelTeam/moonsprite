# 普通导出设置与提交链路（2026-11-23）

最终状态：本模块下列已登记导出路径完成接线及定向验收；正式构建成功且无在途构建／运行。原保留的切片Alt复制及待提交渐变快捷键综合检查阻断已由文末两条后续模块验收收口，整体迁移仍INCOMPLETE。以文末最终证据表及后续收口记录为准，过程中的构建中／待验收描述仅为保留的历史记录。

## 模块范围和来源

承接旧 ExportDialogHost 的普通导出设置：文件名／路径、格式和目标、帧范围／方向、倍率／修剪、命名预设和按文档记忆，以及实际提交、取消、失败重试和导出后打开目录。编码器和既有批量导出实现直接复用，不重写格式算法；精灵表和缩时另有模块记录。

实际来源：

- `legacy/src/renderer/src/components/app/ExportDialogHost.tsx` 和 `.test.tsx`：表单字段、条件可见性、默认值、格式切换、预设与一次性提交。
- `legacy/src/renderer/src/components/NumberInput.tsx`：非live草稿、算式、规范化、步进和标签拖动。
- `legacy/src/renderer/src/core/document-files.ts` 的 `sanitizeFileStem`、`core/export-settings.ts`：文件名和记忆。
- `legacy/src/renderer/src/platform/export-location.ts` 和测试：选择输出位置。
- `legacy/src/renderer/src/store/workspace-commands-document-io.ts::exportActive`：提交时才提交浮动粘贴，进度、取消、完成和失败。
- `legacy/src/renderer/src/store/document-file-service.ts`：路径、冲突、格式编码及按整数百分比生成输出。

## 保留和接线

既有原生格式／目标／范围／方向／修剪下拉、文件位置菜单、倍率快捷条和滚动、PixelPresetControls、按文档记忆、批量路径计划、原子写入、音效／统计／扩展完成事件继续使用。源文档历史不因导出新增记录；真正提交浮动粘贴时沿用已有粘贴历史。

四个数值字段接入 PixelEntry 的 deferredNumeric、算式、步进及 mounted 状态：百分比1..6400，SVG乘数1..64，首末帧1..实际帧数。SVG继续使用既有整数百分比编码选项，不新增另一套倍率算法；原生编码入口已有的整数规范化继续保留。提交和保存预设前消费有焦点的有效草稿；标签拖动按实际上方标签位置命中，关闭释放捕获。

普通单图／动画／帧序列入口允许尚未提交的浮动粘贴，打开和取消保持其状态。真正提交时按旧 exportActive 在路径选择／冲突／编码之前调用既有 commitFloatingPaste，包括随后取消文件选择的情况。

文件名提交直接复用已迁移的 framePngExportStem（实际 sanitizeFileStem），保留名称中的斜杠为下划线，不再把整个名字当文件路径后仅取末段。空Unicode空白回退到规范化文档名；精灵表同样复用此既有函数，移除该入口自己的重复清理代码。

单图和GIF／WebP原先直接在UI线程编码，本轮接入既有 BatchExportTask 的协作DocumentSnapshot捕获、后台编码、取消及结果接纳。任务只持不可变快照、选区、路径和格式值，既有编码器及原子writer不变。同步调用顺序以既有原生MessageLoop等待模式保持，同时处理绘制和取消；复用scriptSaving的关闭保护和延后关闭。失败及取消回到可重试表单，不保存成功记忆。

## 验证过程与保留失败

- `build/ordinary-export-legacy-module-tests.log`：实际旧Host／位置选择／帧范围25项通过。
- `build/ordinary-export-core-validation.log`：image-export、gif-export、batch-export-task三项通过（1.68秒）。编码器／任务接口没有新增变更。
- `build/ordinary-export-module-build.log`：首轮正式构建成功。
- `build/ordinary-export-initial-validation.json`：首个导出检查失败于有焦点的草稿输出读取。旧检查没有把Editor挂到窗口，无法建立真实焦点；现按既有导入检查的方式接入实际desktop/window。保留原像素和尺寸断言，不通过手工先提交规避。
- `build/ordinary-export-worker-build.log`：报告CallbackMessage参数要求右值引用的编译错误后终止；以move传递后，`build/ordinary-export-worker-fixed-build.log` 正式构建成功。

现有smokeStaticExport增加：真实表达式Enter不提交、草稿／步进／非法算式／上限、SVG倍率、范围上下限、文件名清理、实际菜单浮动打开／取消／提交，以及单图／GIF／帧序列实际输出读取和源Undo／Redo；使用真实队列回调在协作捕获阶段取消，检查忙碌控件、无输出、无源历史修改，不使用延时猜测worker状态。

最终构建、受影响GUI及图像验收尚待完成。本模块及全软件迁移此时仍未宣告完成；来源覆盖通过不代表行为等价。


后续验收记录：`build/ordinary-export-consumers-validation.json` 的格式首选／切换、记忆、SVG、打开目录、GIF图层和帧序列六项2×均退出0。完整切片工具检查在导出前的Alt复制手势断言失败（`native-slice-error.txt: Alt drag commits copied slice`），该生产交互没有在本模块改动，另列切片模块待查，不将其解释为导出通过。普通导出检查已加入直接切片目标导出／PNG回读／倍率及源历史不变断言。

`ordinary-export-worker-validation.json` 及 `ordinary-export-final-validation.json` 保留夹具失败：两帧用例把粘贴放在第二帧，却先读第一张空PNG；真实文件已确认两帧均8×2，首帧透明、末帧含粘贴。修正为同时检查首帧透明和末帧像素。随后撤销对空帧恢复的内部稀疏Cel缓冲使用了全画布数组预期，改用原有canvasPixels()核对相同画布像素，生产undo未变。正式 `build/ordinary-export-canvas-assertion-build.log` 正在重编此验收代码，生产实现与前述六项通过时相同。

单文件后台取消为原生任务的协作取消：捕获及编码前后、原子写入前检查令牌，不声称可在编码器内部立即抢占；已写文件不回滚。这是复用现有原生导出服务的技术适配边界。


`ordinary-export-canvas-assertion-build.log` 已成功；`ordinary-export-canvas-final-validation.json` 的普通导出1×／2×均通过，包含真实焦点草稿、输出读取、画布Undo／Redo、捕获取消和直接切片输出。随后JPEG检查发现旧“图层文件名”断言要求表单立即带图层名，但实际旧Host只显示文档基础名，document-file-service在导出目标路径中追加图层名。原生单图层静态输出确实未接入此路径规划；本轮改为直接复用planStaticLayerExport，冲突针对实际目标，基础名不弹多余覆盖提示，记忆仍保留请求基础名。JPEG及静态图层夹具现分别验证基础表单名和追加图层名后的实际输出，保留原始像素／编码bytes及源隔离检查。`ordinary-export-layer-path-build.log` 正式构建中，未提前认定最后修复通过。


`ordinary-export-layer-path-build.log` 已成功；`ordinary-export-layer-final-validation.json` 的JPEG与静态图层2×通过。WebP实际编码／失败重试／保存记忆检查已通过，但后续旧断言要求帧序列禁用WebP；这与实际Host允许所有格式且切换动画时强制document目标相反，原生该选项此前也已启用。现保留PNG自动初始值，并实测选择WebP后成为文档动画；最后仅此夹具变更的 `ordinary-export-webp-contract-build.log` 正在构建。

`ordinary-export-shared-final-validation.json` 的精灵表PNG自动2×和普通导出1×／2×均退出0，覆盖最后图层路径生产代码。已查看2×离屏原生控件合成图 `build/Release/export-dialog-static-module-final.png`、`export-dialog-animation-module-final.png`，数值步进、表单分组和底部按钮未见重叠；这不是新的物理桌面输入／显示器DPI验收。

另一个完整组合检查 `ordinary-export-remainder-validation.json` 在到达本轮后台导出路径之前，失败于渐变快捷键 `Shortcut silently discarded gradient`（`build/pending-gradient-io-error.txt`）。不改断言或将该综合检查标为通过。切片Alt复制和待提交渐变快捷键这两项保留为明确交互缺口，后续分别在切片／共享命令模块处理，整体迁移保持INCOMPLETE。


## 最终功能—证据矩阵

| 路径 | 最终证据 |
| --- | --- |
| 默认格式／格式切换／文档目标／帧序列与动画互转 | consumers-validation的format-preference；webp-final-validation。实际旧Host相关测试通过 |
| 数值草稿／表达式Enter／步进／无效表达式／限值／SVG单位／范围 | shared-final-validation的export-dialog1×／2×，使用真实窗口焦点 |
| 文件位置／取消／失败重试／名称清理／预设及记忆 | consumers-validation的memory／folder；JPEG及WebP检查；export-dialog预设存储与名称断言 |
| 浮动粘贴真实菜单打开／取消／提交 | export-dialog1×／2×，提交只产生原粘贴事务；实际PNG／GIF／双帧输出读取，首帧透明／末帧含粘贴，源画布Undo／Redo |
| 单图及GIF／WebP后台捕获／编码／原子写入 | export-dialog、SVG、JPEG、WebP检查，复用BatchExportTask；真实UI回调捕获阶段取消，无文件／无源历史变动，忙碌控件及重试恢复 |
| 静态／动画单图层与命名／冲突路径 | layer-final-validation的JPEG／layer两项；consumers-validation的gif-layer；原规划器继续负责实际目标路径 |
| 帧序列与直接切片导出 | consumers-validation的frame-PNG；export-dialog双倍率切片PNG回读／倍率／源历史隔离 |
| 受影响的共享精灵表文件名路径 | shared-final-validation的sheet-PNG-auto2× |
| 原生布局 | 2×静态／动画离屏控件合成图已查看，不冒充物理输入或全DPI验收 |

最终唯一正式构建：`build/ordinary-export-webp-contract-build.log`，exit0。前一 `ordinary-export-layer-path-build.log` 已包含最终生产实现，最后构建仅修正WebP旧夹具。两者均已终止。

12项适用运行检查全部exit0：`ordinary-export-consumers-validation.json`前六项、`ordinary-export-layer-final-validation.json`前两项、`ordinary-export-shared-final-validation.json`三项和`ordinary-export-webp-final-validation.json`一项。各报告后续失败项没有删除或覆盖，不能把整份含失败的报告说成全部通过。旧版25项、原生核心3项通过，不重复未改动编码器的全格式回归。

最终来源1138文件／快照和diff检查通过；strict继续exit1。以下两项不是本模块通过证据：完整slice-check在Alt复制阶段失败，完整pending-gradient-io-check在快捷键阶段失败。两项继续作为共享交互模块的明确待修项；不宣称普通导出与全软件所有交互组合均已验收。


2026-11-23后续切片模块复核：此前Alt复制失败已确认由悬浮主预览栏覆盖测试坐标造成，生产拒绝穿透正确；夹具临时关闭／恢复预览栏后原完整Alt复制／组移等断言1×／2×通过。完整切片编辑与JSON读取差异均有后续定向收口证据，见[slice-editing-module-migration-20261123.md](slice-editing-module-migration-20261123.md)。渐变快捷键综合失败仍未在本轮处理。


2026-11-23渐变衔接后续：原快捷键综合错误文本为旧记录，当前指针检查失败来自浮动预览遮挡viewport中心；夹具选择真实画布点后完整68决策双倍率通过。随后补齐脚本导出决策／粘贴／校验顺序，最终73决策双倍率及共享导出两项通过，见[pending-gradient-io-module-migration-20261123.md](pending-gradient-io-module-migration-20261123.md)。此前登记的切片与渐变综合检查阻断均已分别收口；整体迁移仍INCOMPLETE。
