# 索引色画布工具集成（2026-11-21）

后续收拢：本文件登记的公共喷枪自适应轮廓与粒子顺序差异，已由[喷枪自适应预览模块](canvas-adaptive-airbrush-preview-20261121.md)接入并定向验证；浏览器/原生亚像素AA差异按必要后端适配单独记录，桌面验收仍保留。
状态：本轮接线及混合格式填充修正通过定向核心与正式入口检查。整体功能迁移仍未完成。

## 模块范围

承接已开放的索引色工程生产入口，对画布上的颜色解析、移动/文字命中、喷枪预览、选择反馈及对齐/移动高亮缓存作完整接线。继续复用已迁移的绘图事务、色板映射、合成、64px反馈块、32块缓存、对齐256项缓存及移动高亮LRU。不重写笔画、喷枪随机序列、选区变换或合成算法。

旧版依据：useCanvasLayerFeedback.ts 的 topEditableLayerAt 与 alignmentTargetBoundsForLayers，useCanvasTextPreview.ts 的 textLayerAt，document-model.ts 的 readLayerColorAt/readLayerVisibleColorAt/rasterContentBounds，canvas-render-airbrush.ts 与 canvas-render-preview-pixels.ts 的实际预览调用；移动高亮沿用既有 canvas-click-flash 测试与实现来源。

## 接线与纠正

移动与文字遮挡原先直接取32位存储字的高字节，把低值索引ID当作透明。现通过既有 RasterColorContext 的工具读取语义解析（重复ID取首项），再应用活动帧的可见图层蒙版；稀疏蒙版之外保持源颜色。移动命中与旧版一致不因图层opacity=0跳过，隐藏/锁定守卫仍保留。

对齐边界扫描使用已有色板可见ID集合，包括非透明ID0。缓存键增加可见ID集合与栅格格式；RGB变化但可见性不变仍复用扫描，不因一次取色复制整张表面。普通RGBA行为与延迟首次扫描保留。移动高亮在现有降采样/透明度/LRU算法之前解析颜色，正式缓存身份包含工程revision，防止改色后复用旧位图。

选择反馈同时比较独立工程revision、实时contentRevision、浮动预览revision及帧/工程身份，既刷新色板/元数据变化，也保留实时笔画和取消后的失效。未缩减原有块缓存。

喷枪预览读取实际格式和活动蒙版，使用旧版画笔opacity、简单墨水及既有颜色模式归一化，再交给现有图层/蒙版合成与棋盘格显示；粒子收集后一次区域合成，避免逐粒子重复合成。轮廓读取合成颜色而非原始ID。空闲使用当前墨色，绘制中使用当前笔画捕获色。对称、重复视图、粒子几何和选区流程保持原有实现。

## 定向证据

alignment-tests 通过：保留原RGBA对齐/缓存检查，新增低值ID、透明/非透明ID0、色板alpha变化导致缓存失效、RGB变化保留扫描、稀疏负偏移。

move-click-flash-tests 通过：索引表面与明确RGBA等价表面在缩小/原大/放大时逐像素、扫描次数一致，含重复ID首项、缺失ID、透明及半透明，原有LRU/存储身份/相位/预算检查仍通过。

indexed-runtime-tests 使用既有真实旧版53组合成与12组内容样本执行通过，新增工具读取、稀疏蒙版、半透明覆盖、画布外和缺失ID检查；没有重新生成未变oracle。

正式入口 --tile-repeat-check 配合 MOONSPRITE_TILE_REPEAT_CHECK_PHASE=indexed-tools，检查普通indexed和indexed工程中混合RGBA Cel、重复视图、画笔/喷枪像素预览、真实画笔/橡皮指针及Undo/Redo、改墨色后的空闲预览、移动命中/蒙版/色板变化、选择反馈实时笔画/取消、文字遮挡等。

首轮正式构建在检查到反馈还需独立实时内容修订键后主动停止；只停止已核对身份的本次CMake构建树，不修改运行中的编译输入，不以观察超时重启。补齐缓存字段后统一构建。没有删除工程、恢复、日志、缓存或夹具。

## 验收边界

唯一正式 Release 最终构建退出0，日志 native/build/indexed-canvas-tools-mixed-fill-final-build.log。新 indexed-tools 专项实际进程退出0（2.10秒），完整阶段见 native/build/indexed-canvas-tools-formal-final-trace.tsv；普通indexed与混合RGBA Cel在两种重复视图均经过预览、真实提交、独立合成颜色对比及Undo/Redo。既有 --layer-move-check、--text-tool-check 实际进程退出均0。没有替换正式产物路径或生成preview版本。

四个相关目标通过：alignment、move-click-flash、indexed-runtime，以及填充修正后重新链接并执行的 indexed-fill。后者复用现有oracle，通过1,332组实际旧版填充事务和172组链接事务。修正后的runtime目标再次执行通过，含新增混合填充与原53组合成/12组内容样本；未重复未改动的alignment/flash或重新生成oracle。

首轮与诊断轮正式专项在混合RGBA Cel失败；诊断字为0x40000000透明黑、实际显示为棋盘格上的0xff909090，定位整层填充将ID1写入RGBA缓冲。对照 tools-fill.ts 的 fillSelectionOrCanvas/normalizeLayerPackedValue，改为逐个resolved目标格式计算填充值并选择稀疏分支，保留已有目标/共享遍历、预算、单次历史及回滚。新增RGBA/indexed文档×RGBA/indexed表面四组及混合多目标的填充/Undo/Redo。首次核心新增用例错误地把新建稀疏空Cel的存储向量当成完整画布，改用画布坐标读取后通过，未修改原撤销几何语义。

来源1071文件覆盖及证据快照、645源码/287目标架构检查通过；覆盖不是行为等价声明。git diff检查通过，无发布、版本变更或用户数据清理。此模块不代表所有索引色工具/特殊图层/硬件压感组合均已等价，也不代替人工鼠标、多显示器/DPI或长期桌面验收；其它领域迁移继续保留。

另行登记公共渲染缺口：旧版 canvas-render-airbrush.ts 最终使用 canvasAdaptiveContrast 按已渲染背景逐像素构造轮廓，并在粒子之后绘制；现有原生轮廓几何/绘制顺序仍沿既有实现，本轮仅纠正索引/合成取色及0.2126/0.7152/0.0722亮度权重。不能据本轮宣称完整喷枪轮廓与浏览器渲染等价。该实际功能继续纳入后续公共画布渲染模块，不能当作通用浏览器兼容层要求或忽略。

后续公共渲染模块须承接上述自适应轮廓差异，不能把本轮颜色/存储接线通过视为该差异已解决。
