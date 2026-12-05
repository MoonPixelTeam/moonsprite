# 恢复初始设置原生迁移（2026-11-22）

实际来源：legacy/src/renderer/src/components/dialogs/PreferencesDialog.tsx的resetAllSettings、core/storage.ts的clearStoredValuesExcept、core/file-preferences.ts默认值及core/workspace-layout-preferences.ts的WORKSPACE_LAYOUT_STORAGE_KEYS。用户文件保护继续受仓库规则约束。此次从原生预设页已完成入口转向原先灰显的reset.resetAll，不扩大成清理磁盘或用户数据。

旧文案声称清除布局，但实际代码明确保留最近工程、图库置顶、WORKSPACE_LAYOUT_STORAGE_KEYS及moonsprite.extension-runtime.v1.前缀。本轮以实际代码为准，不重置工作区停靠、可见性、工具栏方向或扩展私有存储。独立磁盘上的作品、笔刷、色板、命名预设、工作区、恢复、录像、统计和未知文件不在重置集合内。原生层按已登记软件配置的确切文件名适配localStorage，不对整个目录递归遍历或删除。

确认窗口由既有BrushLibraryDeleteDialog提取共享ConfirmationDialog实现，原笔刷删除的标题、正文、取消／删除／Escape／关闭语义保持。恢复按钮明确确认后才执行；界面使用PixelDialog、Fusion10px、现有关闭素材、6px正文／底边距和2px相关操作间距，不添加自绘图标或浏览器。

原生适配：重置前等待已排队的笔刷偏好落盘，预检全部登记路径；非普通文件或符号链接拒绝。将原配置移到同目录唯一settings-reset-backup-*子目录，保留原字节；任何rename失败都逆序回滚已经移动的文件。回滚本身失败时明确给出备份位置，不报告成功。没有递归删除、用户目录搬迁、清缓存或删除旧会话。空备份目录保留。

成功后立即重载既有RuntimeSettings默认值、三个预设列表、主题与原生显示策略／快捷指令栏，清除旧草稿并重建Cancel基线；关闭设置不撤销已确认的重置。现有作品／文档工具会话不因重置重建；存储中的工具参数归档后，未来会话从既有加载器取得默认值。重置不调用Document::setPixelFormat，不将软件设置重置当成工程格式转换或历史事务。

当前配置归档集合（实际文件名；不存在则不操作）：

- editor-preferences.txt
- canvas-checkerboard.txt
- zoom-tool-drag-mode.txt
- eyedropper-source.txt
- eyedropper-lens.txt
- recovery-preferences.txt
- shortcuts-v2.json
- animation-playback.txt
- animation-settings.json
- onion-skin.txt
- symmetry.txt
- iso-view-geometry.json
- brush-profiles.txt
- brush-dynamics-v6.txt
- ink-modes.txt
- image-brush-modes.txt
- pixel-stroke-options.txt
- fill-pattern-options.txt
- brush-dither-options.txt
- magic-eraser-options.txt
- image-brush-selection-v1.txt
- airbrush-options.txt
- smooth-brush-v1.txt
- selection-options.txt
- liquify-options.txt
- move-tool-v1.txt
- palette-swatch-size.txt
- palette-layout-mode.txt
- palette-sync-colors.txt
- palette-show-names.txt
- palette-sort-direction.txt
- palette-edit-locked.txt
- color-picker-moon-field-v1.txt
- color-picker-quantization-v1.txt
- color-picker-scheme-v1.txt
- color-roles-v1.json
- color-replacement.txt
- document-export-settings-v1.txt
- last-save-directory.txt
- last-export-directory-v1.txt
- recent-export-paths-v1.txt
- image-sequence-v1.txt
- layer-label-width.txt
- layer-display-density.txt
- layer-quick-actions.json
- layer-side-dock-auto-hide.txt
- slice-outlines-v1.txt
- history-display-v1.txt
- text-font-usage.txt
- about-v2-layout.txt
- color-editor-free-source-size.txt
- color-editor-layer-preset-size.txt
- color-editor-role-size.txt
- color-picker-size.txt
- gradient-color-editor-size.txt
- iso-color-size.txt
- outline-color-size.txt
- layer-style-color-editor.txt
- text-color-editor-size.txt
- text-tool-geometry.json
- lua-script-geometry.json
- extension-settings-geometry.json
- project-info-layout-v1.txt
- latest-release-layout-v1.txt
- layer-settings-layout-v16.txt

