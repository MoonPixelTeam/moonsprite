# 滤镜预设大画布准入（2026-11-23）

实际依据为legacy/core/filter-presets.ts的六种renderFilterPreset分支，以及workspace-commands-layer-adjustment.ts::applyFilterPreset的资源检查、预览和图层插入流程。旧版先检查资源，按完整画布生成RGBA覆盖图层，再按色彩模式转换和建立动画链接；不限制画布边长1024或覆盖图100万像素。

原生checkFilterBudget的1024边长限制及调用renderFilterPreset时的默认1Mi像素上限阻断已准入的大工程。原实现在1025×3的首个预设稳定失败。现在复用validateImportedImageDimensions，然后保留原有filterStoredBytes／checkFilterMemory的256MiB工作预算、图层数、调色板和动画帧分配检查。通过预算后将已验证的width×height传给原覆盖图生成器。未修改六种像素算法、链接规则、预览事务、LCD独立来源表面算法或公有头文件。

make-filter-canvas-oracle.cjs直接执行实际旧版renderFilterPreset，对全部输出像素计算32位摘要。六种预设×1025×3、3×1025、4097×257共18组；最后一种超过原1Mi像素门槛。原生实际文档命令核对完整像素摘要、两帧链接、来源像素、隔离预览／取消、应用单次历史、Undo／Redo和画布尺寸；六组横向样本另做真实工程编码／重新导入。4096×4096加来源快照超过现有工作预算，仍在捕获阶段拒绝并保留工程。

18组新增检查通过；原filter-presets回归通过0.21秒，覆盖原六种算法、LCD、预览失效、历史、保存与恢复。唯一正式filter-canvas-module-build成功；实际正式程序--filter-presets-check通过4.412秒。该运行检查是已有完整滤镜交互回归，不声明大画布人工视觉验收。

关联索引色回归发现旧测试仍要求生产导入拒绝indexed。2026-11-21已经迁移正式索引色工程准入，因此改为实际prepareEditableImport成功及与已解码manifest相同的indexed色号。原始归档的色号仍单独逐项检查；隐藏色号在解码时按已有旧版规则映射，不能误要求映射前后原始数值相同。未修改生产导入／编码／调色板规则，重复色号拒绝、三种编码及原756组滤镜命令对照保留。最终756组实际旧版命令、19组共享来源、三种编码与任务失效／取消检查全部通过。中途旧gate及错误比较映射前后色号的失败日志保留。

来源和全局strict状态单独记录。整体迁移仍INCOMPLETE；无版本发布、外部工程、图标重绘或用户数据清理。

最终标准CTest：实际旧版fixture18.32秒、原生大画布0.21秒，共18.61秒全部通过。来源1149文件及快照通过；strict因全软件既有缺口返回1，差异空白检查通过。正式程序与构建任务均已结束。
