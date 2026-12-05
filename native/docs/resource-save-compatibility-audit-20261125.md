> 2026-11-26更新：用户明确“保持旧版不提示”，现有代码即为选定行为，无需新增确认。当前结论见[决定记录](reference-save-warning-decision-20261126.md)，下文待答描述保留为历史证据。

# 资源保存兼容与参考图提示核对（2026-11-25，产品决定待回复）

本轮完成资源损失分类与持久化证据核对，尚未收口参考图损失提示模块。旧版没有参考图专属损失提示，是否补入既有“资源”类别已向用户提问，未收到决定。没有把测试匹配旧版缺陷当成产品完成，也未更改生产保存逻辑。整体仍 INCOMPLETE。

## 实际旧版来源

`legacy/src/renderer/src/core/document-save-policy.ts::documentSaveCompatibility` 对除原生工程外的保存目标检测 customBrushes／tilesets／slices，并添加 resources。referenceImages 和 canvasReferences 不在检测条件中。两者确实是 `types-document.ts` 的持久化资源，不能以没有提示推断目标格式保留资源。此为基线 GAP-017 已登记缺口，本轮将它从源码推断补充为实际函数与实际文件证据。

沿用已有 make-save-compatibility-oracle.cjs，运行真实旧版 createDocument、ensureAnimationDocument 和 documentSaveCompatibility，增加项目笔刷、切片、参考图库、画布参考图及组合资源五类输入；在 RGBA／indexed、11 个目标格式下共 330 组。参考图采用完整合法资源字段和真实 UPNG 编码的 PNG 数据，不用截断图片充当资源。已有不合法 orphan-tile-cel 的 22 组继续由原生结构校验拒绝，不将旧版仅分类成功算作可编辑准入。

308 个合法分类合同均与当前原生一致：项目笔刷／切片／瓦片触发 resources；只有参考图库／画布参考图时不触发。组合资源会因笔刷／切片而触发，不能拿这种结果代替参考图单独存在时的提示。

## 保存产物证据

实际构造五种资源文档，各覆盖 RGBA 和 indexed：

- 20 条原生工程／恢复容器重开：保存资源数量、参考图库像素、画布参考图原始 DataURL 及文档原始像素均保留。
- 18 条 PNG／ASEPRITE／PSD 重开：参考图资源不在重开文档中，作品可见 RGBA 像素保持。索引文档的 ID 与可见颜色通过既有 RasterColorContext 转换后比较，不把索引 ID 当作 RGBA。

共 38 条实际持久化边界，编码前后的原文档资源、修订、历史和像素均未改变。引用图片没有被意外画入作品；本轮不承诺任意格式、任意资源组合的完整兼容。

原 policy-only 夹具之前无需真正保存，扩展持久化时暴露空 sourceArchive 与不正确 palette.nextId。已按新建快照流程清除测试的空旧归档并为测试色板设置合法 nextId。索引保存后与 raw ID 比较的夹具错误也已改为实际可见色比较。相关失败日志保留，均不作为生产保存缺陷或最终通过证据；没有据此修改生产文件。

## 当前状态与验证

最终两项 CTest 共 4.63 秒通过，见 `native/build/resource-save-compatibility-final-corrected-ctest.log`；测试程序构建成功，见 `resource-save-compatibility-final-corrected-build.log`。来源覆盖 1208 文件与快照通过，strict 因整体未完成预期返回 1。架构及差异检查按本轮最终结果记录。

本轮生产代码与唯一正式可执行文件未变更，因此没有无意义地重建正式程序。没有新增图标、UI、应用版本、发布、外部工程或用户数据清理，也没有运行 GUI 确认对话框或物理保存手势验收。

待用户决定：补充“资源”损失提示并沿用现有继续保存确认流程，或保持旧版不提示。等待时间不构成同意；选择后再实施对应行为与提示失效／重试验收。本轮不将 GAP-017 或整个保存迁移标记完成。
