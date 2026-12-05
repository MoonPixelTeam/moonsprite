# 工作区栏目标题与操作九语言（2026-11-24）

## 来源与范围

依据旧版 `ColorPanel.tsx`、`HistoryPanel.tsx` 的栏目名／动态历史步数，以及九语言 `panel.*`、`layers.density.*`、`freeTiles.instanceLayerSettings`、`tileset.clearUnused`、`preview.relativeLuminance`。14个栏目标题及共用右键隐藏／停靠操作接通当前语言，图层显示密度、实例设置、清理瓦片和相对明暗操作沿用原入口与回调。

独立SV／HS／月环／色轮／法线栏目是现有原生布局的拆分，保留已有中文短名，外语使用短名及SV／HS技术缩写，避免把完整方案说明塞入组合标签；完整方案名仍用于设置菜单。此必要原生排版适配明确记录，没有更改停靠组、布局、素材或功能。

## 实现和边界

布局前统一同步标题；历史更新和实例资源更新也复用当前语言，保持步数与图层原名。隐藏文案按 `{panel}` 模板代入，不拼接中文语序。已有字体测量继续决定标题与命中几何，未新增文档历史或改变拖放状态。

## 验证

唯一正式Release构建成功。完整 `--docking-check` 8.3432301秒、exit0；新增九语言×14个标题及共用菜单准入、文档revision／history保护检查，原默认分组、停靠、浮动、拖动和偏好检查保留。法文 `native/build/Release/panel-language-fr.bmp` 已查看：颜色板、图层、历史计数和SV／Anneau／HS组合标签无裁切重叠。未宣称其它所有栏目及悬停提示已逐一人工验收。

来源1174文件及快照、diff通过；新文件初次登记缺scope字段已修正。没有发布或版本变更，整体迁移仍INCOMPLETE。
