# 自由瓦片实例属性表单（2026-11-24）

## 来源

FreeTileInstancePropertiesDialog.tsx 定义24种混合模式/6组、透明度、四档旋转、两个镜像按钮及X/Y；NumberInput默认live=false，FormField承接标签拖动；workspace-free-tile-properties.ts对已接受坐标作有限值检查及整数截断。FreeTileInstanceLayers.tsx仅在单个实例自身locked时禁用几何控件，多选维持可用。

## 原生承接

X/Y改用已有ScriptNumberEntry非live模式，保留输入草稿，支持算式确认、非法恢复、步进与范围；接受值仍由原整数坐标边界截断。标签复用ScriptNumberLabel并按物理位移/界面倍率处理。继续使用原累计变更补丁、实时预览和单次历史。

接通九语言单/多目标标题、混合选项和组、字段、镜像短标签及提示和关闭文案；按译文测量标签、选项、镜像按钮和底部按钮宽度。镜像仍使用旧版对应图标。名称不翻译；锁定规则、源属性、像素资源与实例身份不改。

## 验证

唯一正式Release构建成功。完整--layer-context-check14.2654031秒退出0，包含九语言实际窗口无修改关闭、输入草稿不预览、算式Enter不关闭窗口、非法算式恢复，以及原透明度/旋转/镜像/混合/X坐标/Esc提交与Undo流程。

来源1161文件及快照、diff检查通过，strict继续因整体缺口退出1。未新增人工截图；俄文字形、全部设备/语言持续使用与全软件替换验收仍INCOMPLETE。
