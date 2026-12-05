# 独立扩展设置窗口语言与布局（2026-11-23）

来源：实际ExtensionSettingsDialog.tsx及对应测试、core/extension-localization.ts和九份locale。窗口是即时保存；关闭只关闭窗口，不回滚已提交设置。重置保留未知存储键，更新失败恢复受控字段值，条件显隐不丢值，运行命令只在实际执行成功且closeOnRun时关闭。这些既有原生行为保留。

真实延迟菜单／runtime设置入口读取当前已确认菜单语言，传入原生SettingsDialog。标题、字段标签／说明、占位文字、数字后缀及选项说明复用localizedCandidate的精确locale映射；完成／重置／关闭使用现有宿主翻译。没有对应包内译文时保留原文，不伪造译文。SettingsValues明确使用原始schema，语言显示不改变ID、选项value、默认值、存储键或条件字段。

长checkbox／button复用现有原生换行组件，完整文字所需高度计入行高、说明位置和滚动总高。底部按钮按翻译文字测量。保留自动高度／手动尺寸、窗口位置、异步几何保存／失败和重开行为；没有新建窗口类型或HTML兼容层。

唯一正式extension-settings-language-build成功；--extension-settings-check 5.321秒通过，--extension-menus-check 3.323秒通过。实际九语言窗口验证包内标签、数字后缀、占位提示、选项说明、底部按钮与长checkbox行不重叠，并核对开关语言／关闭后存储全文未改变。原有真实文件即时保存、隐藏字段、锁定失败恢复、重置未知字段、命令closeOnRun和窗口几何竞争检查通过。法文最终截图已查看：多行checkbox、动作及底部按钮无重叠。

来源覆盖1158文件／证据快照通过；strict因全软件已知缺口继续1。本模块对应原生声明式settingsUi窗口；未迁移的旧HTML设置实际功能仍需按其对应原生界面/API承接，不能解释为已完成任意HTML。俄文字形及全软件替换验收仍未完成，整体INCOMPLETE。
