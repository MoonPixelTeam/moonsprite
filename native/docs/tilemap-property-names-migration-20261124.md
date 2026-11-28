# 图层属性与瓦片集名称同步（2026-11-24）

## 实际来源

legacy/store/workspace-layer-properties.ts 的 applyLayerName 在普通图层名称之外，对 kind=tilemap 且引用有效资源的图层同步 tileset.name。applySnapshot 在预览、取消、提交和历史重放中调用它；workspace-commands-layer-properties.ts 的名称操作同源。共享资源按目标顺序更新，最后处理者决定名称；撤销反向处理。

直接提取并执行实际 applyLayerName，确认目标 First/Second 的正序取消结果 Second、撤销结果 First；反序取消结果 First、撤销结果 Second。预览保留原始空白，最终名称为提交后的裁剪结果。证据见 native/build/tilemap-property-name-oracle.json。此处保留旧版可观察行为，没有自行选择一个固定共享资源名。

## 原生实现

新增内部 layer_property_name.h 复用同一个同步函数，按捕获目标顺序处理名称预览、取消和提交；其他属性预览仍重放名称关系。普通图层、自由瓦片以及缺失引用不进入网格瓦片集名称同步。

既有属性字段历史按目标合并，保持旧版每目标的前后名称和正反向顺序。继续使用原有 LayerHistory；没有新增历史域。历史准备仅暂存资源ID和名称，不复制 tileIds、tileSlots 或 pixels；发布及补偿用字符串交换，并将原资源/像素所有者保留在实时文档。

## 验收

唯一正式 Release 与两项测试目标构建成功，日志 native/build/tilemap-property-names-build.log。layer-metadata、document-raster-history 两项 CTest 全通过（3.68秒）；覆盖共享目标双顺序、取消、组合字段、锁定名称、撤销重做、资源像素地址/内容/槽位不变和工程重开。

同一正式程序完整 --metadata-normal-grid-check 5.0204206秒退出0，包括真实属性输入框的名称预览、裁剪提交、撤销重做及已有全部元数据/属性窗口检查。来源1160文件与快照、diff检查通过；strict继续因整体缺口退出1。没有新增人工截图验收。

本轮关闭已登记的关联瓦片集名称同步缺口。完整属性预览调度、所有命令/资源组合及全软件替换验收仍INCOMPLETE。
