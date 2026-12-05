# 工具对称控件范围承接（2026-11-27）

实际旧 `EditorToolOptions.tsx::supportsSymmetry` 正向列出pencil/smooth/airbrush/eraser/selection/shape/line，以及fillKind为bucket的fill，随后决定是否挂载SymmetryControls。原生此前用排除法：错误排除了smooth，却未排除move/text等工具。平滑属性行还显式隐藏所有对称按钮。对称工具栏的显示与可用空间预留因此不符合旧版。

本轮在已有纯数据legacy_tools.h补充明确工具身份策略。pencil/eraser/smooth/airbrush/fill.bucket直接承接；已登记的selection/shape/line子工具映射到旧类别；未登记ID拒绝，不用“不是禁用工具”推导支持。Editor通过activeRailTool取得当前身份，显示和横向滚动预留共用同一判定。平滑分支在既有属性/完美像素/动态控件布局后调用layoutSymmetryOptions，复用五轴、更多菜单、既有图标、当前语言提示和85px组布局。移动、文字、切片、液化、渐变、手形、缩放、吸管等不再误占对称控件空间。轴数据、现有快捷键和画布轴线不由该UI判定删除或禁用。

范围区分：旧 `canvas-input-stroke.ts::moveSmooth` 调用 `collectSmoothBrushArea` 不传对称轴，`core/smooth-brush.ts` 的实际收集器也无轴输入。这里承接的是既有对称入口与偏好，不将可见控件推导成旧版已有对称平滑像素。没有给平滑栅格收集/滤波引入新对称算法、历史或性能分支。

验证直接从实际旧EditorToolOptions读取supportsSymmetry表达式，锚点不存在则生成失败。构建时用该表达式执行各原生身份的旧tool/fillKind映射，覆盖全部29个登记工具及空串/未知选区/临时后缀3个未知身份。现有legacy-tool-normalizer CTest比较生产C++策略与全部32项旧结果，并继续完整运行38组旧工具数据归一化/导出/快捷键等原有检查；完整通过4.40秒（CTest总4.49秒），日志 `build/symmetry-tool-controls-ctest.log`。此处直接运行实际旧predicate，不复制一份预期布尔表来证明自身。构建normalizer JS可执行字节未增加React代码，UI文件哈希仅登记在来源清单；新UI表达式用于测试期望生成。

编辑器752源码依赖检查通过；来源1270文件及修改差异检查通过。正式Release构建退出0，日志 `build/symmetry-tool-controls-build.log`；唯一正式exe SHA256为 `38DAC585200E5E8D36DEE3A5B689A59AAFE5DA1BB3A03C42CACE67ACD70A42EC`。实际Editor诊断新增smooth/move/text能力断言，本轮仅编译，桌面仍停止；未运行按钮点击、属性栏滚动或图像验收。该模块不证明全部对称/所有绘制工具及全软件迁移完成。
