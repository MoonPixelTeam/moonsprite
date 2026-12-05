# 瓦片图层新建与转换表单（2026-11-24）

## 实际来源

TilemapLayerDialog.tsx：新建默认独立瓦片集；选择已有瓦片集后带入尺寸并禁用尺寸编辑，切回新建保留当前尺寸；名称trim/空值默认，坐标尺寸使用NumberInput默认nonlive语义；转换页不显示资源选择，显示裁切/复用/透明补齐说明。确认过程中阻止重复提交，失败后保留表单。

workspace-commands-layer-creation.ts：创建和转换将已接受尺寸Math.trunc；转换显式写回layer.name，并创建同名瓦片集。原生此前只为资源设置新名称，遗漏图层名称，现已补齐。

## 原生适配

复用ScriptNumberEntry、ScriptNumberLabel、原生下拉菜单提示及既有文档操作；不增加资源模型或历史域。表单按名称/资源/尺寸顺序呈现，接入旧版九语言文案；测量标题/字段/按钮并按说明和共享提示换行。显示资源名称不改写用户数据。

宿主在提交时核对文档身份与转换源图层，防止陈旧窗口修改其他目标。原生创建同步执行，提交锁用于防止重入；取消/失败不调用文档写入。

## 验证状态

旧版TilemapLayerDialog共享资源测试通过（5.95秒）。原生新增九语言新建/转换无操作关闭、默认名称/表达式/尺寸截断、共享尺寸和失败保留表单，以及转换新名称的Undo/Redo检查。最终唯一正式Release与tilemap-project测试目标构建成功。正式程序通过 `--tileset-management-check` 配合测试变量 `MOONSPRITE_TILEMAP_FORM_ONLY=1` 执行本模块，2.2595263秒退出0；覆盖18个九语言新建/转换窗口的取消、名称回退、非live算式、尺寸截断、共享资源尺寸和失败保留草稿，以及实际转换名称的Undo/Redo。

## 未通过的广泛检查

原完整 `--tileset-management-check` 仍在 `tile selection Copy Cut admitted while tile target Paste remain gated` 断言处失败。tilemap-project首次运行因2MiB测试栈溢出（Windows0xc00000fd），已仅把测试目标调整为同类测试采用的8MiB；重跑进入实际用例后，在 `Cel active pixel selection atomic refusal` 断言处失败。两者涉及活动像素选区的Cel粘贴准入，需继续对照当前legacy契约核实。原断言均保留，未据本模块专项通过宣布整个瓦片领域通过。

源码来源与快照覆盖1161文件，diff检查通过；strict保持1。没有新增人工截图验收，整体迁移仍INCOMPLETE。


## 后续结果

上述准入失败已在[整Cel粘贴与独立网格迁移](whole-cel-paste-admission-migration-20261124.md)中对照实际旧版处理；完整tilemap-project及正式管理UI检查均通过。此处原始失败记录保留。
