# 外观颜色恢复模块（2026-11-22）

来源为实际 `legacy/src/renderer/src/components/dialogs/PreferencesDialog.tsx` 的 `clearVisualOverrides` 与外观页三个按钮，以及 `core/theme.ts` 的 `themeById/resolveTheme`。旧版删除指定覆盖项并将对应当前主题默认值复制回棋盘格／网格设置，其它项保留。

原生复用现有三个设置入口与ThemeController读取的实际legacy主题数据，分别恢复棋盘格颜色对、像素网格RGBA和自定义网格RGBA。保持棋盘格大小、其它颜色、主题ID、系统跟随开关和作品历史；系统跟随开启时使用当前系统已解析主题。复用既有草稿、预览回滚、应用后基线与持久化；原生采用现有独立偏好文件承接可观察颜色值，未增加浏览器或覆盖配置格式。

三个按钮不再灰显。沿用文字按钮及已有原生控件，不新增／替换图标、布局或素材。显式外部PNG/XML皮肤仍优先；恢复的是独立画布视觉颜色，不替换其图集。

现有 `--theme-preferences-check` 扩充真实控件路径：14主题分别验证三个独立恢复、其它值保留、Cancel回滚、Apply后关闭保留、系统跟随保持和作品像素／revision／history隔离。无新测试目标或全量回归。

状态：本模块实现与定向验收完成，整体迁移仍 INCOMPLETE。

唯一正式Release构建退出0（theme-visual-restore-build.log），扩充后的实际主题检查退出0。来源覆盖1102文件及证据快照通过；架构667源码／291目标、Editor边界及diff检查通过。初次编辑脚本遇Windows默认GBK读取UTF-8失败，未改到实现文件，改显式UTF-8后完成；未产生编译失败或放宽断言。物理键鼠、多DPI和持续使用验收未执行，无全量回归、打包发布、版本修改或用户数据清理。
