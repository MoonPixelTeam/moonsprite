# 图层属性窗口选择随动（2026-11-24）

## 实际旧版依据

`legacy/src/renderer/src/components/panels/LayerPropertyEditor.tsx` 的 `commitPending` / `openTargets` 先提交上一事务，再开始新目标；选择监听在非空目标变化时重新打开现有表单。`LayerPropertyEditor.test.tsx` 直接验证关闭前编辑两层、保留双方修改及分别撤销，也验证重复打开同目标先提交。

`layer-panel-selection.ts::selectedRowsForProperties` 以组在前、图层在后组成去重目标；单组选择隐含的子图层不成为属性编辑目标。空选择不关闭当前表单。

## 原生承接

在现有 Editor 刷新边界跟踪文档身份与选择集合；选择变化时关闭仍打开的颜色子窗、提交旧属性事务，再复用现有表单绑定新目标。直接重复打开也先提交，避免原 beginLayerProperties 的取消路径丢失预览。沿用原组/图层快照、实时字段回调与历史，不增加历史域或另建属性窗口。

实际图层名称行在表单打开时允许选择，沿用文档 Ctrl/Shift 选择规则；列表滚轮复用原有滚动与密度逻辑，弹窗覆盖区仍由弹窗处理。选择入口不启动内容移动。名称行沿用 DialogBackground 绘制，只对本属性窗口放开其原有输入阻断；其他对话框保持阻断。表单外的列表空白处沿用取消选择。显式右键/双击指定的目标继续保持，直到用户改变选择；这是保留既有原生已验收入口行为的适配。其他命令仍受既有属性编辑边界限制。

选层方法原先会先取消属性预览；首次正式运行暴露了这一点。现通过既有名称/组快照识别属性表单事务，在选层时保留它，由窗口刷新先提交再绑定；独立不透明度手势仍走原取消路径。没有新增事务标志或历史域。

## 验证

旧版 LayerPropertyEditor 生命周期测试 3/3 通过（18.55 秒）。来源覆盖 1159 文件与既有快照、diff 检查通过。

最终唯一正式 Release 构建成功，日志 `native/build/layer-property-retarget-input-final-build.log`。完整 `--metadata-normal-grid-check` 4.0652499 秒退出0，覆盖两层连续编辑与分别撤销、重复打开、实际名称行点击、多选关闭提交、空选择保持、切换组不修改隐含子层，并保留之前的组累积混合/锁定与九语言等检查。现有 document-transactions 与 layer-metadata 两项 CTest 通过（0.56秒）。

首次实际检查发现选层先取消属性事务，修复见上；随后真实名称行点击暴露 DialogBackground 原有阻断，已仅对对应名称行放行。保留原断言和详细失败诊断。

本轮完成已登记的属性窗口选择随动缺口；没有新增人工截图或全软件验收。全部旧版表单预览调度、全部组合和完整 LayerPropertyEditor 等价仍不能由这一项检查证明。整体迁移保持 INCOMPLETE。