实际旧版storage函数由Node stripTypeScriptTypes执行，确认保留最近／置顶／工作区及扩展前缀而清除普通偏好、快捷键和工具键，证据build/reset-settings-legacy-oracle.json。

验证：唯一正式Release两次构建退出0（reset-settings-module-build.log、reset-settings-default-controls-build.log）。第二次补齐直接绑定下拉框、播放／吸管／渐变／ISO／洋葱及对称样式的默认值同步，并复用主题控制器将旧预览和Cancel基线改为新的默认主题；没有重建作品工具会话或修改作品格式。

实际--reset-preferences-check退出0，使用独立reset-preferences-owned/PID-tick目录；通过真正的reset.resetAll按钮进入共享确认窗口，覆盖取消／Escape／关闭、真实Windows文件锁触发的部分移动逆序回滚、65项配置原字节备份、默认预设及主题／控件恢复、关闭Cancel不反弹／重开草稿一致，以及最近／布局／扩展／命名预设／未知文件及五类用户目录原字节保留。作品像素／revision／历史／pixelFormat均保持。passed.txt及confirmation.bmp在对应独立目录保留；已查看实际原生窗口控件树离屏图，中文、长按钮及正文换行可读。这不是物理桌面截图。

实际--preferences-catalog-check退出0。关联--brush-library-panel-check返回1：在调用并完成smokeBrushLibraryDelete及此前快捷键打开删除确认／取消／删除检查之后，后续临时图像笔刷按Escape的断言“Temporary image stroke Escape did not restore pixels”失败。保留原断言与失败输出，未通过删断言、跳过分支或扩大容差使其变绿；因此不能宣称整项笔刷回归通过。本次共享确认调用的实际前置路径已通过，后续取消行为作为独立未闭环事项，需对照legacy App.tsx、workspace-commands-tool.exitPatternBrush及画布手势锁核对；尚未把它定性为本轮引入的回归或旧版等价性结论。

来源1106文件／快照、架构670源码／291目标、Editor边界及diff通过。现有许可允许同仓库内部修改／构建，未引入新依赖或图标。没有全量回归、新测试目标、版本修改、发布或用户数据删除。重置模块入口／配置归档／默认值接入与上述定向检查收拢；笔刷完整回归失败、物理输入、多DPI和长期替换验收继续保留，整体迁移仍INCOMPLETE。


后续闭环（2026-11-22）：已定位捕获阶段取消与图案退出顺序差异并修复，最新完整笔刷检查退出0，原失败断言保留且补充整图／历史／捕获和迟到释放验证；原生临时捕获入口及旧版10项定向测试通过。见[完整模块记录](pattern-brush-escape-migration-20261122.md)。上文保留失败发生时的原始范围，不再把它作为当前未解决项。


2026-11-27覆盖纠正：[全部设置重置补齐](settings-reset-coverage-migration-20261127.md)按实际clearStoredValuesExcept补齐工具缓存、最近颜色、首页偏好与KV来源的命名新建/导出预设；原段“命名预设不在重置集合”对这两份KV接收记录不适用，由本轮修正取代。仍原字节归档保留备份，不删除独立作品/笔刷/色板/工作区/恢复/录像等用户资源。Archive目录锁允许未完成或损坏工具记录与参数一起归档，不在重置后重放；主窗口/工作区/popup尺寸继续按旧白名单保留。详见新记录的实际无窗口检查及桌面停止边界。
