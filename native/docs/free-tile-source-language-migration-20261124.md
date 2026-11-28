# 自由瓦片源属性九语言（2026-11-24）

## 实际来源

FreeTileSourcePropertiesDialog.tsx 的 freeTiles.sourceProperties/sourcePropertiesTitle/sourceVisible/sourceLocked 及两个说明、layers.name/displayColor/noDisplayColor/colorControl/custom、common.close，使用旧版九份语言目录的原值。

## 实现

在每次打开入口读取当前语言，属性弹窗使用该语言副本；标题、开关、说明提示、名称/颜色标签、颜色子窗及关闭提示完成接入。名称字段与两项开关按实际译文测量最小宽度，调用方使用弹窗返回的真实宽度，颜色网格随窗口宽度换行。

无颜色格按旧版空白颜色格采用现有透明颜色材质，删除原生额外的中文“无”字并提供对应语言提示；未新增、重画或替换图标。原名称上限、即时预览、显隐/锁定语义、共享源更新、关闭/取消/历史与颜色选择均保持原事务路径。

## 验证

唯一正式 Release 最终构建成功，日志 native/build/free-source-language-final-build.log。完整 --layer-context-check14.39179秒退出0，包括九语言源属性窗口的文案/最小宽度/无修改历史检查，以及原右键、双击、名称、显隐/锁定、颜色、关闭和撤销流程。

首次运行在源属性检查前遇到旧样式夹具：仍查找已被颜色控件替代的HEX输入框。已将其更新为打开实际颜色叠加页，并同时检查可见控件的色值与HEX显示是否来自右键指定图层；原历史和选择保持断言保留。没有修改产品样式来源逻辑。

来源1161文件及已有快照、diff检查通过，strict仍因整体缺口退出1。没有新增人工截图验收；俄文字形与全软件替换验收仍属既有未完成范围。
