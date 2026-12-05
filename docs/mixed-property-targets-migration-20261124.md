# 图层属性混合目标与字段范围（2026-11-24）

## 实际旧版依据

`workspace-layer-properties.ts` 的 beginLayerPropertiesTransaction 按 kind/id 去重；preview/commit 以全部 targets.length 区分单选与批量；nextSnapshot 只有字段在 changedFields 中时才修改或裁剪名称、说明。`layer-panel-selection.ts::selectedRowsForProperties` 排列组和显式图层，排除单组选中产生的隐含子层。

## 承接结果

原生 commitLayerOpacity 原先分别计数图层和组，导致一组一层的混选把唯一图层当作单选并裁剪未修改的名称/说明。现在按捕获的图层和组总数判断，保留未修改字段原值；显式目标在捕获前去重。复用现有字段变化标记、快照和历史，没有新增历史域。

菜单和双击入口复用此前的规范化属性目标函数；右键属性回调单独捕获组目标，其他右键命令的目标列表保持原状。单组的属性编辑不包含隐含子层；显式混选仍保留所有显式目标。

## 验证

唯一正式 Release 和 layer-metadata-tests 构建成功。layer-metadata CTest 0.10秒通过，覆盖混选未修改字段与空白、重复目标、无操作关闭、显式名称/说明、取消、撤销重做和工程重开。完整正式程序 --metadata-normal-grid-check 4.3228808秒退出0，新增菜单/双击/右键三入口检查并保留之前的选择随动、锁定、累积混合和九语言检查。

实际旧版 workspace-layer-properties 12项测试全部通过（9.60秒）。来源覆盖1159与既有快照及diff检查通过，strict仍因整体缺口退出1。本轮没有新增截图验收。

## 保留范围

本轮关闭混合目标计数、目标去重与单组入口范围的问题，不代表完整 LayerPropertyEditor 或全部迁移完成。后续已完成[关联瓦片集名称同步](tilemap-property-names-migration-20261124.md)；完整预览调度和全软件替换验收仍未完成。
