# 图层组属性与锁定控件（2026-11-24）

依据 legacy/src/renderer/src/components/panels/LayerPropertyEditor.tsx、store/workspace-layer-properties.ts、store/workspace-commands-layer-properties.ts 及 core/document-model.ts，补齐全部目标为组时的累积混合选项与九语言说明。沿用既有组快照、预览、取消、关闭提交和单次历史；支持撤销、重做与工程重开。

单目标被自身或祖先有效锁定时，禁用不透明度、混合模式及累积混合；名称、显示颜色、说明仍可编辑。混合选择组与图层时不显示累积混合。

原有元数据测试暴露准备历史草稿时丢失缩略图缓存所有者。按旧版属性失效保留未改变栅格源的语义，草稿继承现有 thumbnailStorage_；结构和像素重放继续使用原失效路径。保留原所有者断言。

## 验证

唯一正式 Release 构建成功，日志 native/build/group-property-contract-final-build.log。layer-metadata 与 document-raster-history 两项 CTest 全通过（3.84秒）。正式程序完整 --metadata-normal-grid-check 退出0（5.0724453秒），覆盖组预览与单次历史、撤销重做、锁定组、祖先锁定图层及混合目标，并保留原九语言、元数据与网格检查。

来源覆盖1159文件和已有快照通过，strict 仍因总体缺口退出1；diff检查通过。本轮没有新增组窗口人工截图验收。

## 剩余范围

后续已完成[属性窗口选择随动](layer-property-retarget-migration-20261124.md)的登记缺口；不能据此宣布完整 LayerPropertyEditor 等价。俄文字形、全部保留功能的行为等价与全软件替换验收仍未完成。
