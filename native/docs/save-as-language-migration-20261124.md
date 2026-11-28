# 另存为表单与录像选择九语言（2026-11-24）

来源为实际 components/dialogs/SaveAsDialog.tsx、FileLocationPicker.tsx、SaveAs选项和本地录像保存service。已有十二格式、数值草稿／预设、目录选择、携带录像副本、原子写入与失败重试逻辑继续复用。

主表单的标题、文件名、保存位置模板、格式标签与实际选项、倍率标签、图片扁平化说明、携带录像checkbox和取消／保存按钮接通实际九语言。SVG／ICO／GIF／BMP沿旧版保留字面格式名。位置菜单直接使用旧版共用export消息及工程根目录路径模板；标签列与按钮按译文测宽，携带checkbox允许换行并使用原生同一点击区域。旧版localTimelapseHint复用于checkbox说明tooltip，不新增保存偏好。

既有本机引用／携带／取消技术适配窗口保留三种返回值，标题组合现有另存为／缩时标题，说明复用saveAs.localTimelapseHint。两个独立操作短标签没有对应旧版单独消息，登记为原生适配的九语言译文；不是新的保存功能。按钮按译文测宽，单行不够时纵向排列。

沿用完整native-save检查，增加九语言主表单十二格式布局与取消，以及九语言三种录像选择结果。原真实十二格式输出、路径菜单、数值、复选项跨格式状态、携带后普通保存、旧基线／像素保护和失败重试继续保留。最终唯一正式Release构建exit0；完整 --native-save-check20.741秒、--pending-gradient-io-check9.740秒均exit0。九语言主表单遍历12格式与取消、27次录像选择、原12格式实际输出／重开／携带后普通保存／失败重试及渐变隔离均通过。已查看实际2×法文 save-as-language.bmp 和 recording-choice-language.bmp，标签／复选项／按钮与说明完整；不把截图中的其他区域旧语言状态计为全界面语言验收。来源1171／快照和diff通过，strict因其它已知缺口仍exit1；俄文字形和全软件替换验收仍保留。
